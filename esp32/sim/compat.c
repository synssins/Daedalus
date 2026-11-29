/* What the engine asks of the chip, done with a PC's own means. See compat.h. */
#include <malloc.h>
#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include "compat.h"
#include "lvgl.h"
#include "src/libs/tjpgd/tjpgd.h"

/* ---------- memory ---------- */
void *heap_caps_malloc(size_t n, uint32_t caps) { return malloc(n); }
void *heap_caps_calloc(size_t count, size_t n, uint32_t caps) { return calloc(count, n); }
void *heap_caps_realloc(void *p, size_t n, uint32_t caps) { return realloc(p, n); }
void *heap_caps_aligned_calloc(size_t align, size_t count, size_t n, uint32_t caps) { return calloc(count, n); }   /* a PC's own allocator already keeps 16 */
void heap_caps_free(void *p) { free(p); }
size_t heap_caps_get_allocated_size(void *p) { return p ? _msize(p) : 0; }
size_t strlcpy(char *dst, const char *src, size_t cap)
{
    size_t n = strlen(src);
    if (cap) { size_t c = n < cap - 1 ? n : cap - 1; memcpy(dst, src, c); dst[c] = 0; }
    return n;
}

/* ---------- time ---------- */
int64_t esp_timer_get_time(void)
{
    struct timespec t;
    static int64_t zero;
    clock_gettime(CLOCK_MONOTONIC, &t);
    int64_t now = (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
    if (!zero) zero = now - 1;
    return now - zero;
}

/* ---------- the lock around the screen: one task at a time, and the same task as often as it likes ---------- */
static pthread_mutex_t screen;
static pthread_once_t screen_once = PTHREAD_ONCE_INIT;
static void screen_make(void) { pthread_mutexattr_t a; pthread_mutexattr_init(&a); pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE); pthread_mutex_init(&screen, &a); }
esp_err_t esp_lv_adapter_lock(int ms) { pthread_once(&screen_once, screen_make); pthread_mutex_lock(&screen); return ESP_OK; }
void esp_lv_adapter_unlock(void) { pthread_mutex_unlock(&screen); }

/* ---------- queues: a ring of things of one size ---------- */
struct sim_queue { pthread_mutex_t m; pthread_cond_t c; int len, size, head, count; uint8_t *data; };
QueueHandle_t xQueueCreate(int length, int item_size)
{
    QueueHandle_t q = calloc(1, sizeof *q);
    pthread_mutex_init(&q->m, NULL); pthread_cond_init(&q->c, NULL);
    q->len = length; q->size = item_size; q->data = malloc((size_t)length * item_size);
    return q;
}
BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait)
{
    BaseType_t ok = pdFALSE;
    pthread_mutex_lock(&q->m);
    if (q->count < q->len) { memcpy(q->data + (size_t)((q->head + q->count) % q->len) * q->size, item, q->size); q->count++; ok = pdTRUE; pthread_cond_signal(&q->c); }
    pthread_mutex_unlock(&q->m);
    return ok;
}
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait)
{
    struct timespec until;
    clock_gettime(CLOCK_REALTIME, &until);
    until.tv_sec += wait / 1000; until.tv_nsec += (long)(wait % 1000) * 1000000;
    if (until.tv_nsec >= 1000000000) { until.tv_sec++; until.tv_nsec -= 1000000000; }
    pthread_mutex_lock(&q->m);
    while (!q->count) {
        if (wait == portMAX_DELAY) pthread_cond_wait(&q->c, &q->m);
        else if (pthread_cond_timedwait(&q->c, &q->m, &until)) break;
    }
    BaseType_t ok = q->count ? pdTRUE : pdFALSE;
    if (ok) { memcpy(item, q->data + (size_t)q->head * q->size, q->size); q->head = (q->head + 1) % q->len; q->count--; }
    pthread_mutex_unlock(&q->m);
    return ok;
}
struct start { void (*fn)(void *); void *arg; };
static void *run_task(void *p) { struct start s = *(struct start *)p; free(p); s.fn(s.arg); return NULL; }
BaseType_t xTaskCreatePinnedToCoreWithCaps(void (*fn)(void *), const char *name, int stack, void *arg, int prio, void *handle, int core, uint32_t caps)
{
    pthread_t t; pthread_attr_t a;
    struct start *s = malloc(sizeof *s);
    s->fn = fn; s->arg = arg;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 2 * 1024 * 1024);
    pthread_create(&t, &a, run_task, s);
    pthread_detach(t);
    return pdTRUE;
}

/* ---------- JPEG: the small decoder that comes with LVGL, behind the names of the chip's own. It decodes at full
 * size; where the engine asks for a smaller picture, the nearest dot of the full one is taken for each dot. ---------- */
typedef struct { jpeg_dec_config_t cfg; int w, h; } dec_t;
typedef struct { uint8_t *in; int len, at; uint8_t *rgb; int w, h; } feed_t;
static size_t jin(JDEC *jd, uint8_t *buf, size_t n)
{
    feed_t *f = jd->device;
    if ((size_t)(f->len - f->at) < n) n = f->len - f->at;
    if (buf) memcpy(buf, f->in + f->at, n);
    f->at += n;
    return n;
}
static int jout(JDEC *jd, void *bitmap, JRECT *r)
{
    feed_t *f = jd->device;
    uint8_t *src = bitmap;
    for (int y = r->top; y <= r->bottom; y++) for (int x = r->left; x <= r->right; x++, src += 3) if (x < f->w && y < f->h) memcpy(f->rgb + ((size_t)y * f->w + x) * 3, src, 3);
    return 1;
}
jpeg_error_t jpeg_dec_open(jpeg_dec_config_t *config, jpeg_dec_handle_t *out) { dec_t *d = calloc(1, sizeof *d); d->cfg = *config; *out = d; return JPEG_ERR_OK; }
jpeg_error_t jpeg_dec_parse_header(jpeg_dec_handle_t h, jpeg_dec_io_t *io, jpeg_dec_header_info_t *info)
{
    dec_t *d = h;
    static uint8_t pool[8192];
    JDEC jd; feed_t f = {.in = io->inbuf, .len = io->inbuf_len};
    if (jd_prepare(&jd, jin, pool, sizeof pool, &f) != JDR_OK) return JPEG_ERR_FAIL;
    d->w = jd.width; d->h = jd.height;
    info->width = d->w; info->height = d->h;
    return JPEG_ERR_OK;
}
static void out_size(dec_t *d, int *w, int *h) { *w = d->cfg.scale.width ? d->cfg.scale.width : d->w; *h = d->cfg.scale.height ? d->cfg.scale.height : d->h; }
jpeg_error_t jpeg_dec_get_outbuf_len(jpeg_dec_handle_t h, int *len) { dec_t *d = h; int w, hh; out_size(d, &w, &hh); *len = w * hh * 2; return JPEG_ERR_OK; }
jpeg_error_t jpeg_dec_process(jpeg_dec_handle_t h, jpeg_dec_io_t *io)
{
    dec_t *d = h;
    uint8_t *pool = malloc(8192);
    JDEC jd; feed_t f = {.in = io->inbuf, .len = io->inbuf_len, .w = d->w, .h = d->h};
    f.rgb = malloc((size_t)d->w * d->h * 3);
    jpeg_error_t r = JPEG_ERR_FAIL;
    if (pool && f.rgb && jd_prepare(&jd, jin, pool, 8192, &f) == JDR_OK && jd_decomp(&jd, jout, 0) == JDR_OK) {
        int w, hh; out_size(d, &w, &hh);
        uint16_t *o = (uint16_t *)io->outbuf;
        for (int y = 0; y < hh; y++) for (int x = 0; x < w; x++) {
            uint8_t *p = f.rgb + ((size_t)(y * d->h / hh) * d->w + (x * d->w / w)) * 3;
            o[y * w + x] = (uint16_t)(((p[2] & 0xF8) << 8) | ((p[1] & 0xFC) << 3) | (p[0] >> 3));   /* this decoder gives blue first */
        }
        r = JPEG_ERR_OK;
    }
    free(pool); free(f.rgb);
    return r;
}
jpeg_error_t jpeg_dec_close(jpeg_dec_handle_t h) { free(h); return JPEG_ERR_OK; }

/* ---------- what the chip keeps in its flash: files beside the program here ---------- */
bool cache_ready(void) { return true; }
bool cache_get(const char *name, uint8_t **data, size_t *len)
{
    char path[80]; snprintf(path, sizeof path, "sim-cache-%s", name);
    FILE *f = fopen(path, "rb");
    *data = NULL; *len = 0;
    if (!f) return false;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(n + 1);
    bool ok = n > 0 && fread(b, 1, n, f) == (size_t)n;
    fclose(f);
    if (!ok) { free(b); return false; }
    b[n] = 0; *data = b; *len = n;
    return true;
}
bool cache_put(const char *name, const void *data, size_t len)
{
    char path[80]; snprintf(path, sizeof path, "sim-cache-%s", name);
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, len, f) == len;
    fclose(f);
    return ok;
}
