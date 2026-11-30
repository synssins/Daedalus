/* Pictures for the engine script.
 *
 * An icon is the same thing it is on a tablet: one outline on a 24 by 24 box, written as an SVG path. It is filled
 * here into a picture of the size asked for, with soft edges, and takes the colour of the words beside it.
 *
 * A picture (the cover of what a player plays) is fetched from where Home Assistant says it is, through the
 * Workshop, decoded and cut to the size of its place. That takes a moment, so a task of its own does it and the
 * picture appears when it is ready. JPEG only. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include "esp_jpeg_dec.h"
#include "lvgl.h"
#include "app.h"

#define BIG (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

/* ---------- icons: an SVG path, filled ---------- */
typedef struct { float x0, y0, x1, y1; } seg_t;
#define MAX_SEG 3000
static seg_t *segs;
static int nseg;
static void edge(float x0, float y0, float x1, float y1) { if (nseg < MAX_SEG && y0 != y1) segs[nseg++] = (seg_t){x0, y0, x1, y1}; }
static void cubic(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3)
{
    float px = x0, py = y0;
    for (int i = 1; i <= 14; i++) {
        float t = i / 14.0f, u = 1 - t, x = u * u * u * x0 + 3 * u * u * t * x1 + 3 * u * t * t * x2 + t * t * t * x3, y = u * u * u * y0 + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * y3;
        edge(px, py, x, y); px = x; py = y;
    }
}
/* an arc from one point to another, as SVG writes it: both radii, a turn, two choices, and where it ends */
static void arc(float x0, float y0, float rx, float ry, float turn, bool large, bool sweep, float x1, float y1)
{
    if (rx == 0 || ry == 0 || (x0 == x1 && y0 == y1)) { edge(x0, y0, x1, y1); return; }
    float phi = turn * 3.14159265f / 180, cp = cosf(phi), sp = sinf(phi);
    float dx = (x0 - x1) / 2, dy = (y0 - y1) / 2, xp = cp * dx + sp * dy, yp = -sp * dx + cp * dy;
    rx = fabsf(rx); ry = fabsf(ry);
    float l = xp * xp / (rx * rx) + yp * yp / (ry * ry);
    if (l > 1) { l = sqrtf(l); rx *= l; ry *= l; }
    float num = rx * rx * ry * ry - rx * rx * yp * yp - ry * ry * xp * xp, den = rx * rx * yp * yp + ry * ry * xp * xp;
    float k = den == 0 ? 0 : sqrtf(fmaxf(0, num / den)) * (large == sweep ? -1 : 1);
    float cxp = k * rx * yp / ry, cyp = -k * ry * xp / rx, cx = cp * cxp - sp * cyp + (x0 + x1) / 2, cy = sp * cxp + cp * cyp + (y0 + y1) / 2;
    float a0 = atan2f((yp - cyp) / ry, (xp - cxp) / rx), a1 = atan2f((-yp - cyp) / ry, (-xp - cxp) / rx), da = a1 - a0;
    if (sweep && da < 0) da += 2 * 3.14159265f;
    if (!sweep && da > 0) da -= 2 * 3.14159265f;
    int n = (int)(fabsf(da) / 0.2f) + 2;
    float px = x0, py = y0;
    for (int i = 1; i <= n; i++) {
        float a = a0 + da * i / n, x = cx + rx * cosf(a) * cp - ry * sinf(a) * sp, y = cy + rx * cosf(a) * sp + ry * sinf(a) * cp;
        if (i == n) { x = x1; y = y1; }
        edge(px, py, x, y); px = x; py = y;
    }
}
static const char *skip(const char *p) { while (*p == ' ' || *p == ',' || *p == '\n' || *p == '\t') p++; return p; }
static float num(const char **p) { char *e; *p = skip(*p); float v = strtof(*p, &e); *p = e; return v; }
static bool flag(const char **p) { *p = skip(*p); bool v = **p == '1'; if (**p) (*p)++; return v; }
static void outline(const char *p)
{
    float cx = 0, cy = 0, sx = 0, sy = 0, lx = 0, ly = 0;   /* where the pen is, where this shape began, the last control point */
    char cmd = 0, last = 0;
    nseg = 0;
    for (;;) {
        p = skip(p);
        if (!*p) break;
        if (isalpha((unsigned char)*p)) cmd = *p++;
        else if (cmd == 'M') cmd = 'L'; else if (cmd == 'm') cmd = 'l';   /* more pairs after a move are lines */
        bool rel = islower((unsigned char)cmd);
        float ox = rel ? cx : 0, oy = rel ? cy : 0, x1, y1, x2, y2, x, y;
        switch (toupper((unsigned char)cmd)) {
        case 'M': x = ox + num(&p); y = oy + num(&p); edge(cx, cy, sx, sy); cx = sx = x; cy = sy = y; break;
        case 'L': x = ox + num(&p); y = oy + num(&p); edge(cx, cy, x, y); cx = x; cy = y; break;
        case 'H': x = ox + num(&p); edge(cx, cy, x, cy); cx = x; break;
        case 'V': y = oy + num(&p); edge(cx, cy, cx, y); cy = y; break;
        case 'C': x1 = ox + num(&p); y1 = oy + num(&p); x2 = ox + num(&p); y2 = oy + num(&p); x = ox + num(&p); y = oy + num(&p);
            cubic(cx, cy, x1, y1, x2, y2, x, y); lx = x2; ly = y2; cx = x; cy = y; break;
        case 'S': x1 = last == 'C' || last == 'S' ? 2 * cx - lx : cx; y1 = last == 'C' || last == 'S' ? 2 * cy - ly : cy;
            x2 = ox + num(&p); y2 = oy + num(&p); x = ox + num(&p); y = oy + num(&p);
            cubic(cx, cy, x1, y1, x2, y2, x, y); lx = x2; ly = y2; cx = x; cy = y; break;
        case 'Q': x1 = ox + num(&p); y1 = oy + num(&p); x = ox + num(&p); y = oy + num(&p);
            cubic(cx, cy, cx + 2 * (x1 - cx) / 3, cy + 2 * (y1 - cy) / 3, x + 2 * (x1 - x) / 3, y + 2 * (y1 - y) / 3, x, y); lx = x1; ly = y1; cx = x; cy = y; break;
        case 'T': x1 = last == 'Q' || last == 'T' ? 2 * cx - lx : cx; y1 = last == 'Q' || last == 'T' ? 2 * cy - ly : cy; x = ox + num(&p); y = oy + num(&p);
            cubic(cx, cy, cx + 2 * (x1 - cx) / 3, cy + 2 * (y1 - cy) / 3, x + 2 * (x1 - x) / 3, y + 2 * (y1 - y) / 3, x, y); lx = x1; ly = y1; cx = x; cy = y; break;
        case 'A': { float rx = num(&p), ry = num(&p), turn = num(&p); bool large = flag(&p), sweep = flag(&p); x = ox + num(&p); y = oy + num(&p);
            arc(cx, cy, rx, ry, turn, large, sweep, x, y); cx = x; cy = y; break; }
        case 'Z': edge(cx, cy, sx, sy); cx = sx; cy = sy; break;
        default: return;   /* a letter that is no path command: stop, and show what there is */
        }
        last = toupper((unsigned char)cmd);
    }
    edge(cx, cy, sx, sy);
}
typedef struct { float x; int dir; } cross_t;
static int by_x(const void *a, const void *b) { float d = ((const cross_t *)a)->x - ((const cross_t *)b)->x; return d < 0 ? -1 : d > 0; }
/* Fills the outline into size by size bytes of "how much of this dot is inside", 0 to 255. Each dot is looked at in
 * 4 by 4 places, which is what makes the edges soft. NULL when there is no memory. */
uint8_t *pic_icon(const char *path, int size)
{
    static cross_t hits[400];
    if (size < 8 || size > 256) return NULL;
    if (!segs) segs = heap_caps_malloc(MAX_SEG * sizeof *segs, BIG);
    uint8_t *out = heap_caps_calloc(size * size, 1, BIG);
    if (!segs || !out) { heap_caps_free(out); return NULL; }
    outline(path);
    int R = size * 4;
    float k = R / 24.0f;
    for (int row = 0; row < R; row++) {
        float y = (row + .5f) / k;
        int n = 0;
        for (int i = 0; i < nseg && n < 400; i++) {
            seg_t *s = &segs[i];
            if ((s->y0 <= y && s->y1 > y) || (s->y1 <= y && s->y0 > y)) hits[n++] = (cross_t){(s->x0 + (y - s->y0) * (s->x1 - s->x0) / (s->y1 - s->y0)) * k, s->y1 > s->y0 ? 1 : -1};
        }
        qsort(hits, n, sizeof hits[0], by_x);
        uint8_t *line = out + (row / 4) * size;
        for (int i = 0, wind = 0; i + 1 < n; i++) {
            wind += hits[i].dir;
            if (!wind) continue;   /* outside between these two crossings */
            int a = (int)(hits[i].x + .5f), b = (int)(hits[i + 1].x + .5f);
            if (a < 0) a = 0;
            if (b > R) b = R;
            for (int x = a; x < b; x++) { uint8_t *d = &line[x / 4]; if (*d < 240) *d += 16; else *d = 255; }
        }
    }
    return out;
}

/* ---------- the colour wheel ---------- */
#define WHEEL 220
/* The wheel's picture, made once: the colour by the angle from the top, clockwise; white in the middle. */
const lv_image_dsc_t *wheel_image(void)
{
    static lv_image_dsc_t dsc;
    static uint8_t *px;
    if (px) return &dsc;
    px = heap_caps_malloc(WHEEL * WHEEL * 4, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!px) return NULL;
    for (int y = 0; y < WHEEL; y++) for (int x = 0; x < WHEEL; x++) {
        float dx = x + .5f - WHEEL / 2, dy = y + .5f - WHEEL / 2, far = sqrtf(dx * dx + dy * dy) / (WHEEL / 2);
        int h = ((int)(atan2f(dx, -dy) * 180 / 3.14159265f + 360)) % 360;
        lv_color_t c = lv_color_hsv_to_rgb(h, far > 1 ? 100 : (int)(far * 100), 100);
        float edge = (1 - far) * (WHEEL / 2);   /* a soft rim, one pixel wide */
        uint8_t *o = px + (y * WHEEL + x) * 4;
        o[0] = c.blue; o[1] = c.green; o[2] = c.red; o[3] = edge <= 0 ? 0 : edge >= 1 ? 255 : (uint8_t)(edge * 255);
    }
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC; dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    dsc.header.w = dsc.header.h = WHEEL; dsc.header.stride = WHEEL * 4;
    dsc.data_size = WHEEL * WHEEL * 4; dsc.data = px;
    return &dsc;
}

/* ---------- pictures: fetched, decoded, cut to size ---------- */
typedef struct { int n, w, h; uint32_t gen; char *src; } job_t;
static QueueHandle_t jobs;

/* why: what went wrong with the picture, for the Workshop's log */
static uint8_t *decode(uint8_t *in, int len, int w, int h, int *ow, int *oh, const char **reason)
{
#define why (*reason)
    why = "";
    jpeg_dec_config_t cfg = DEFAULT_JPEG_DEC_CONFIG();
    jpeg_dec_handle_t d = NULL;
    jpeg_dec_io_t io = {.inbuf = in, .inbuf_len = len};
    jpeg_dec_header_info_t info;
    uint8_t *px = NULL;
    int need = 0;
    cfg.output_type = JPEG_PIXEL_FORMAT_RGB565_LE;
    if (jpeg_dec_open(&cfg, &d) != JPEG_ERR_OK) { why = "decoder did not open"; return NULL; }
    if (jpeg_dec_parse_header(d, &io, &info) != JPEG_ERR_OK) { jpeg_dec_close(d); why = "not a JPEG this panel reads"; return NULL; }
    jpeg_dec_close(d);
    /* made smaller while it is decoded, as far as still covers its place: an eighth at the least, sides in eights */
    float f = fmaxf((float)w / info.width, (float)h / info.height);
    if (f < .125f) f = .125f;
    *ow = info.width; *oh = info.height;
    if (f < 1) {
        int sw = ((int)ceilf(info.width * f) + 7) & ~7, sh = ((int)ceilf(info.height * f) + 7) & ~7;
        if (sw < info.width && sh < info.height) { cfg.scale.width = sw; cfg.scale.height = sh; *ow = sw; *oh = sh; }
    }
    io = (jpeg_dec_io_t){.inbuf = in, .inbuf_len = len};
    if (jpeg_dec_open(&cfg, &d) != JPEG_ERR_OK) return NULL;
    if (jpeg_dec_parse_header(d, &io, &info) == JPEG_ERR_OK && jpeg_dec_get_outbuf_len(d, &need) == JPEG_ERR_OK && need > 0 && need < 6 * 1024 * 1024
        && (px = heap_caps_aligned_calloc(16, 1, need, BIG)) != NULL) {
        io.outbuf = px;
        if (jpeg_dec_process(d, &io) != JPEG_ERR_OK) { heap_caps_free(px); px = NULL; why = "decoding failed"; }
    } else if (!why[0]) {
        why = need <= 0 ? "not a picture this panel reads" : "no memory";
    }
    jpeg_dec_close(d);
    return px;
#undef why
}
static void worker(void *arg)
{
    job_t j;
    for (;;) {
        if (xQueueReceive(jobs, &j, portMAX_DELAY) != pdTRUE) continue;
        uint8_t *in = NULL, *px = NULL, *cut = NULL;
        size_t len = 0;
        int ow = 0, oh = 0;
        char line[160];
        const char *why = "";
        /* a picture the Workshop has made to size is the same picture every time: once shown, it is on the card */
        bool keep = !strncmp(j.src, "/api/picture?", 13);
        uint8_t *had; size_t n; uint16_t wh[2] = {0, 0};
        if (keep && card_get(j.src, &had, &n)) {
            if (n > 4) memcpy(wh, had, 4);
            if (n > 4 && n == 4 + (size_t)wh[0] * wh[1] * 2) {   /* whole: its own head says how large it is */
                memmove(had, had + 4, n - 4);
                js_picture(j.n, j.gen, had, wh[0], wh[1]);
                heap_caps_free(j.src);
                continue;
            }
            heap_caps_free(had);
        }
        bool got = net_get(j.src, &in, &len);
        if (!got) why = "not fetched";
        else if (len < 4 || in[0] != 0xFF || in[1] != 0xD8) why = "not a JPEG";
        else px = decode(in, (int)len, j.w, j.h, &ow, &oh, &why);
        heap_caps_free(in);
        if (!px) { snprintf(line, sizeof line, "picture not shown: %s (%u bytes, for %dx%d)", why, (unsigned)len, j.w, j.h); net_tell_later(line); }
        else { snprintf(line, sizeof line, "picture %dx%d from %u bytes, for %dx%d", ow, oh, (unsigned)len, j.w, j.h); net_tell_later(line); }
        if (px) {
            /* the middle of it, as large as its place: what a tablet calls "cover" */
            int w = ow < j.w ? ow : j.w, h = oh < j.h ? oh : j.h, x0 = (ow - w) / 2, y0 = (oh - h) / 2;
            cut = heap_caps_malloc(w * h * 2, BIG);
            if (cut) for (int y = 0; y < h; y++) memcpy(cut + y * w * 2, px + ((y0 + y) * ow + x0) * 2, w * 2);
            heap_caps_free(px);
            if (cut && keep) {
                wh[0] = (uint16_t)w; wh[1] = (uint16_t)h;
                uint8_t *file = heap_caps_malloc(4 + w * h * 2, BIG);
                if (file) { memcpy(file, wh, 4); memcpy(file + 4, cut, w * h * 2); card_put(j.src, file, 4 + w * h * 2); heap_caps_free(file); }
            }
            if (cut) js_picture(j.n, j.gen, cut, w, h);   /* takes the picture over, or frees it when its place is gone */
        }
        heap_caps_free(j.src);
    }
}
void pic_load(int n, uint32_t gen, const char *src, int w, int h)
{
    job_t j = {.n = n, .w = w, .h = h, .gen = gen};
    if (!jobs) { jobs = xQueueCreate(80, sizeof(job_t)); for (int k = 0; k < 2; k++) xTaskCreatePinnedToCoreWithCaps(worker, "pic", 24 * 1024, NULL, 2, NULL, tskNO_AFFINITY, BIG); }   /* two at a time */
    size_t l = strlen(src) + 1;
    j.src = heap_caps_malloc(l, BIG);
    if (!j.src) return;
    memcpy(j.src, src, l);
    if (xQueueSend(jobs, &j, 0) != pdTRUE) heap_caps_free(j.src);
}
