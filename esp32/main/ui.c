/* The panel on the screen: the design's pages and tiles, each showing its entity as Home Assistant reports it.
 * A touch does what the same tile does on a tablet. Nothing of the design is kept but what is drawn. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_lv_adapter.h"
#include "esp_timer.h"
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

/* ---------- the popup: one box over the panel, closed by its cross, a touch beside it, or 30 quiet seconds ---------- */
static lv_obj_t *pop, *pop_head, *pop_power, *pop_sub, *pop_bri, *pop_ct, *pop_hue, *pin_dots;
static lv_timer_t *pop_timer;
static char pop_ent[72], pin_code[12];
static bool guard_on = true;
static struct { char dom[24], svc[40], ent[72]; bool code; } todo;

static void pop_close(void)
{
    if (pop) lv_obj_delete_async(pop);
    if (pop_timer) lv_timer_delete(pop_timer);
    pop = pop_head = pop_power = pop_sub = pop_bri = pop_ct = pop_hue = pin_dots = NULL; pop_timer = NULL; pop_ent[0] = 0;
}
static void pop_timeout(lv_timer_t *t) { pop_close(); }
static void pop_touched(lv_event_t *ev) { if (pop_timer) lv_timer_reset(pop_timer); }
static void pop_beside(lv_event_t *ev) { if (lv_event_get_target(ev) == lv_event_get_current_target(ev)) pop_close(); }
static void pop_cross(lv_event_t *ev) { pop_close(); }
static lv_obj_t *button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, void *user)
{
    lv_obj_t *b = lv_obj_create(parent), *l = lv_label_create(b);
    lv_obj_remove_style_all(b);
    lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(b, 30, 0); lv_obj_set_style_pad_ver(b, 14, 0);
    lv_obj_set_style_radius(b, 14, 0);
    lv_obj_set_style_bg_color(b, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(b, 36, 0);
    lv_obj_set_style_bg_opa(b, 90, LV_STATE_PRESSED);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
    lv_label_set_text(l, text);
    lv_obj_center(l);
    return b;
}
/* Opens the box with a name at its head and gives back the place for what goes in it. */
static lv_obj_t *pop_open(const char *title, lv_flex_flow_t flow)
{
    pop_close();
    lv_obj_t *back = pop = lv_obj_create(lv_layer_top()), *box, *head, *name, *x, *body;
    lv_obj_remove_style_all(back);
    lv_obj_set_size(back, scr_w, scr_h);
    lv_obj_set_style_bg_color(back, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(back, 110, 0);
    lv_obj_add_flag(back, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(back, pop_beside, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(back, pop_touched, LV_EVENT_PRESSED, NULL);
    box = lv_obj_create(back);
    lv_obj_remove_style_all(box);
    lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(box, scr_w - 32, 0);
    lv_obj_center(box);
    lv_obj_set_style_bg_color(box, lv_color_make(28, 30, 44), 0);
    lv_obj_set_style_bg_opa(box, 250, 0);
    lv_obj_set_style_radius(box, 24, 0);
    lv_obj_set_style_pad_all(box, 26, 0);
    lv_obj_set_style_pad_row(box, 20, 0);
    lv_obj_set_style_text_color(box, lv_color_white(), 0);
    lv_obj_set_style_text_font(box, &lv_font_montserrat_24, 0);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_flag(box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_EVENT_BUBBLE);   /* a touch inside is not a touch beside, and it keeps the box open */
    head = pop_head = lv_obj_create(box);
    lv_obj_remove_style_all(head);
    lv_obj_set_size(head, LV_PCT(100), LV_SIZE_CONTENT);   /* as wide as the box, so the cross is in its corner */
    lv_obj_set_style_min_width(box, 360, 0);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(head, 16, 0);
    name = lv_obj_create(head);
    lv_obj_remove_style_all(name);
    lv_obj_set_size(name, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(name, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_grow(name, 1);
    lv_label_set_text(lv_label_create(name), title);
    pop_sub = lv_label_create(name);
    lv_obj_set_style_text_font(pop_sub, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_opa(pop_sub, 190, 0);
    lv_label_set_text(pop_sub, "");
    x = button(head, LV_SYMBOL_CLOSE, pop_cross, NULL);
    lv_obj_set_style_radius(x, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_all(x, 14, 0);
    body = lv_obj_create(box);
    lv_obj_remove_style_all(body);
    lv_obj_set_size(body, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(body, flow);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(body, 18, 0);
    lv_obj_set_style_pad_row(body, 14, 0);
    pop_timer = lv_timer_create(pop_timeout, 30000, NULL);
    lv_timer_set_repeat_count(pop_timer, -1);
    return body;
}

/* ---------- the code of a lock or an alarm: typed here, checked by Home Assistant ---------- */
static void pin_key(lv_event_t *ev)
{
    lv_obj_t *m = lv_event_get_target(ev);
    const char *k = lv_buttonmatrix_get_button_text(m, lv_buttonmatrix_get_selected_button(m));
    size_t n = strlen(pin_code);
    char dots[12] = "";
    if (!k) return;
    if (!strcmp(k, LV_SYMBOL_OK)) {
        cJSON *d = cJSON_CreateObject();
        cJSON_AddStringToObject(d, "code", pin_code);
        ha_call(todo.dom, todo.svc, todo.ent, d);
        memset(pin_code, 0, sizeof pin_code);
        pop_close();
        return;
    }
    if (!strcmp(k, LV_SYMBOL_BACKSPACE)) { if (n) pin_code[n - 1] = 0; }
    else if (n + 1 < sizeof pin_code) { pin_code[n] = k[0]; pin_code[n + 1] = 0; }
    for (size_t i = 0; i < strlen(pin_code); i++) dots[i] = '*';
    lv_label_set_text(pin_dots, dots);
}
static void pin_pop(const char *title)
{
    static const char *keys[] = {"1", "2", "3", "\n", "4", "5", "6", "\n", "7", "8", "9", "\n", LV_SYMBOL_BACKSPACE, "0", LV_SYMBOL_OK, ""};
    lv_obj_t *body = pop_open(title, LV_FLEX_FLOW_COLUMN), *m;
    memset(pin_code, 0, sizeof pin_code);
    pin_dots = lv_label_create(body);
    lv_obj_set_style_text_font(pin_dots, &lv_font_montserrat_32, 0);
    lv_label_set_text(pin_dots, "");
    m = lv_buttonmatrix_create(body);
    lv_buttonmatrix_set_map(m, keys);
    lv_obj_set_size(m, 330, 360);
    lv_obj_set_style_bg_opa(m, 0, 0);
    lv_obj_set_style_border_width(m, 0, 0);
    lv_obj_set_style_text_font(m, &lv_font_montserrat_28, 0);
    lv_obj_set_style_bg_color(m, lv_color_white(), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(m, 36, LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(m, 90, LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(m, lv_color_white(), LV_PART_ITEMS);
    lv_obj_set_style_radius(m, 14, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(m, 0, LV_PART_ITEMS);
    lv_obj_add_event_cb(m, pin_key, LV_EVENT_VALUE_CHANGED, NULL);
}
/* ---------- what opens, unlocks or disarms asks first ---------- */
static void do_todo(void)
{
    char title[80];
    if (todo.code) { snprintf(title, sizeof title, "Code"); pin_pop(title); }
    else { ha_call(todo.dom, todo.svc, todo.ent, NULL); pop_close(); }
}
static void ask_yes(lv_event_t *ev) { do_todo(); }
static void ask(const char *verb, const char *name, const char *dom, const char *svc, const char *ent, bool code)
{
    char q[100];
    strlcpy(todo.dom, dom, sizeof todo.dom); strlcpy(todo.svc, svc, sizeof todo.svc); strlcpy(todo.ent, ent, sizeof todo.ent); todo.code = code;
    if (!guard_on) { if (code) pin_pop("Code"); else ha_call(dom, svc, ent, NULL); return; }   /* the panel's switch: no questions */
    snprintf(q, sizeof q, "%s %s?", verb, name);
    lv_obj_t *body = pop_open(q, LV_FLEX_FLOW_ROW);
    button(body, "Yes", ask_yes, NULL);
    button(body, "No", pop_cross, NULL);
}
/* ---------- an alarm panel: the ways of arming it supports ---------- */
static void alarm_pick(lv_event_t *ev)
{
    const char *svc = lv_event_get_user_data(ev);
    ent_t *e = ent_find(pop_ent);
    bool disarm = !strcmp(svc, "alarm_disarm"), code = e && str(e->attrs, "code_format")[0] && (disarm || !cJSON_IsFalse(cJSON_GetObjectItem(e->attrs, "code_arm_required")));
    char ent[72];
    strlcpy(ent, pop_ent, sizeof ent);
    strlcpy(todo.dom, "alarm_control_panel", sizeof todo.dom); strlcpy(todo.svc, svc, sizeof todo.svc); strlcpy(todo.ent, ent, sizeof todo.ent); todo.code = code;
    do_todo();
}
static void alarm_pop(const char *ent, const char *name)
{
    static const struct { int bit; const char *svc, *text; } ways[] = {{0, "alarm_disarm", "Disarm"}, {1, "alarm_arm_home", "Arm home"}, {2, "alarm_arm_away", "Arm away"},
        {4, "alarm_arm_night", "Arm night"}, {32, "alarm_arm_vacation", "Arm vacation"}, {16, "alarm_arm_custom_bypass", "Arm custom"}};
    ent_t *e = ent_find(ent);
    int f = e ? num(e->attrs, "supported_features", 0) : 0;
    char st[48];
    lv_obj_t *body = pop_open(name, LV_FLEX_FLOW_COLUMN);
    strlcpy(pop_ent, ent, sizeof pop_ent);
    if (e) { words(e->state, st, sizeof st); lv_label_set_text(pop_sub, st); }
    for (size_t i = 0; i < sizeof ways / sizeof ways[0]; i++) if (!ways[i].bit || f & ways[i].bit) lv_obj_set_width(button(body, ways[i].text, alarm_pick, (void *)ways[i].svc), 300);
}

/* ---------- a light: as on a tablet. Left to right: level, warm to cool white, the colour wheel with the light's
 * effects under it; the lights of a group under those. Only what the light has. A value follows the finger and is
 * sent on the way, and setting one switches an off light on at that value. ---------- */
#define WHEEL 220
#define MAX_MEM 16
static lv_obj_t *pop_wheel, *wheel_mark, *pop_fx, *chips[MAX_MEM];
static char chip_ent[MAX_MEM][72], up_ent[72], up_name[64], pop_name[64];
static int chip_n, lh, ls;
static int64_t hold_until, last_sent;
static void light_pop(const char *ent, const char *name, const char *from, const char *from_name);

static bool has_mode(ent_t *e, const char *m)
{
    cJSON *x; cJSON_ArrayForEach(x, cJSON_GetObjectItem(e->attrs, "supported_color_modes")) if (cJSON_IsString(x) && !strcmp(x->valuestring, m)) return true;
    return false;
}
static bool dimmable(ent_t *e)
{
    cJSON *x; cJSON_ArrayForEach(x, cJSON_GetObjectItem(e->attrs, "supported_color_modes")) if (cJSON_IsString(x) && strcmp(x->valuestring, "onoff")) return true;
    return false;
}
static bool coloured(ent_t *e) { return has_mode(e, "hs") || has_mode(e, "rgb") || has_mode(e, "rgbw") || has_mode(e, "rgbww") || has_mode(e, "xy"); }
static bool tunable(ent_t *e) { return has_mode(e, "color_temp") || has_mode(e, "rgbww"); }
static bool no_effect(const char *s) { return !strcasecmp(s, "off") || !strcasecmp(s, "none"); }

static void wheel_place(bool shown)
{
    float g = lh * 3.14159265f / 180, r = ls / 100.0f * (WHEEL / 2);
    if (!wheel_mark) return;
    lv_obj_set_pos(wheel_mark, (int)(WHEEL / 2 + sinf(g) * r) - 13, (int)(WHEEL / 2 - cosf(g) * r) - 13);
    if (shown) lv_obj_remove_flag(wheel_mark, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(wheel_mark, LV_OBJ_FLAG_HIDDEN);
}
static void light_show(void)   /* the controls follow the light, except for two seconds after a finger was on them */
{
    ent_t *e = ent_find(pop_ent);
    char line[64] = "", st[40];
    if (!e || !pop_sub) return;
    cJSON *a = e->attrs, *b = cJSON_GetObjectItem(a, "brightness"), *k = cJSON_GetObjectItem(a, "color_temp_kelvin"), *hs = cJSON_GetObjectItem(a, "hs_color"), *rgb = cJSON_GetObjectItem(a, "rgb_color");
    bool on = !strcmp(e->state, "on"), white = !strcmp(str(a, "color_mode"), "color_temp") || !coloured(e);
    int pct = cJSON_IsNumber(b) ? (int)(b->valuedouble / 2.55 + .5) : 0;
    /* beside the level: the white a tunable light is at, or its colour as a hex code */
    if (!on) { words(e->state, st, sizeof st); strlcpy(line, st, sizeof line); }
    else if (white && cJSON_IsNumber(k)) snprintf(line, sizeof line, "%d%%  %dK", pct, (int)k->valuedouble);
    else if (!white && cJSON_GetArraySize(rgb) == 3) snprintf(line, sizeof line, "%d%%  #%02X%02X%02X", pct, (int)cJSON_GetNumberValue(cJSON_GetArrayItem(rgb, 0)),
        (int)cJSON_GetNumberValue(cJSON_GetArrayItem(rgb, 1)), (int)cJSON_GetNumberValue(cJSON_GetArrayItem(rgb, 2)));
    else snprintf(line, sizeof line, "%d%%", pct);
    lv_label_set_text(pop_sub, line);
    if (pop_power) {
        lv_obj_set_style_bg_color(pop_power, on ? lv_color_make(255, 190, 100) : lv_color_white(), 0);
        lv_obj_set_style_bg_opa(pop_power, on ? 235 : 36, 0);
        lv_obj_set_style_text_color(pop_power, on ? text_on : lv_color_white(), 0);
    }
    for (int i = 0; i < chip_n; i++) {
        ent_t *m = ent_find(chip_ent[i]);
        bool lit = m && is_on(m->state), gone = !m || !strcmp(m->state, "unavailable");
        lv_obj_set_style_bg_color(chips[i], lit ? lv_color_make(255, 190, 100) : lv_color_white(), 0);
        lv_obj_set_style_bg_opa(chips[i], lit ? 235 : 36, 0);
        lv_obj_set_style_text_color(chips[i], lit ? text_on : lv_color_white(), 0);
        lv_obj_set_style_opa(chips[i], gone ? 128 : 255, 0);
    }
    if (pop_fx) {
        const char *fx = str(a, "effect");
        int at = 0, i = 0; cJSON *x;
        cJSON_ArrayForEach(x, cJSON_GetObjectItem(a, "effect_list")) { if (cJSON_IsString(x) && !strcmp(x->valuestring, fx)) at = i; i++; }
        if (on && fx[0] && !no_effect(fx)) { lv_dropdown_set_text(pop_fx, NULL); lv_dropdown_set_selected(pop_fx, at); } else lv_dropdown_set_text(pop_fx, "Effect");
    }
    if (esp_timer_get_time() < hold_until) return;
    if (pop_bri) lv_slider_set_value(pop_bri, on ? pct : 0, LV_ANIM_OFF);
    /* the mark sits on whichever of the two the light is using: the white bar or the colour wheel */
    if (pop_ct) { if (cJSON_IsNumber(k)) lv_slider_set_value(pop_ct, (int)k->valuedouble, LV_ANIM_OFF); lv_obj_set_style_opa(pop_ct, white ? 255 : 0, LV_PART_KNOB); }
    if (cJSON_GetArraySize(hs) == 2) { lh = (int)cJSON_GetNumberValue(cJSON_GetArrayItem(hs, 0)); ls = (int)cJSON_GetNumberValue(cJSON_GetArrayItem(hs, 1)); }
    wheel_place(!(white && pop_ct));
}
/* Each step fades into the next, so a drag reads as one smooth change. A step is sent at most every 300 ms on the
 * way, and always when the finger lets go. */
static void light_send(cJSON *d, bool colour, bool now)
{
    int64_t t = esp_timer_get_time();
    ent_t *e = ent_find(pop_ent);
    hold_until = t + 2000000;
    if (pop_timer) lv_timer_reset(pop_timer);
    if (!now && t - last_sent < 300000) { cJSON_Delete(d); return; }
    last_sent = t;
    /* a new white or colour would not show under a running effect: the light's own "no effect" goes with it */
    if (colour && e && str(e->attrs, "effect")[0] && !no_effect(str(e->attrs, "effect"))) {
        cJSON *x; cJSON_ArrayForEach(x, cJSON_GetObjectItem(e->attrs, "effect_list")) if (cJSON_IsString(x) && no_effect(x->valuestring)) { cJSON_AddStringToObject(d, "effect", x->valuestring); break; }
    }
    cJSON_AddNumberToObject(d, "transition", 0.3);
    ha_call("light", "turn_on", pop_ent, d);
}
static void bar_moved(lv_event_t *ev)
{
    lv_obj_t *s = lv_event_get_target(ev);
    cJSON *d = cJSON_CreateObject();
    int v = lv_slider_get_value(s);
    bool now = lv_event_get_code(ev) == LV_EVENT_RELEASED;
    if (s == pop_bri) { cJSON_AddNumberToObject(d, "brightness_pct", v < 1 ? 1 : v); light_send(d, false, now); }
    else { cJSON_AddNumberToObject(d, "color_temp_kelvin", (v + 25) / 50 * 50); lv_obj_set_style_opa(s, 255, LV_PART_KNOB); wheel_place(false); light_send(d, true, now); }
}
static void wheel_moved(lv_event_t *ev)
{
    lv_point_t p; lv_area_t c;
    lv_indev_t *in = lv_indev_active();
    if (!in) return;
    lv_indev_get_point(in, &p);
    lv_obj_get_coords(pop_wheel, &c);
    float dx = (p.x - c.x1) / (float)WHEEL - .5f, dy = (p.y - c.y1) / (float)WHEEL - .5f, far = sqrtf(dx * dx + dy * dy) * 2;
    lh = ((int)(atan2f(dx, -dy) * 180 / 3.14159265f + 360.5f)) % 360;
    ls = (int)((far > 1 ? 1 : far) * 100 + .5f);
    wheel_place(true);
    if (pop_ct) lv_obj_set_style_opa(pop_ct, 0, LV_PART_KNOB);
    cJSON *d = cJSON_CreateObject(), *hs = cJSON_AddArrayToObject(d, "hs_color");
    cJSON_AddItemToArray(hs, cJSON_CreateNumber(lh)); cJSON_AddItemToArray(hs, cJSON_CreateNumber(ls));
    light_send(d, true, lv_event_get_code(ev) == LV_EVENT_RELEASED);
}
static void fx_picked(lv_event_t *ev)
{
    char name[64];
    cJSON *d = cJSON_CreateObject();
    lv_dropdown_get_selected_str(pop_fx, name, sizeof name);
    cJSON_AddStringToObject(d, "effect", name);
    ha_call("light", "turn_on", pop_ent, d);
    if (pop_timer) lv_timer_reset(pop_timer);
}
static void light_power(lv_event_t *ev) { ha_call("light", "toggle", pop_ent, NULL); }
static void light_back(lv_event_t *ev) { char e[72], n[64]; strlcpy(e, up_ent, sizeof e); strlcpy(n, up_name, sizeof n); light_pop(e, n, NULL, NULL); }
/* One of a group's lights by itself, with a way back to the group; a light that only switches, switches. */
static void chip_tapped(lv_event_t *ev)
{
    int k = (int)(intptr_t)lv_event_get_user_data(ev);
    ent_t *m = k < chip_n ? ent_find(chip_ent[k]) : NULL;
    char ent[72], name[64], from[72], from_name[64];
    if (!m || !strcmp(m->state, "unavailable")) return;
    strlcpy(ent, chip_ent[k], sizeof ent); strlcpy(from, pop_ent, sizeof from); strlcpy(from_name, pop_name, sizeof from_name);
    strlcpy(name, str(m->attrs, "friendly_name")[0] ? str(m->attrs, "friendly_name") : ent, sizeof name);
    if (!strncmp(ent, "light.", 6) && dimmable(m)) light_pop(ent, name, from, from_name); else ha_call("homeassistant", "toggle", ent, NULL);
}
static lv_obj_t *bar(lv_obj_t *parent, int lo, int hi, const lv_grad_dsc_t *grad)
{
    lv_obj_t *s = lv_slider_create(parent);
    lv_obj_set_size(s, 92, scr_h < 520 ? 220 : 280);
    lv_slider_set_range(s, lo, hi);
    lv_obj_set_style_radius(s, 24, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s, 255, LV_PART_MAIN);
    lv_obj_set_style_bg_grad(s, grad, LV_PART_MAIN);
    lv_obj_set_style_border_width(s, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(s, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_opa(s, 70, LV_PART_MAIN);
    /* the mark travels a little short of both ends, so it never leaves the bar */
    lv_obj_set_style_pad_ver(s, 14, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s, 0, LV_PART_INDICATOR);
    /* the mark: a white line across the bar where the value is, with a dark edge so it shows on any colour */
    lv_obj_set_style_bg_color(s, lv_color_white(), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(s, 255, LV_PART_KNOB);
    lv_obj_set_style_radius(s, 5, LV_PART_KNOB);
    lv_obj_set_style_pad_ver(s, -41, LV_PART_KNOB);
    lv_obj_set_style_pad_hor(s, -7, LV_PART_KNOB);
    lv_obj_set_style_shadow_width(s, 0, LV_PART_KNOB);
    lv_obj_set_style_outline_width(s, 2, LV_PART_KNOB);
    lv_obj_set_style_outline_color(s, lv_color_make(28, 30, 44), LV_PART_KNOB);
    lv_obj_set_style_outline_opa(s, 230, LV_PART_KNOB);
    lv_obj_add_event_cb(s, bar_moved, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(s, bar_moved, LV_EVENT_RELEASED, NULL);
    return s;
}
/* The wheel's picture, made once: the colour by the angle from the top, clockwise; white in the middle. */
static const lv_image_dsc_t *wheel_image(void)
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
static lv_obj_t *round_button(const char *symbol, lv_event_cb_t cb, int index)
{
    lv_obj_t *b = button(pop_head, symbol, cb, NULL);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_all(b, 14, 0);
    lv_obj_move_to_index(b, index);
    return b;
}
static void light_pop(const char *ent, const char *name, const char *from, const char *from_name)
{
    static lv_grad_dsc_t level, white;
    static bool made;
    static char *fx_text;
    ent_t *e = ent_find(ent);
    if (!e) return;
    if (!made) {
        made = true;
        level.dir = white.dir = LV_GRAD_DIR_VER;
        level.stops_count = 2; white.stops_count = 3;
        level.stops[0] = (lv_grad_stop_t){.color = lv_color_make(255, 243, 196), .opa = 255, .frac = 0};
        level.stops[1] = (lv_grad_stop_t){.color = lv_color_make(43, 42, 51), .opa = 255, .frac = 255};
        white.stops[0] = (lv_grad_stop_t){.color = lv_color_make(188, 216, 255), .opa = 255, .frac = 0};
        white.stops[1] = (lv_grad_stop_t){.color = lv_color_white(), .opa = 255, .frac = 128};
        white.stops[2] = (lv_grad_stop_t){.color = lv_color_make(255, 176, 96), .opa = 255, .frac = 255};
    }
    char ent_c[72], name_c[64], from_c[72] = "", from_name_c[64] = "";   /* the names may be the old popup's own, which is cleared next */
    strlcpy(ent_c, ent, sizeof ent_c); strlcpy(name_c, name, sizeof name_c);
    if (from) { strlcpy(from_c, from, sizeof from_c); strlcpy(from_name_c, from_name, sizeof from_name_c); }
    lv_obj_t *body = pop_open(name_c, LV_FLEX_FLOW_ROW), *box = lv_obj_get_parent(body), *side = NULL;
    strlcpy(pop_ent, ent_c, sizeof pop_ent); strlcpy(pop_name, name_c, sizeof pop_name);
    strlcpy(up_ent, from_c, sizeof up_ent); strlcpy(up_name, from_name_c, sizeof up_name);
    pop_wheel = wheel_mark = pop_fx = NULL; chip_n = 0; hold_until = 0;
    lv_obj_set_style_pad_column(body, 24, 0);
    /* power at the head of the box, left of the cross; opened from a group, a way back to it left of that */
    pop_power = round_button(LV_SYMBOL_POWER, light_power, 1);
    if (up_ent[0]) round_button(LV_SYMBOL_LEFT, light_back, 1);
    pop_bri = bar(body, 0, 100, &level);
    if (tunable(e)) pop_ct = bar(body, num(e->attrs, "min_color_temp_kelvin", 2000), num(e->attrs, "max_color_temp_kelvin", 6500), &white);
    cJSON *fxl = cJSON_GetObjectItem(e->attrs, "effect_list");
    if (coloured(e) || cJSON_GetArraySize(fxl) > 0) {
        side = lv_obj_create(body);
        lv_obj_remove_style_all(side);
        lv_obj_set_size(side, WHEEL, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(side, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_style_pad_row(side, 14, 0);
    }
    if (coloured(e) && wheel_image()) {
        pop_wheel = lv_image_create(side);
        lv_image_set_src(pop_wheel, wheel_image());
        lv_obj_set_size(pop_wheel, WHEEL, WHEEL);
        lv_obj_add_flag(pop_wheel, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_remove_flag(pop_wheel, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(pop_wheel, wheel_moved, LV_EVENT_PRESSED, NULL);
        lv_obj_add_event_cb(pop_wheel, wheel_moved, LV_EVENT_PRESSING, NULL);
        lv_obj_add_event_cb(pop_wheel, wheel_moved, LV_EVENT_RELEASED, NULL);
        wheel_mark = lv_obj_create(pop_wheel);
        lv_obj_remove_style_all(wheel_mark);
        lv_obj_set_size(wheel_mark, 26, 26);
        lv_obj_set_style_radius(wheel_mark, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(wheel_mark, lv_color_white(), 0);
        lv_obj_set_style_bg_opa(wheel_mark, 255, 0);
        lv_obj_set_style_border_width(wheel_mark, 2, 0);
        lv_obj_set_style_border_color(wheel_mark, lv_color_make(28, 30, 44), 0);
        lv_obj_remove_flag(wheel_mark, LV_OBJ_FLAG_CLICKABLE);
    }
    if (cJSON_GetArraySize(fxl) > 0) {
        /* the light's effects, in a list that opens upward from its well */
        size_t cap = 16; cJSON *x;
        cJSON_ArrayForEach(x, fxl) if (cJSON_IsString(x)) cap += strlen(x->valuestring) + 1;
        heap_caps_free(fx_text); fx_text = heap_caps_malloc(cap, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (fx_text) {
            fx_text[0] = 0;
            cJSON_ArrayForEach(x, fxl) if (cJSON_IsString(x)) { if (fx_text[0]) strcat(fx_text, "\n"); strcat(fx_text, x->valuestring); }
            pop_fx = lv_dropdown_create(side);
            lv_dropdown_set_options(pop_fx, fx_text);
            lv_dropdown_set_dir(pop_fx, LV_DIR_TOP);
            lv_obj_set_size(pop_fx, WHEEL, 48);
            lv_obj_set_style_radius(pop_fx, 24, 0);
            lv_obj_set_style_bg_color(pop_fx, lv_color_white(), 0);
            lv_obj_set_style_bg_opa(pop_fx, 30, 0);
            lv_obj_set_style_border_width(pop_fx, 1, 0);
            lv_obj_set_style_border_color(pop_fx, lv_color_white(), 0);
            lv_obj_set_style_border_opa(pop_fx, 70, 0);
            lv_obj_set_style_text_color(pop_fx, lv_color_white(), 0);
            lv_obj_set_style_text_font(pop_fx, &lv_font_montserrat_20, 0);
            lv_obj_set_style_pad_hor(pop_fx, 18, 0);
            lv_obj_t *list = lv_dropdown_get_list(pop_fx);
            lv_obj_set_style_bg_color(list, lv_color_make(40, 42, 58), 0);
            lv_obj_set_style_text_color(list, lv_color_white(), 0);
            lv_obj_set_style_text_font(list, &lv_font_montserrat_20, 0);
            lv_obj_set_style_radius(list, 24, 0);
            lv_obj_set_style_border_color(list, lv_color_white(), 0);
            lv_obj_set_style_border_opa(list, 70, 0);
            lv_obj_set_style_max_height(list, 240, 0);
            lv_obj_set_style_bg_color(list, lv_color_white(), LV_PART_SELECTED | LV_STATE_CHECKED);
            lv_obj_set_style_bg_opa(list, 56, LV_PART_SELECTED | LV_STATE_CHECKED);
            lv_obj_add_event_cb(pop_fx, fx_picked, LV_EVENT_VALUE_CHANGED, NULL);
        }
    }
    /* a group Home Assistant knows the members of: each one under the controls, to open by itself */
    cJSON *mem = cJSON_GetObjectItem(e->attrs, "entity_id"), *m;
    if (cJSON_GetArraySize(mem) > 0) {
        lv_obj_t *row = lv_obj_create(box);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_style_pad_column(row, 10, 0);
        lv_obj_set_style_pad_row(row, 10, 0);
        lv_obj_set_style_text_font(row, &lv_font_montserrat_16, 0);
        cJSON_ArrayForEach(m, mem) {
            ent_t *me = cJSON_IsString(m) ? ent_find(m->valuestring) : NULL;
            if (!me || chip_n >= MAX_MEM) continue;
            const char *full = str(me->attrs, "friendly_name")[0] ? str(me->attrs, "friendly_name") : me->id;
            size_t same = strlen(name_c);   /* "Office Fan RGB1" under "Office Fan RGB" reads "1"; a name that is not the group's start stays whole */
            const char *shown = !strncmp(full, name_c, same) && full[same] ? full + same + (full[same] == ' ') : full;
            strlcpy(chip_ent[chip_n], me->id, sizeof chip_ent[0]);
            chips[chip_n] = button(row, shown, chip_tapped, (void *)(intptr_t)chip_n);
            lv_obj_set_style_pad_hor(chips[chip_n], 18, 0); lv_obj_set_style_pad_ver(chips[chip_n], 10, 0);
            chip_n++;
        }
    }
    light_show();
}

/* ---------- a touch ---------- */
static void on_tap(lv_event_t *ev)
{
    tile_t *t = lv_event_get_user_data(ev);
    char dom[24] = "", svc[40] = "";
    const char *dot = strchr(t->entity, '.');
    if (dot) snprintf(dom, sizeof dom, "%.*s", (int)(dot - t->entity), t->entity);
    if (!strcmp(t->type, "nav")) { for (int i = 0; i < page_n; i++) if (!strcmp(page_id[i], t->page)) go_page(i); return; }
    if (!strcmp(t->type, "action") && sscanf(t->service, "%23[^.].%39s", dom, svc) == 2) { ha_call(dom, svc, t->entity, NULL); return; }
    if (!strcmp(t->type, "media")) return;   /* its three buttons do the work */
    ent_t *e = ent_find(t->entity);
    char name[64];
    strlcpy(name, t->name[0] ? t->name : e && str(e->attrs, "friendly_name")[0] ? str(e->attrs, "friendly_name") : t->entity, sizeof name);
    if (!e || !strcmp(e->state, "unavailable")) return;
    if (!strcmp(dom, "light") && dimmable(e)) { light_pop(t->entity, name, NULL, NULL); return; }
    if (!strcmp(dom, "lock")) { bool locked = !strcmp(e->state, "locked");
        ask(locked ? "Unlock" : "Lock", name, "lock", locked ? "unlock" : "lock", t->entity, str(e->attrs, "code_format")[0] != 0); return; }
    if (!strcmp(dom, "cover")) {
        const char *dc = str(e->attrs, "device_class");
        bool open = !strcmp(e->state, "open") || !strcmp(e->state, "opening");
        if (!strcmp(dc, "garage") || !strcmp(dc, "door") || !strcmp(dc, "gate")) ask(open ? "Close" : "Open", name, "cover", open ? "close_cover" : "open_cover", t->entity, false);
        else ha_call("cover", "toggle", t->entity, NULL);
        return;
    }
    if (!strcmp(dom, "alarm_control_panel")) { alarm_pop(t->entity, name); return; }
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
/* The screen's task says once a second that it still runs; net.c restarts the panel when it stops saying so. */
extern volatile int64_t ui_beat;
static void beat(lv_timer_t *t) { ui_beat = esp_timer_get_time(); }
static void clear(void)
{
    static lv_timer_t *beating;
    if (!beating) beating = lv_timer_create(beat, 1000, NULL);
    pop_close();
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
    guard_on = !cJSON_IsFalse(cJSON_GetObjectItem(d, "guard"));
    float cw = (float)scr_w / num(grid, "cols", 64), ch = (float)scr_h / num(grid, "rows", 48);
    lv_obj_set_style_bg_color(scr, back, 0);
    lv_obj_set_style_bg_opa(scr, 255, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_event_cb(scr, on_swipe);
    lv_obj_add_event_cb(scr, on_swipe, LV_EVENT_GESTURE, NULL);
    const char *start = str(d, "start");
    cJSON_ArrayForEach(page, cJSON_GetObjectItem(d, "pages")) {
        if (page_n >= MAX_PAGES) break;
        lv_obj_t *pg = pages[page_n] = plain(scr);
        lv_obj_set_size(pg, scr_w, scr_h);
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
    if (pop && pop_bri) { bool mine = !strcmp(pop_ent, id); for (int i = 0; i < chip_n && !mine; i++) mine = !strcmp(chip_ent[i], id); if (mine) light_show(); }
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
    lv_obj_set_width(pass_box, scr_w < 680 ? scr_w - 60 : 600);
    lv_obj_align(pass_box, LV_ALIGN_TOP_MID, 0, 72);
    kb = lv_keyboard_create(scr);
    lv_obj_set_size(kb, scr_w, 380);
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
    lv_obj_set_size(list, scr_w < 680 ? scr_w - 40 : 640, scr_h - 100);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 76);
    lv_obj_set_style_text_font(list, &lv_font_montserrat_24, 0);
    for (int i = 0; i < count; i++) lv_obj_add_event_cb(lv_list_add_button(list, NULL, ssids[i]), on_network, LV_EVENT_CLICKED, NULL);
    unlock();
}
