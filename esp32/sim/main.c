/* The panel's engine on a PC, with no window. The picture is kept in memory and written to a file when asked; a
 * touch is given as a line of text. So it can run beside whatever else the PC is doing, and be looked at and
 * operated by a program.
 *
 *   daedalus_sim --host homeassistant.local --port 8722 --dir work [--id sim] [--size 1024x600] [--script engine.js]
 *
 * --script runs an engine script from a file in place of the one the Workshop serves.
 *
 * It reads work/in.txt whenever that file appears, one order a line, then removes it and writes work/out.txt:
 *   tap X Y            a touch and release at that place
 *   press X Y          finger down
 *   move X Y           finger moves while down
 *   release            finger up
 *   wait MS            let time pass
 *   shot NAME          the picture as work/NAME.png
 *   script             read the engine script file again (with --script)
 *   quit
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "compat.h"
#include "lvgl.h"
#include "app.h"

int scr_w = PANEL_W, scr_h = PANEL_H, rot_now = 0;
static uint16_t *fb;
static volatile int tx, ty, tdown;
static char dir[300] = ".";
void sim_script_again(void);
void sim_net_start(const char *host, int port, const char *id, const char *script);

static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    int w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; y++) memcpy(fb + (size_t)y * scr_w + a->x1, px + (size_t)(y - a->y1) * w * 2, (size_t)w * 2);
    lv_display_flush_ready(d);
}
static void touch(lv_indev_t *in, lv_indev_data_t *data) { data->point.x = tx; data->point.y = ty; data->state = tdown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED; }
static uint32_t ticks(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

/* ---------- the picture as a PNG: not packed, so no library is needed to write it ---------- */
static uint32_t crc_table[256];
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n) { c = ~c; while (n--) c = crc_table[(c ^ *p++) & 255] ^ (c >> 8); return ~c; }
static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n)
{
    uint8_t len[4] = {n >> 24, n >> 16, n >> 8, n}, end[4];
    uint32_t c = crc(crc(0, (const uint8_t *)type, 4), data, n);
    end[0] = c >> 24; end[1] = c >> 16; end[2] = c >> 8; end[3] = c;
    fwrite(len, 1, 4, f); fwrite(type, 1, 4, f); fwrite(data, 1, n, f); fwrite(end, 1, 4, f);
}
static void shot(const char *name)
{
    char path[400];
    snprintf(path, sizeof path, "%s/%s.png", dir, name);
    if (!crc_table[255]) for (uint32_t n = 0; n < 256; n++) { uint32_t c = n; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; crc_table[n] = c; }
    size_t row = 1 + (size_t)scr_w * 3, raw = row * scr_h, blocks = raw / 65535 + 1, zn = 2 + raw + blocks * 5 + 4;
    uint8_t *img = malloc(raw), *z = malloc(zn), *o = z;
    esp_lv_adapter_lock(-1);
    for (int y = 0; y < scr_h; y++) { uint8_t *r = img + y * row; *r++ = 0; for (int x = 0; x < scr_w; x++) { uint16_t p = fb[(size_t)y * scr_w + x];
        *r++ = (p >> 8 & 0xF8) | (p >> 13); *r++ = (p >> 3 & 0xFC) | (p >> 9 & 3); *r++ = (p << 3 & 0xF8) | (p >> 2 & 7); } }
    esp_lv_adapter_unlock();
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw; i++) { a = (a + img[i]) % 65521; b = (b + a) % 65521; }
    *o++ = 0x78; *o++ = 0x01;
    for (size_t at = 0; at < raw; at += 65535) { size_t n = raw - at < 65535 ? raw - at : 65535; *o++ = at + n >= raw; *o++ = n; *o++ = n >> 8; *o++ = ~n; *o++ = ~n >> 8; memcpy(o, img + at, n); o += n; }
    *o++ = b >> 8; *o++ = b; *o++ = a >> 8; *o++ = a;
    FILE *f = fopen(path, "wb");
    if (f) {
        uint8_t head[13] = {scr_w >> 24, scr_w >> 16, scr_w >> 8, scr_w, scr_h >> 24, scr_h >> 16, scr_h >> 8, scr_h, 8, 2, 0, 0, 0};
        fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
        chunk(f, "IHDR", head, 13); chunk(f, "IDAT", z, (uint32_t)(o - z)); chunk(f, "IEND", NULL, 0);
        fclose(f);
    }
    free(img); free(z);
}

static void orders(void)
{
    char in[340], out[340], line[200];
    snprintf(in, sizeof in, "%s/in.txt", dir); snprintf(out, sizeof out, "%s/out.txt", dir);
    for (int n = 0;; n++) {
        FILE *f = fopen(in, "r");
        if (!f) { usleep(100000); continue; }
        remove(out);
        while (fgets(line, sizeof line, f)) {
            int x, y; char name[120];
            if (sscanf(line, "tap %d %d", &x, &y) == 2) { tx = x; ty = y; tdown = 1; usleep(120000); tdown = 0; usleep(250000); }
            else if (sscanf(line, "press %d %d", &x, &y) == 2) { tx = x; ty = y; tdown = 1; usleep(80000); }
            else if (sscanf(line, "move %d %d", &x, &y) == 2) { tx = x; ty = y; usleep(60000); }
            else if (!strncmp(line, "release", 7)) { tdown = 0; usleep(200000); }
            else if (sscanf(line, "wait %d", &x) == 1) usleep((useconds_t)x * 1000);
            else if (sscanf(line, "shot %100s", name) == 1) shot(name);
            else if (!strncmp(line, "script", 6)) { sim_script_again(); usleep(1500000); }
            else if (!strncmp(line, "quit", 4)) { fclose(f); remove(in); exit(0); }
        }
        fclose(f);
        remove(in);
        f = fopen(out, "w");
        if (f) { fprintf(f, "done %d\n", n); fclose(f); }
    }
}
static void screen_task(void *arg)
{
    for (;;) { esp_lv_adapter_lock(-1); lv_timer_handler(); esp_lv_adapter_unlock(); usleep(5000); }
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1", *id = "sim", *script = NULL;
    int port = 8722;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--host")) host = argv[i + 1];
        else if (!strcmp(argv[i], "--port")) port = atoi(argv[i + 1]);
        else if (!strcmp(argv[i], "--dir")) strlcpy(dir, argv[i + 1], sizeof dir);
        else if (!strcmp(argv[i], "--id")) id = argv[i + 1];
        else if (!strcmp(argv[i], "--script")) script = argv[i + 1];
        else if (!strcmp(argv[i], "--size")) sscanf(argv[i + 1], "%dx%d", &scr_w, &scr_h);
    }
    fb = calloc((size_t)scr_w * scr_h, 2);
    esp_lv_adapter_lock(-1);
    lv_init();
    lv_tick_set_cb(ticks);
    lv_display_t *d = lv_display_create(scr_w, scr_h);
    size_t n = (size_t)scr_w * scr_h * 2;
    lv_display_set_buffers(d, malloc(n), NULL, n, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, touch);
    esp_lv_adapter_unlock();
    xTaskCreatePinnedToCoreWithCaps(screen_task, "screen", 0, NULL, 0, NULL, 0, 0);
    card_start();
    js_start();
    sim_net_start(host, port, id, script);
    orders();
    return 0;
}
