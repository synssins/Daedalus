/* The panel on the screen: the design's pages and tiles, each showing its entity as Home Assistant reports it.
 * A touch does what the same tile does on a tablet. Nothing of the design is kept but what is drawn. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_lv_adapter.h"
#include "lvgl.h"
#include "app.h"

#define MAX_TILES 300
#define MAX_PAGES 24
typedef struct {
    char type[12], entity[72], name[48], label[32], service[64], page[32];
    int pg;
    lv_obj_t *box, *n, *l, *play;
} tile_t;
static tile_t *tiles;
static int tile_n, page_n, cur_page;
static lv_obj_t *pages[MAX_PAGES];
static char page_id[MAX_PAGES][32];
static lv_color_t fill = {0}, text_on;
static lv_opa_t fill_opa = 38;
static int radius = 22, gap = 5;
static char clock_text[64] = "";

int ui_tile_count(void) { return tile_n; }
static bool lock(void) { return esp_lv_adapter_lock(-1) == ESP_OK; }
static void unlock(void) { esp_lv_adapter_unlock(); }

static const lv_font_t *font_for(int px)
{
    static const struct { int px; const lv_font_t *f; } fonts[] = {{48, &lv_font_montserrat_48}, {40, &lv_font_montserrat_40}, {32, &lv_font_montserrat_32},
        {28, &lv_font_montserrat_28}, {24, &lv_font_montserrat_24}, {20, &lv_font_montserrat_20}, {16, &lv_font_montserrat_16}};
    for (size_t i = 0; i < sizeof fonts / sizeof fonts[0]; i++) if (px >= fonts[i].px) return fonts[i].f;
    return &lv_font_montserrat_14;
}
/* "#rrggbb" or "rgba(r,g,b,a)", as the editor writes a colour */
static void colour(const char *s, lv_color_t *c, lv_opa_t *opa)
{
    int r, g, b; float a = 1;
    if (!s) return;
    if (s[0] == '#' && strlen(s) >= 7) { unsigned v = strtoul(s + 1, NULL, 16); if (strlen(s) > 7) v >>= 8; *c = lv_color_hex(v); if (opa) *opa = 255; }
    else if (sscanf(s, "rgba(%d,%d,%d,%f)", &r, &g, &b, &a) >= 3 || sscanf(s, "rgb(%d,%d,%d)", &r, &g, &b) == 3) { *c = lv_color_make(r, g, b); if (opa) *opa = (lv_opa_t)(a * 255); }
}
static const char *str(cJSON *o, const char *k) { const char *s = cJSON_GetStringValue(cJSON_GetObjectItem(o, k)); return s ? s : ""; }
static int num(cJSON *o, const char *k, int d) { cJSON *x = cJSON_GetObjectItem(o, k); return cJSON_IsNumber(x) ? (int)x->valuedouble : d; }

/* ---------- what a tile shows ---------- */
static bool is_on(const char *s)
{
    static const char *on[] = {"on", "open", "opening", "playing", "unlocked", "home", "heat", "cool", "heat_cool", "auto", "dry", "fan_only", "cleaning", "mowing",
        "active", "triggered", "armed_home", "armed_away", "armed_night", "armed_vacation", "armed_custom_bypass", "above_horizon"};
    for (size_t i = 0; i < sizeof on / sizeof on[0]; i++) if (!strcmp(s, on[i])) return true;
    return false;
}
static void words(const char *s, char *out, size_t cap)   /* "armed_home" reads "Armed home" */
{
    size_t i = 0;
    for (; s[i] && i + 1 < cap; i++) out[i] = s[i] == '_' ? ' ' : s[i];
    out[i] = 0;
    out[0] = toupper((unsigned char)out[0]);
}
static void show(tile_t *t)
{
    char line[96] = "", name[64];
    ent_t *e = t->entity[0] ? ent_find(t->entity) : NULL;
    const char *dom_end = strchr(t->entity, '.');
    int dom = dom_end ? (int)(dom_end - t->entity) : 0;
    bool lit = false, known = e && strcmp(e->state, "unavailable") && strcmp(e->state, "unknown");
    strlcpy(name, t->name, sizeof name);
    if (!strcmp(t->type, "clock")) {
        const char *bar = strchr(clock_text, '|');
        snprintf(name, sizeof name, "%.*s", bar ? (int)(bar - clock_text) : 0, clock_text);
        strlcpy(line, bar ? bar + 1 : "", sizeof line);
    } else if (e) {
        cJSON *a = e->attrs;
        if (!name[0]) strlcpy(name, str(a, "friendly_name")[0] ? str(a, "friendly_name") : t->entity, sizeof name);
        words(e->state, line, sizeof line);
        cJSON *bri = cJSON_GetObjectItem(a, "brightness");
        if (!strncmp(t->entity, "light", dom) && !strcmp(e->state, "on") && cJSON_IsNumber(bri)) snprintf(line, sizeof line, "%d%%", (int)(bri->valuedouble * 100 / 255 + .5));
        if (!strncmp(t->entity, "sensor", dom) || !strcmp(t->type, "value")) snprintf(line, sizeof line, "%s %s", e->state, str(a, "unit_of_measurement"));
        if (!strncmp(t->entity, "weather", dom)) { cJSON *tp = cJSON_GetObjectItem(a, "temperature"); char w[40]; words(e->state, w, sizeof w);
            if (cJSON_IsNumber(tp)) snprintf(line, sizeof line, "%s  %d%s", w, (int)(tp->valuedouble + .5), str(a, "temperature_unit")); }
        if (!strcmp(t->type, "media") && str(a, "media_title")[0]) { strlcpy(name, str(a, "media_title"), sizeof name); strlcpy(line, str(a, "media_artist"), sizeof line); }
        lit = known && is_on(e->state) && strncmp(t->entity, "sensor", dom) && strncmp(t->entity, "weather", dom) && strncmp(t->entity, "sun", dom);
    } else {
        if (!name[0]) strlcpy(name, t->entity[0] ? t->entity : t->label, sizeof name);
        if (t->name[0]) strlcpy(line, t->label, sizeof line);
    }
    lv_label_set_text(t->n, name);
    lv_label_set_text(t->l, line);
    if (t->play) lv_label_set_text(t->play, e && !strcmp(e->state, "playing") ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    if (lit) {
        lv_obj_set_style_bg_color(t->box, lv_color_make(255, 222, 140), 0);
        lv_obj_set_style_bg_grad_color(t->box, lv_color_make(255, 142, 66), 0);
        lv_obj_set_style_bg_opa(t->box, 232, 0);
    } else {
        lv_obj_set_style_bg_color(t->box, fill, 0);
        lv_obj_set_style_bg_grad_color(t->box, fill, 0);
        lv_obj_set_style_bg_opa(t->box, fill_opa, 0);
    }
    lv_obj_set_style_text_color(t->box, lit ? text_on : lv_color_white(), 0);
    lv_obj_set_style_opa(t->box, e && !known ? 140 : 255, 0);
}

/* ---------- pages ---------- */
static void go_page(int k)
{
    if (k < 0 || k >= page_n) return;
    for (int i = 0; i < page_n; i++) if (i == k) lv_obj_remove_flag(pages[i], LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(pages[i], LV_OBJ_FLAG_HIDDEN);
    cur_page = k;
}
static void on_swipe(lv_event_t *ev)
{
    lv_dir_t d = lv_indev_get_gesture_dir(lv_indev_active());
    if (d == LV_DIR_LEFT) go_page(cur_page + 1);
    if (d == LV_DIR_RIGHT) go_page(cur_page - 1);
}

/* ---------- a touch ----------
 * What opens, unlocks or disarms asks first on a tablet. Those questions are not on this panel yet, so a lock, a
 * cover and an alarm panel are shown here and not operated. */
static void on_tap(lv_event_t *ev)
{
    tile_t *t = lv_event_get_user_data(ev);
    char dom[24] = "", svc[40] = "";
    const char *dot = strchr(t->entity, '.');
    if (dot) snprintf(dom, sizeof dom, "%.*s", (int)(dot - t->entity), t->entity);
    if (!strcmp(t->type, "nav")) { for (int i = 0; i < page_n; i++) if (!strcmp(page_id[i], t->page)) go_page(i); return; }
    if (!strcmp(t->type, "action") && sscanf(t->service, "%23[^.].%39s", dom, svc) == 2) { ha_call(dom, svc, t->entity, NULL); return; }
    if (!strcmp(t->type, "media")) return;   /* its three buttons do the work */
    if (!strcmp(dom, "scene") || !strcmp(dom, "script")) ha_call(dom, "turn_on", t->entity, NULL);
    else if (!strcmp(dom, "button") || !strcmp(dom, "input_button")) ha_call(dom, "press", t->entity, NULL);
    else if (!strcmp(dom, "light") || !strcmp(dom, "switch") || !strcmp(dom, "fan") || !strcmp(dom, "input_boolean") || !strcmp(dom, "automation") || !strcmp(dom, "media_player")
             || !strcmp(dom, "humidifier")) ha_call("homeassistant", "toggle", t->entity, NULL);
}

/* A player's back, play or pause, forward: the three round buttons on its tile. */
static void on_transport(lv_event_t *ev)
{
    static const char *svc[] = {"media_previous_track", "media_play_pause", "media_next_track"};
    tile_t *t = lv_event_get_user_data(ev);
    int k = lv_obj_get_index(lv_event_get_target(ev)) - 2;   /* after the name and the line */
    if (k >= 0 && k < 3) ha_call("media_player", svc[k], t->entity, NULL);
}

/* ---------- building ---------- */
static lv_obj_t *plain(lv_obj_t *parent)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}
static lv_obj_t *words_in(lv_obj_t *box, const lv_font_t *f, int w, lv_opa_t opa)
{
    lv_obj_t *l = lv_label_create(box);
    lv_obj_set_width(l, w);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_opa(l, opa, 0);
    lv_obj_set_height(l, lv_font_get_line_height(f));
    return l;
}
static void clear(void)
{
    lv_obj_clean(lv_screen_active());
    tile_n = page_n = cur_page = 0;
}
void ui_build(cJSON *d)
{
    if (!lock()) return;
    if (!tiles) tiles = heap_caps_calloc(MAX_TILES, sizeof(tile_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    clear();
    lv_obj_t *scr = lv_screen_active();
    cJSON *theme = cJSON_GetObjectItem(d, "theme"), *tt = cJSON_GetObjectItem(theme, "tile"), *grid = cJSON_GetObjectItem(d, "grid"), *page, *tile;
    lv_color_t back = lv_color_hex(0x141a5c);
    fill = lv_color_white(); fill_opa = 38; text_on = lv_color_hex(0x2b1400);
    colour(str(cJSON_GetObjectItem(theme, "background"), "color"), &back, NULL);
    colour(str(tt, "fill"), &fill, &fill_opa);
    radius = num(tt, "radius", 22); gap = num(tt, "gap", 5);
    float cw = (float)SCREEN_W / num(grid, "cols", 64), ch = (float)SCREEN_H / num(grid, "rows", 48);
    lv_obj_set_style_bg_color(scr, back, 0);
    lv_obj_set_style_bg_opa(scr, 255, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_event_cb(scr, on_swipe);
    lv_obj_add_event_cb(scr, on_swipe, LV_EVENT_GESTURE, NULL);
    const char *start = str(d, "start");
    cJSON_ArrayForEach(page, cJSON_GetObjectItem(d, "pages")) {
        if (page_n >= MAX_PAGES) break;
        lv_obj_t *pg = pages[page_n] = plain(scr);
        lv_obj_set_size(pg, SCREEN_W, SCREEN_H);
        lv_obj_add_flag(pg, LV_OBJ_FLAG_HIDDEN | LV_OBJ_FLAG_GESTURE_BUBBLE);
        strlcpy(page_id[page_n], str(page, "id"), sizeof page_id[0]);
        if (!strcmp(page_id[page_n], start)) cur_page = page_n;
        cJSON_ArrayForEach(tile, cJSON_GetObjectItem(page, "tiles")) {
            if (tile_n >= MAX_TILES) break;
            tile_t *t = &tiles[tile_n++];
            memset(t, 0, sizeof *t);
            t->pg = page_n;
            strlcpy(t->type, str(tile, "type"), sizeof t->type);
            strlcpy(t->entity, str(tile, "entity"), sizeof t->entity);
            strlcpy(t->name, str(tile, "name")[0] ? str(tile, "name") : str(tile, "text"), sizeof t->name);
            strlcpy(t->label, str(tile, "label"), sizeof t->label);
            strlcpy(t->service, str(tile, "service"), sizeof t->service);
            strlcpy(t->page, str(tile, "page"), sizeof t->page);
            int x = (int)(num(tile, "x", 0) * cw) + gap, y = (int)(num(tile, "y", 0) * ch) + gap;
            int w = (int)(num(tile, "w", 8) * cw) - 2 * gap, h = (int)(num(tile, "h", 6) * ch) - 2 * gap;
            bool flat = cJSON_IsTrue(cJSON_GetObjectItem(tile, "flat")) || !strcmp(t->type, "label"), clock = !strcmp(t->type, "clock");
            /* the size of the words follows the tile, as on a tablet */
            int u = h * .2f < w * .11f ? (int)(h * .2f) : (int)(w * .11f), pad;
            if (u > 64) u = 64;
            if (u < 14) u = 14;
            if (clock) u = h * .5f < w * .22f ? (int)(h * .5f) : (int)(w * .22f);
            pad = u / 2 < 8 ? 8 : u / 2 > 18 ? 18 : u / 2;
            lv_obj_t *box = t->box = plain(pg);
            lv_obj_set_pos(box, x, y);
            lv_obj_set_size(box, w, h);
            lv_obj_set_style_radius(box, radius, 0);
            lv_obj_set_style_clip_corner(box, true, 0);
            if (!flat) {
                lv_obj_set_style_bg_grad_dir(box, LV_GRAD_DIR_VER, 0);
                lv_obj_set_style_border_width(box, 1, 0);
                lv_obj_set_style_border_color(box, lv_color_white(), 0);
                lv_obj_set_style_border_opa(box, 80, 0);
            }
            lv_obj_set_style_translate_y(box, 2, LV_STATE_PRESSED);
            lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
            lv_obj_add_event_cb(box, on_tap, LV_EVENT_SHORT_CLICKED, t);
            const lv_font_t *fn = font_for(u), *fl = font_for(clock ? u * 2 / 5 : u * 3 / 4);
            t->n = words_in(box, fn, w - 2 * pad, 255);
            t->l = words_in(box, fl, w - 2 * pad, 214);
            int both = lv_font_get_line_height(fn) + lv_font_get_line_height(fl);
            int top = clock ? (h - both) / 2 : h - pad - both;   /* name and state sit at the foot of a button */
            bool media = !strcmp(t->type, "media");
            if (media) top = pad;   /* what plays is at the head, the buttons at the foot */
            if (top < 2) top = 2;
            lv_obj_set_pos(t->n, pad, top);
            lv_obj_set_pos(t->l, pad, top + lv_font_get_line_height(fn));
            if (media) {
                static const char *sym[] = {LV_SYMBOL_PREV, LV_SYMBOL_PLAY, LV_SYMBOL_NEXT};
                int bs = h - top - both - 2 * pad;
                if (bs > 84) bs = 84;
                if (bs < 36) bs = 36;
                for (int k = 0; k < 3; k++) {
                    lv_obj_t *b = plain(box), *s = lv_label_create(b);
                    lv_obj_set_size(b, bs, bs);
                    lv_obj_set_pos(b, pad + k * (bs + pad), h - pad - bs);
                    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
                    lv_obj_set_style_bg_color(b, lv_color_black(), 0);
                    lv_obj_set_style_bg_opa(b, 56, 0);
                    lv_obj_set_style_bg_opa(b, 110, LV_STATE_PRESSED);
                    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
                    lv_obj_add_event_cb(b, on_transport, LV_EVENT_SHORT_CLICKED, t);
                    lv_obj_set_style_text_font(s, font_for(bs * 2 / 5), 0);
                    lv_label_set_text(s, sym[k]);
                    lv_obj_center(s);
                    if (k == 1) t->play = s;
                }
            }
            show(t);
            if (flat) lv_obj_set_style_bg_opa(box, 0, 0);
        }
        page_n++;
    }
    if (page_n) go_page(cur_page);
    unlock();
}
void ui_entity_changed(const char *id)
{
    if (!lock()) return;
    for (int i = 0; i < tile_n; i++) if (!strcmp(tiles[i].entity, id)) show(&tiles[i]);
    unlock();
}
void ui_clock(const char *text)
{
    if (!lock()) return;
    strlcpy(clock_text, text, sizeof clock_text);
    for (int i = 0; i < tile_n; i++) if (!strcmp(tiles[i].type, "clock")) show(&tiles[i]);
    unlock();
}

/* ---------- before there is a design: one line in the middle of the screen ---------- */
void ui_status(const char *text)
{
    if (!lock()) return;
    clear();
    lv_obj_t *scr = lv_screen_active(), *l = lv_label_create(scr);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x10131f), 0);
    lv_obj_set_style_bg_opa(scr, 255, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    unlock();
}

/* ---------- WiFi: touch a network, type its password ---------- */
static lv_obj_t *pass_box;
static char picked[33];
static void on_key(lv_event_t *ev)
{
    if (lv_event_get_code(ev) == LV_EVENT_READY) net_wifi_chosen(picked, lv_textarea_get_text(pass_box));
}
static void on_network(lv_event_t *ev)
{
    lv_obj_t *scr = lv_screen_active(), *title, *kb;
    strlcpy(picked, lv_list_get_button_text(lv_obj_get_parent(lv_event_get_target(ev)), lv_event_get_target(ev)), sizeof picked);
    lv_obj_clean(scr);
    title = lv_label_create(scr);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
    lv_label_set_text(title, picked);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 24);
    pass_box = lv_textarea_create(scr);
    lv_textarea_set_one_line(pass_box, true);
    lv_textarea_set_placeholder_text(pass_box, "Password");
    lv_obj_set_style_text_font(pass_box, &lv_font_montserrat_24, 0);
    lv_obj_set_width(pass_box, 600);
    lv_obj_align(pass_box, LV_ALIGN_TOP_MID, 0, 72);
    kb = lv_keyboard_create(scr);
    lv_obj_set_size(kb, SCREEN_W, 380);
    lv_obj_set_style_text_font(kb, &lv_font_montserrat_24, 0);
    lv_keyboard_set_textarea(kb, pass_box);
    lv_obj_add_event_cb(kb, on_key, LV_EVENT_READY, NULL);
}
void ui_wifi_setup(const char **ssids, int count)
{
    if (!lock()) return;
    clear();
    lv_obj_t *scr = lv_screen_active(), *title = lv_label_create(scr), *list = lv_list_create(scr);
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x10131f), 0);
    lv_obj_set_style_bg_opa(scr, 255, 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_label_set_text(title, "WiFi");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 20);
    lv_obj_set_size(list, 640, 500);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 76);
    lv_obj_set_style_text_font(list, &lv_font_montserrat_24, 0);
    for (int i = 0; i < count; i++) lv_obj_add_event_cb(lv_list_add_button(list, NULL, ssids[i]), on_network, LV_EVENT_CLICKED, NULL);
    unlock();
}
