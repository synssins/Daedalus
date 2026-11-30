/* The engine is a script. The Workshop serves it, the panel pulls it and runs it here, so what a tile is and what
 * a popup does can change without a new firmware. The script is JavaScript, as the tablet engine is.
 *
 * This file is the script's whole world, the object P:
 *   P.w, P.h                     the picture's size
 *   P.make(kind, parent)         a thing on the screen: 'box', 'label', 'slider', 'wheel', 'drop', 'icon', 'image', 'input'; parent 0 is the panel, -1 the
 *                                layer over it. Gives a number to name it by.
 *   P.set(n, {...})              how it looks and where it is (see props below)
 *   P.on(n, fn)                  fn(what, x, y, value) on 'tap', 'press', 'drag', 'release', 'value'
 *   P.text(n)                    what was typed into an 'input'
 *   P.del(n)  P.clear()          take one thing away, or everything
 *   P.send(text)                 a message to Home Assistant's websocket, through the Workshop
 *   P.timer(fn, ms, again)       call fn later, or again and again; gives a number for P.cancel(n)
 *   P.font(path)                 the font file to draw type from, from the Workshop; true when in use
 *   P.keep(name, text)           text kept on the panel's card under a name; P.kept(name) reads it back, '' when there
 *                                is none or no card
 *   P.now()  P.log(text)         milliseconds since start; a line in the Workshop's log
 *   P.onha = fn(text)            a message from Home Assistant
 *   P.ondesign = fn(text)        the panel's design, at the start and whenever it changes
 *
 * One task runs the script. A touch, a message and a new design are put in a line for it; nothing else calls
 * into the script, and the screen never waits for it. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/idf_additions.h"
#include "esp_heap_caps.h"
#include "esp_lv_adapter.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "quickjs.h"
#include "app.h"

#define BIG (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define MAX_OBJ 1500
#define MAX_TIMER 48
enum { EV_TOUCH, EV_HA, EV_DESIGN, EV_SCRIPT };
typedef struct { int type, n, x, y, value; const char *what; char *text; } ev_t;
typedef struct { JSValue fn; int64_t due; int period; bool used; } tm_t;

static QueueHandle_t line;
static JSRuntime *rt;
static JSContext *ctx;
static lv_obj_t **objs;
static JSValue *cbs;
static tm_t timers[MAX_TIMER];
static char *last_design;
static volatile bool active;

bool js_active(void) { return active; }

/* everything the script allocates lives in the large external memory */
static void *m_calloc(void *o, size_t n, size_t s) { return heap_caps_calloc(n, s, BIG); }
static void *m_malloc(void *o, size_t s) { return heap_caps_malloc(s, BIG); }
static void m_free(void *o, void *p) { heap_caps_free(p); }
static void *m_realloc(void *o, void *p, size_t s) { return heap_caps_realloc(p, s, BIG); }
static size_t m_size(const void *p) { return p ? heap_caps_get_allocated_size((void *)p) : 0; }

static void post(ev_t e) { if (!line || xQueueSend(line, &e, 0) != pdTRUE) heap_caps_free(e.text); }
static char *copy(const char *s) { size_t n = strlen(s) + 1; char *c = heap_caps_malloc(n, BIG); if (c) memcpy(c, s, n); return c; }
void js_ha(const char *text) { if (active) post((ev_t){.type = EV_HA, .text = copy(text)}); }
void js_design(const char *text) { post((ev_t){.type = EV_DESIGN, .text = copy(text)}); }
void js_load(const char *source) { post((ev_t){.type = EV_SCRIPT, .text = source ? copy(source) : NULL}); }

/* ---------- things on the screen ---------- */
extern const lv_image_dsc_t *wheel_image(void);   /* ui.c: the picture of the colour wheel, 220 across */
#define WHEEL 220
/* What an icon or a picture keeps for as long as it is on the screen. */
typedef struct { lv_image_dsc_t dsc; uint8_t *px; uint32_t gen; } img_t;
static uint32_t pic_gen;
static lv_obj_t *obj_of(int n) { return n == 0 ? lv_screen_active() : n == -1 ? lv_layer_top() : n > 0 && n < MAX_OBJ ? objs[n] : NULL; }
static void on_gone(lv_event_t *ev)
{
    int n = (int)(intptr_t)lv_event_get_user_data(ev);
    if (n <= 0 || n >= MAX_OBJ) return;
    if (objs[n] && lv_obj_check_type(objs[n], &lv_slider_class)) heap_caps_free(lv_obj_get_user_data(objs[n]));   /* a bar keeps its own colours */
    if (objs[n] && lv_obj_check_type(objs[n], &lv_image_class) && lv_obj_get_user_data(objs[n])) { img_t *im = lv_obj_get_user_data(objs[n]); heap_caps_free(im->px); heap_caps_free(im); }
    objs[n] = NULL;
    if (ctx && !JS_IsUndefined(cbs[n])) { JS_FreeValue(ctx, cbs[n]); cbs[n] = JS_UNDEFINED; }
}
/* A line to type in. Touching it brings a keyboard up from the foot of the screen; the tick on the keyboard ends
 * the typing and tells the script ('value'), the cross only puts the keyboard away. */
static lv_obj_t *keys;
static void keys_away(void) { if (keys) { lv_obj_delete_async(keys); keys = NULL; } }
static void on_keys(lv_event_t *ev)
{
    lv_obj_t *ta = lv_keyboard_get_textarea(lv_event_get_target(ev));
    if (lv_event_get_code(ev) == LV_EVENT_READY && ta) lv_obj_send_event(ta, LV_EVENT_VALUE_CHANGED, (void *)1);   /* 1: typing is done */
    keys_away();
}
static void on_input(lv_event_t *ev)
{
    lv_obj_t *ta = lv_event_get_target(ev);
    if (lv_event_get_code(ev) == LV_EVENT_DELETE) { if (keys && lv_keyboard_get_textarea(keys) == ta) keys_away(); return; }
    if (keys) { lv_keyboard_set_textarea(keys, ta); return; }
    keys = lv_keyboard_create(lv_layer_top());
    lv_obj_set_size(keys, scr_w, scr_h * 45 / 100);
    lv_obj_set_style_text_font(keys, &lv_font_montserrat_24, 0);
    lv_keyboard_set_textarea(keys, ta);
    lv_obj_add_event_cb(keys, on_keys, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(keys, on_keys, LV_EVENT_CANCEL, NULL);
}
/* runs in the screen's task: only notes what happened */
static void on_touch(lv_event_t *ev)
{
    int n = (int)(intptr_t)lv_event_get_user_data(ev);
    lv_event_code_t c = lv_event_get_code(ev);
    lv_obj_t *o = lv_event_get_target(ev);
    if (lv_obj_check_type(o, &lv_textarea_class) && (c != LV_EVENT_VALUE_CHANGED || lv_event_get_param(ev) != (void *)1)) return;
    lv_point_t p = {0, 0}; lv_area_t a;
    lv_indev_t *in = lv_indev_active();
    if (in) lv_indev_get_point(in, &p);
    lv_obj_get_coords(o, &a);
    post((ev_t){.type = EV_TOUCH, .n = n, .x = p.x - a.x1, .y = p.y - a.y1,
        .value = lv_obj_check_type(o, &lv_slider_class) ? lv_slider_get_value(o) : lv_obj_check_type(o, &lv_dropdown_class) ? (int)lv_dropdown_get_selected(o) : 0,
        .what = c == LV_EVENT_SHORT_CLICKED ? "tap" : c == LV_EVENT_PRESSED ? "press" : c == LV_EVENT_PRESSING ? "drag" : c == LV_EVENT_RELEASED ? "release" : "value"});
}
/* The panel's font, as the Workshop serves it: one file, drawn at whatever size is asked for. Each size asked for
 * is made once and kept. The built-in font stands behind it for the signs a text font does not have (play, power,
 * the cross). Without a file, the built-in font is all there is, in its seven sizes. */
static uint8_t *ttf;
static size_t ttf_len;
static struct { int px; lv_font_t *f; } sized[40];
static const lv_font_t *built_in(int px);
static const lv_font_t *font_px(int px)
{
    if (!ttf) return built_in(px);
    if (px < 8) px = 8;
    if (px > 400) px = 400;
    int k = 0;
    for (; k < 40 && sized[k].f; k++) if (sized[k].px == px) return sized[k].f;
    if (k == 40) return built_in(px);
    lv_font_t *f = lv_tiny_ttf_create_data(ttf, ttf_len, px);
    if (!f) return built_in(px);
    f->fallback = built_in(px);
    sized[k].px = px; sized[k].f = f;
    return f;
}
static void fonts_free(void)
{
    for (int k = 0; k < 40; k++) if (sized[k].f) { lv_tiny_ttf_destroy(sized[k].f); sized[k].f = NULL; }
    heap_caps_free(ttf); ttf = NULL; ttf_len = 0;
}
static const lv_font_t *built_in(int px)
{
    static const struct { int px; const lv_font_t *f; } fonts[] = {{48, &lv_font_montserrat_48}, {40, &lv_font_montserrat_40}, {32, &lv_font_montserrat_32},
        {28, &lv_font_montserrat_28}, {24, &lv_font_montserrat_24}, {20, &lv_font_montserrat_20}, {16, &lv_font_montserrat_16}};
    for (size_t i = 0; i < sizeof fonts / sizeof fonts[0]; i++) if (px >= fonts[i].px) return fonts[i].f;
    return &lv_font_montserrat_14;
}
static JSValue f_make(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    int32_t parent = 0; int n = 1;
    const char *kind = JS_ToCString(c, argv[0]);
    if (argc > 1) JS_ToInt32(c, &parent, argv[1]);
    lv_obj_t *p = obj_of(parent), *o = NULL;
    while (n < MAX_OBJ && objs[n]) n++;
    if (p && kind && n < MAX_OBJ) {
        if (!strcmp(kind, "label")) o = lv_label_create(p);
        else if (!strcmp(kind, "slider")) o = lv_slider_create(p);
        else if (!strcmp(kind, "wheel") && wheel_image()) {
            /* the colour wheel: its picture, and a round mark that P.set places by hue and sat */
            o = lv_image_create(p);
            lv_image_set_src(o, wheel_image());
            lv_obj_set_size(o, WHEEL, WHEEL);
            lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_t *m = lv_obj_create(o);
            lv_obj_remove_style_all(m);
            lv_obj_set_size(m, 26, 26);
            lv_obj_set_style_radius(m, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_color(m, lv_color_white(), 0);
            lv_obj_set_style_bg_opa(m, 255, 0);
            lv_obj_set_style_border_width(m, 2, 0);
            lv_obj_set_style_border_color(m, lv_color_make(28, 30, 44), 0);
            lv_obj_remove_flag(m, LV_OBJ_FLAG_CLICKABLE);
        }
        else if (!strcmp(kind, "icon") || !strcmp(kind, "image")) {
            /* an icon (P.set icon and size) or a picture (P.set src): empty until it is given one */
            o = lv_image_create(p);
            lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_user_data(o, heap_caps_calloc(1, sizeof(img_t), BIG));
        }
        else if (!strcmp(kind, "input")) {
            o = lv_textarea_create(p);
            lv_textarea_set_one_line(o, true);
            lv_obj_set_style_radius(o, 14, 0);
            lv_obj_set_style_bg_color(o, lv_color_white(), 0);
            lv_obj_set_style_bg_opa(o, 30, 0);
            lv_obj_set_style_border_width(o, 0, 0);
            lv_obj_set_style_text_color(o, lv_color_white(), 0);
            lv_obj_set_style_text_font(o, font_px(20), 0);
            lv_obj_set_style_pad_all(o, 14, 0);
            lv_obj_add_event_cb(o, on_input, LV_EVENT_CLICKED, NULL);
            lv_obj_add_event_cb(o, on_input, LV_EVENT_DELETE, NULL);
        }
        else if (!strcmp(kind, "drop")) {
            /* a list that opens upward from its well */
            o = lv_dropdown_create(p);
            lv_dropdown_set_dir(o, LV_DIR_TOP);
            lv_obj_set_size(o, WHEEL, 48);
            lv_obj_set_style_radius(o, 24, 0);
            lv_obj_set_style_bg_color(o, lv_color_white(), 0);
            lv_obj_set_style_bg_opa(o, 30, 0);
            lv_obj_set_style_border_width(o, 1, 0);
            lv_obj_set_style_border_color(o, lv_color_white(), 0);
            lv_obj_set_style_border_opa(o, 70, 0);
            lv_obj_set_style_text_color(o, lv_color_white(), 0);
            lv_obj_set_style_text_font(o, &lv_font_montserrat_20, 0);
            lv_obj_set_style_pad_hor(o, 18, 0);
            lv_obj_t *l = lv_dropdown_get_list(o);
            lv_obj_set_style_bg_color(l, lv_color_make(40, 42, 58), 0);
            lv_obj_set_style_text_color(l, lv_color_white(), 0);
            lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
            lv_obj_set_style_radius(l, 24, 0);
            lv_obj_set_style_border_color(l, lv_color_white(), 0);
            lv_obj_set_style_border_opa(l, 70, 0);
            lv_obj_set_style_max_height(l, 240, 0);
            lv_obj_set_style_bg_color(l, lv_color_white(), LV_PART_SELECTED | LV_STATE_CHECKED);
            lv_obj_set_style_bg_opa(l, 56, LV_PART_SELECTED | LV_STATE_CHECKED);
        }
        else { o = lv_obj_create(p); lv_obj_remove_style_all(o); lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE); }
    }
    if (kind) JS_FreeCString(c, kind);
    if (!o) return JS_NewInt32(c, 0);
    objs[n] = o;
    lv_obj_add_event_cb(o, on_gone, LV_EVENT_DELETE, (void *)(intptr_t)n);
    return JS_NewInt32(c, n);
}
/* The looks of a thing, by name. Colours are 0xRRGGBB numbers; a size of -1 means "as large as what is in it". */
static JSValue f_set(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    int32_t n = 0;
    JS_ToInt32(c, &n, argv[0]);
    lv_obj_t *o = n > 0 ? obj_of(n) : NULL;
    JSPropertyEnum *keys; uint32_t count;
    if (!o || argc < 2 || JS_GetOwnPropertyNames(c, &keys, &count, argv[1], JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0) return JS_UNDEFINED;
    int hue = 0, sat = 0, isize = 0; bool placed = false, is_src = false;
    static char what[1200];   /* an icon's outline, or where a picture is */
    what[0] = 0;
    for (uint32_t i = 0; i < count; i++) {
        const char *k = JS_AtomToCString(c, keys[i].atom);
        JSValue v = JS_GetProperty(c, argv[1], keys[i].atom);
        int32_t iv = 0; JS_ToInt32(c, &iv, v);
        bool bv = JS_ToBool(c, v) > 0;
        lv_color_t col = lv_color_hex((uint32_t)iv);
        if (!k) { JS_FreeValue(c, v); continue; }
        if (!strcmp(k, "x")) lv_obj_set_x(o, iv);
        else if (!strcmp(k, "y")) lv_obj_set_y(o, iv);
        else if (!strcmp(k, "w")) lv_obj_set_width(o, iv == -100 ? LV_PCT(100) : iv < 0 ? LV_SIZE_CONTENT : iv);
        else if (!strcmp(k, "minW")) lv_obj_set_style_min_width(o, iv, 0);
        else if (!strcmp(k, "maxW")) lv_obj_set_style_max_width(o, iv, 0);
        else if (!strcmp(k, "h")) lv_obj_set_height(o, iv < 0 ? LV_SIZE_CONTENT : iv);
        else if (!strcmp(k, "text")) { const char *s = JS_ToCString(c, v); if (s && lv_obj_check_type(o, &lv_label_class)) lv_label_set_text(o, s); else if (s && lv_obj_check_type(o, &lv_textarea_class)) lv_textarea_set_text(o, s); if (s) JS_FreeCString(c, s); }
        else if (!strcmp(k, "font")) lv_obj_set_style_text_font(o, font_px(iv), 0);
        else if (!strcmp(k, "color")) lv_obj_set_style_text_color(o, col, 0);
        else if (!strcmp(k, "textOpa")) lv_obj_set_style_text_opa(o, iv, 0);
        else if (!strcmp(k, "bg")) { lv_obj_set_style_bg_color(o, col, 0); lv_obj_set_style_bg_grad_color(o, col, 0); lv_obj_set_style_bg_grad_stop(o, 255, 0); }
        else if (!strcmp(k, "gradH")) lv_obj_set_style_bg_grad_dir(o, bv ? LV_GRAD_DIR_HOR : LV_GRAD_DIR_VER, 0);   /* a fade from left to right; give it after grad */
        else if (!strcmp(k, "gradStop")) lv_obj_set_style_bg_grad_stop(o, iv < 1 ? 1 : iv > 255 ? 255 : iv, 0);   /* where the fade has reached its end colour, 1 to 255 of the length */
        else if (!strcmp(k, "grad")) { lv_obj_set_style_bg_grad_color(o, col, 0); lv_obj_set_style_bg_grad_dir(o, LV_GRAD_DIR_VER, 0); }
        else if (!strcmp(k, "bgOpa")) lv_obj_set_style_bg_opa(o, iv, 0);
        else if (!strcmp(k, "pressOpa")) lv_obj_set_style_bg_opa(o, iv, LV_STATE_PRESSED);
        else if (!strcmp(k, "radius")) lv_obj_set_style_radius(o, iv < 0 ? LV_RADIUS_CIRCLE : iv, 0);
        else if (!strcmp(k, "clip")) lv_obj_set_style_clip_corner(o, bv, 0);
        else if (!strcmp(k, "border")) lv_obj_set_style_border_color(o, col, 0);
        else if (!strcmp(k, "borderW")) lv_obj_set_style_border_width(o, iv, 0);
        else if (!strcmp(k, "borderOpa")) lv_obj_set_style_border_opa(o, iv, 0);
        else if (!strcmp(k, "opa")) lv_obj_set_style_opa(o, iv, 0);
        else if (!strcmp(k, "pad")) lv_obj_set_style_pad_all(o, iv, 0);
        else if (!strcmp(k, "gap")) { lv_obj_set_style_pad_row(o, iv, 0); lv_obj_set_style_pad_column(o, iv, 0); }
        else if (!strcmp(k, "sink")) lv_obj_set_style_translate_y(o, iv, LV_STATE_PRESSED);
        else if (!strcmp(k, "hidden")) { if (bv) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN); }
        else if (!strcmp(k, "touch")) { if (bv) lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE); else lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE); }
        else if (!strcmp(k, "center")) { if (bv) lv_obj_center(o); }
        else if (!strcmp(k, "scroll")) { if (bv && lv_obj_check_type(o, &lv_label_class)) { lv_label_set_long_mode(o, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR); lv_obj_set_style_anim_duration(o, 12000, 0); } }
        else if (!strcmp(k, "scrollY")) { if (bv) { lv_obj_add_flag(o, LV_OBJ_FLAG_SCROLLABLE); lv_obj_set_scroll_dir(o, LV_DIR_VER); lv_obj_set_scrollbar_mode(o, LV_SCROLLBAR_MODE_AUTO); } else lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE); }
        else if (!strcmp(k, "hint")) { const char *t = JS_ToCString(c, v); if (t && lv_obj_check_type(o, &lv_textarea_class)) lv_textarea_set_placeholder_text(o, t); if (t) JS_FreeCString(c, t); }
        else if (!strcmp(k, "dots")) { if (lv_obj_check_type(o, &lv_label_class)) lv_label_set_long_mode(o, bv ? LV_LABEL_LONG_MODE_DOTS : LV_LABEL_LONG_MODE_WRAP); }
        else if (!strcmp(k, "flow")) { const char *s = JS_ToCString(c, v);
            if (s) { lv_obj_set_flex_flow(o, !strcmp(s, "row") ? LV_FLEX_FLOW_ROW : !strcmp(s, "wrap") ? LV_FLEX_FLOW_ROW_WRAP : LV_FLEX_FLOW_COLUMN);
                bool col = strcmp(s, "row") && strcmp(s, "wrap");
                lv_obj_set_flex_align(o, LV_FLEX_ALIGN_START, col ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER, col ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_CENTER); JS_FreeCString(c, s); } }
        else if (!strcmp(k, "grow")) lv_obj_set_flex_grow(o, iv);
        else if (!strcmp(k, "middle")) { if (bv) lv_obj_set_flex_align(o, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER); }
        else if (!strcmp(k, "bar") && lv_obj_check_type(o, &lv_slider_class)) {
            /* a tall bar as in a tablet's popup: a white line marks the value and stops short of both ends */
            lv_obj_set_style_radius(o, 24, LV_PART_MAIN);
            lv_obj_set_style_bg_opa(o, 255, LV_PART_MAIN);
            lv_obj_set_style_border_width(o, 1, LV_PART_MAIN);
            lv_obj_set_style_border_color(o, lv_color_white(), LV_PART_MAIN);
            lv_obj_set_style_border_opa(o, 70, LV_PART_MAIN);
            lv_obj_set_style_pad_ver(o, 14, LV_PART_MAIN);
            lv_obj_set_style_bg_opa(o, 0, LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(o, lv_color_white(), LV_PART_KNOB);
            lv_obj_set_style_bg_opa(o, 255, LV_PART_KNOB);
            lv_obj_set_style_radius(o, 5, LV_PART_KNOB);
            lv_obj_set_style_pad_ver(o, -41, LV_PART_KNOB);
            lv_obj_set_style_pad_hor(o, -7, LV_PART_KNOB);
            lv_obj_set_style_shadow_width(o, 0, LV_PART_KNOB);
            lv_obj_set_style_outline_width(o, 2, LV_PART_KNOB);
            lv_obj_set_style_outline_color(o, lv_color_make(28, 30, 44), LV_PART_KNOB);
            lv_obj_set_style_outline_opa(o, 230, LV_PART_KNOB);
        }
        else if (!strcmp(k, "stops") && lv_obj_check_type(o, &lv_slider_class)) {
            /* the colours of a bar from its head to its foot */
            lv_grad_dsc_t *g = lv_obj_get_user_data(o);
            if (!g) { g = heap_caps_calloc(1, sizeof *g, BIG); lv_obj_set_user_data(o, g); }
            int64_t len = 0; JSValue lv = JS_GetPropertyStr(c, v, "length"); JS_ToInt64(c, &len, lv); JS_FreeValue(c, lv);
            if (g && len >= 2 && len <= LV_GRADIENT_MAX_STOPS) {
                g->dir = LV_GRAD_DIR_VER; g->stops_count = (uint8_t)len;
                for (int j = 0; j < len; j++) { JSValue e = JS_GetPropertyUint32(c, v, j); int32_t cv = 0; JS_ToInt32(c, &cv, e); JS_FreeValue(c, e);
                    g->stops[j] = (lv_grad_stop_t){.color = lv_color_hex((uint32_t)cv), .opa = 255, .frac = (uint8_t)(j * 255 / (len - 1))}; }
                lv_obj_set_style_bg_grad(o, g, LV_PART_MAIN);
            }
        }
        else if (!strcmp(k, "mark")) {
            if (lv_obj_check_type(o, &lv_slider_class)) lv_obj_set_style_opa(o, bv ? 255 : 0, LV_PART_KNOB);
            else if (lv_obj_check_type(o, &lv_image_class) && lv_obj_get_child(o, 0)) { if (bv) lv_obj_remove_flag(lv_obj_get_child(o, 0), LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(lv_obj_get_child(o, 0), LV_OBJ_FLAG_HIDDEN); }
        }
        else if (!strcmp(k, "size")) isize = iv;
        else if (!strcmp(k, "tint")) { lv_obj_set_style_image_recolor(o, col, 0); lv_obj_set_style_image_recolor_opa(o, 255, 0); }
        else if ((!strcmp(k, "icon") || !strcmp(k, "src")) && lv_obj_check_type(o, &lv_image_class) && lv_obj_get_user_data(o)) {
            const char *t = JS_ToCString(c, v);
            if (t) { strlcpy(what, t, sizeof what); is_src = k[0] == 's'; JS_FreeCString(c, t); }
        }
        else if (!strcmp(k, "hue")) { hue = iv; placed = true; }
        else if (!strcmp(k, "sat")) { sat = iv; placed = true; }
        else if (!strcmp(k, "options") && lv_obj_check_type(o, &lv_dropdown_class)) { const char *s = JS_ToCString(c, v); if (s) { lv_dropdown_set_options(o, s); JS_FreeCString(c, s); } }
        else if (!strcmp(k, "selected") && lv_obj_check_type(o, &lv_dropdown_class)) lv_dropdown_set_selected(o, iv);
        else if (!strcmp(k, "title") && lv_obj_check_type(o, &lv_dropdown_class)) {
            /* the well of a list shows the chosen line, or a fixed word when nothing is chosen */
            const char *s = JS_IsNull(v) ? NULL : JS_ToCString(c, v);
            static char words[8][24]; static int at;
            if (s) { strlcpy(words[at], s, sizeof words[0]); lv_dropdown_set_text(o, words[at]); at = (at + 1) % 8; JS_FreeCString(c, s); } else lv_dropdown_set_text(o, NULL);
        }
        else if (!strcmp(k, "min")) { if (lv_obj_check_type(o, &lv_slider_class)) lv_slider_set_range(o, iv, lv_slider_get_max_value(o)); }
        else if (!strcmp(k, "max")) { if (lv_obj_check_type(o, &lv_slider_class)) lv_slider_set_range(o, lv_slider_get_min_value(o), iv); }
        else if (!strcmp(k, "value")) { if (lv_obj_check_type(o, &lv_slider_class) && !lv_slider_is_dragged(o)) lv_slider_set_value(o, iv, LV_ANIM_OFF); }
        JS_FreeCString(c, k);
        JS_FreeValue(c, v);
    }
    if (what[0] && !is_src) {
        /* an icon: its outline filled at this size; it takes the colour given as tint */
        img_t *im = lv_obj_get_user_data(o);
        int sz = isize > 0 ? isize : 24;
        uint8_t *px = pic_icon(what, sz);
        if (px) {
            lv_image_set_src(o, NULL);
            heap_caps_free(im->px);
            im->px = px;
            im->dsc = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_A8, .w = sz, .h = sz, .stride = sz}, .data_size = sz * sz, .data = px};
            lv_obj_set_size(o, sz, sz);
            lv_image_set_src(o, &im->dsc);
        }
    } else if (is_src) {
        /* a picture: asked for now, shown when it has come; an empty src takes it away */
        img_t *im = lv_obj_get_user_data(o);
        im->gen = ++pic_gen;
        if (what[0]) pic_load(n, im->gen, what, lv_obj_get_style_width(o, 0), lv_obj_get_style_height(o, 0));
        else { lv_image_set_src(o, NULL); heap_caps_free(im->px); im->px = NULL; }
    }
    if (placed && lv_obj_check_type(o, &lv_image_class) && lv_obj_get_child(o, 0)) {
        float g = hue * 3.14159265f / 180, r = sat / 100.0f * (WHEEL / 2);
        lv_obj_set_pos(lv_obj_get_child(o, 0), (int)(WHEEL / 2 + sinf(g) * r) - 13, (int)(WHEEL / 2 - cosf(g) * r) - 13);
    }
    JS_FreePropertyEnum(c, keys, count);
    return JS_UNDEFINED;
}
static JSValue f_on(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    int32_t n = 0;
    JS_ToInt32(c, &n, argv[0]);
    lv_obj_t *o = n > 0 ? obj_of(n) : NULL;
    if (!o || argc < 2 || !JS_IsFunction(c, argv[1])) return JS_UNDEFINED;
    bool first = JS_IsUndefined(cbs[n]);
    if (!first) JS_FreeValue(c, cbs[n]);
    cbs[n] = JS_DupValue(c, argv[1]);
    if (first) {
        lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
        static const lv_event_code_t codes[] = {LV_EVENT_SHORT_CLICKED, LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_VALUE_CHANGED};
        for (size_t i = 0; i < sizeof codes / sizeof codes[0]; i++) lv_obj_add_event_cb(o, on_touch, codes[i], (void *)(intptr_t)n);
    }
    return JS_UNDEFINED;
}
/* P.text(n): what has been typed into a line */
static JSValue f_text(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    int32_t n = 0;
    JS_ToInt32(c, &n, argv[0]);
    lv_obj_t *o = n > 0 ? obj_of(n) : NULL;
    return JS_NewString(c, o && lv_obj_check_type(o, &lv_textarea_class) ? lv_textarea_get_text(o) : "");
}
static JSValue f_del(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    int32_t n = 0;
    JS_ToInt32(c, &n, argv[0]);
    if (n > 0 && n < MAX_OBJ && objs[n]) lv_obj_delete(objs[n]);
    return JS_UNDEFINED;
}
static JSValue f_clear(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    keys = NULL;   /* the keyboard goes with everything else */
    lv_obj_clean(lv_layer_top());
    lv_obj_clean(lv_screen_active());
    return JS_UNDEFINED;
}
/* P.font(path): the font file to draw type from, fetched now; true when it is in use. Call it after P.clear(),
 * before anything is drawn: what is on the screen uses the font it was made with. */
static JSValue f_font(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    const char *path = argc ? JS_ToCString(c, argv[0]) : NULL;
    uint8_t *data = NULL; size_t len = 0;
    lv_obj_clean(lv_layer_top());
    lv_obj_clean(lv_screen_active());
    fonts_free();
    bool good = path && path[0] && net_get(path, &data, &len) && len > 1000 && (!memcmp(data, "\0\1\0\0", 4) || !memcmp(data, "OTTO", 4) || !memcmp(data, "true", 4));
    if (good) { cache_put("font.ttf", data, len); cache_put("font.path", path, strlen(path)); }
    else {
        /* not to be had now: the same font as last time is in flash */
        uint8_t *kept = NULL; size_t n = 0;
        heap_caps_free(data); data = NULL;
        if (path && cache_get("font.path", &kept, &n) && !strcmp((char *)kept, path)) good = cache_get("font.ttf", &data, &len);
        heap_caps_free(kept);
    }
    if (good) { ttf = data; ttf_len = len; } else heap_caps_free(data);
    if (path) JS_FreeCString(c, path);
    return JS_NewBool(c, ttf != NULL);
}
static JSValue f_send(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    const char *s = JS_ToCString(c, argv[0]);
    if (s) { net_ha_send(s); JS_FreeCString(c, s); }
    return JS_UNDEFINED;
}
static JSValue f_log(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    const char *s = JS_ToCString(c, argv[0]);
    if (s) { net_tell_later(s); JS_FreeCString(c, s); }
    return JS_UNDEFINED;
}
static JSValue f_keep(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    const char *n = argc > 1 ? JS_ToCString(c, argv[0]) : NULL, *t = n ? JS_ToCString(c, argv[1]) : NULL;
    bool ok = t && card_put(n, t, strlen(t));
    if (t) JS_FreeCString(c, t);
    if (n) JS_FreeCString(c, n);
    return JS_NewBool(c, ok);
}
static JSValue f_kept(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    const char *n = argc ? JS_ToCString(c, argv[0]) : NULL;
    uint8_t *d = NULL; size_t len = 0;
    JSValue v = n && card_get(n, &d, &len) ? JS_NewStringLen(c, (const char *)d, len) : JS_NewString(c, "");
    heap_caps_free(d);
    if (n) JS_FreeCString(c, n);
    return v;
}
static JSValue f_now(JSContext *c, JSValueConst self, int argc, JSValueConst *argv) { return JS_NewFloat64(c, (double)(esp_timer_get_time() / 1000)); }
static JSValue f_timer(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    int32_t ms = 0; int k = 0;
    if (argc < 2 || !JS_IsFunction(c, argv[0])) return JS_NewInt32(c, -1);
    JS_ToInt32(c, &ms, argv[1]);
    while (k < MAX_TIMER && timers[k].used) k++;
    if (k == MAX_TIMER) return JS_NewInt32(c, -1);
    timers[k] = (tm_t){.fn = JS_DupValue(c, argv[0]), .due = esp_timer_get_time() + (int64_t)ms * 1000, .period = argc > 2 && JS_ToBool(c, argv[2]) > 0 ? (ms < 10 ? 10 : ms) : 0, .used = true};
    return JS_NewInt32(c, k);
}
static JSValue f_cancel(JSContext *c, JSValueConst self, int argc, JSValueConst *argv)
{
    int32_t k = -1;
    JS_ToInt32(c, &k, argv[0]);
    if (k >= 0 && k < MAX_TIMER && timers[k].used) { JS_FreeValue(c, timers[k].fn); timers[k].used = false; }
    return JS_UNDEFINED;
}

/* A picture has come: shown, if its place still waits for this one. From the pictures' task. */
void js_picture(int n, uint32_t gen, uint8_t *px, int w, int h)
{
    if (esp_lv_adapter_lock(-1) != ESP_OK) { heap_caps_free(px); return; }
    lv_obj_t *o = n > 0 && n < MAX_OBJ ? objs[n] : NULL;
    img_t *im = o && lv_obj_check_type(o, &lv_image_class) ? lv_obj_get_user_data(o) : NULL;
    if (!im || im->gen != gen) heap_caps_free(px);
    else {
        lv_image_set_src(o, NULL);
        heap_caps_free(im->px);
        im->px = px;
        im->dsc = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = w, .h = h, .stride = w * 2}, .data_size = w * h * 2, .data = px};
        lv_image_set_src(o, &im->dsc);
    }
    esp_lv_adapter_unlock();
}

/* ---------- running it ---------- */
static void complain(const char *where)
{
    JSValue ex = JS_GetException(ctx);
    const char *s = JS_ToCString(ctx, ex);
    char msg[300];
    snprintf(msg, sizeof msg, "script error in %s: %s", where, s ? s : "?");
    net_tell_later(msg);
    if (s) JS_FreeCString(ctx, s);
    JS_FreeValue(ctx, ex);
}
static void settle(void) { JSContext *c2; while (JS_ExecutePendingJob(rt, &c2) > 0) {} }
static void call_p(const char *name, const char *text)
{
    JSValue g = JS_GetGlobalObject(ctx), p = JS_GetPropertyStr(ctx, g, "P"), fn = JS_GetPropertyStr(ctx, p, name);
    if (JS_IsFunction(ctx, fn)) {
        JSValue arg = JS_NewString(ctx, text), r = JS_Call(ctx, fn, p, 1, &arg);
        if (JS_IsException(r)) complain(name);
        JS_FreeValue(ctx, r); JS_FreeValue(ctx, arg);
    }
    JS_FreeValue(ctx, fn); JS_FreeValue(ctx, p); JS_FreeValue(ctx, g);
    settle();
}
static void stop_script(void)
{
    if (!ctx) return;
    active = false;
    lv_obj_clean(lv_layer_top());
    lv_obj_clean(lv_screen_active());
    for (int k = 0; k < MAX_TIMER; k++) if (timers[k].used) { JS_FreeValue(ctx, timers[k].fn); timers[k].used = false; }
    for (int n = 0; n < MAX_OBJ; n++) if (!JS_IsUndefined(cbs[n])) { JS_FreeValue(ctx, cbs[n]); cbs[n] = JS_UNDEFINED; }
    JS_FreeContext(ctx); JS_FreeRuntime(rt);
    ctx = NULL; rt = NULL;
    fonts_free();
}
static void start_script(const char *src)
{
    static const JSMallocFunctions mf = {m_calloc, m_malloc, m_free, m_realloc, m_size};
    static const JSCFunctionListEntry fns[] = {
        JS_CFUNC_DEF("make", 2, f_make), JS_CFUNC_DEF("set", 2, f_set), JS_CFUNC_DEF("on", 2, f_on), JS_CFUNC_DEF("del", 1, f_del), JS_CFUNC_DEF("text", 1, f_text), JS_CFUNC_DEF("clear", 0, f_clear),
        JS_CFUNC_DEF("send", 1, f_send), JS_CFUNC_DEF("font", 1, f_font), JS_CFUNC_DEF("log", 1, f_log), JS_CFUNC_DEF("keep", 2, f_keep), JS_CFUNC_DEF("kept", 1, f_kept), JS_CFUNC_DEF("now", 0, f_now), JS_CFUNC_DEF("timer", 3, f_timer), JS_CFUNC_DEF("cancel", 1, f_cancel)};
    rt = JS_NewRuntime2(&mf, NULL);
    JS_SetMaxStackSize(rt, 40 * 1024);
    ctx = JS_NewContext(rt);
    JSValue g = JS_GetGlobalObject(ctx), p = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, p, fns, sizeof fns / sizeof fns[0]);
    JS_SetPropertyStr(ctx, p, "w", JS_NewInt32(ctx, scr_w));
    JS_SetPropertyStr(ctx, p, "h", JS_NewInt32(ctx, scr_h));
    JS_SetPropertyStr(ctx, p, "firmware", JS_NewString(ctx, FW_VERSION));
    JS_SetPropertyStr(ctx, g, "P", p);
    JS_FreeValue(ctx, g);
    JSValue r = JS_Eval(ctx, src, strlen(src), "engine.js", JS_EVAL_TYPE_GLOBAL);
    bool ok = !JS_IsException(r);
    if (!ok) complain("engine.js");
    JS_FreeValue(ctx, r);
    settle();
    if (!ok) { stop_script(); return; }
    active = true;
    if (last_design) call_p("ondesign", last_design);
}
static void run(void *arg)
{
    ev_t e;
    for (;;) {
        int64_t now = esp_timer_get_time(), next = now + 1000000;
        for (int k = 0; k < MAX_TIMER; k++) if (timers[k].used && timers[k].due < next) next = timers[k].due;
        bool got = xQueueReceive(line, &e, pdMS_TO_TICKS(next > now ? (next - now) / 1000 + 1 : 0)) == pdTRUE;
        if (esp_lv_adapter_lock(-1) != ESP_OK) { if (got) heap_caps_free(e.text); continue; }
        if (got && e.type == EV_SCRIPT) { stop_script(); if (e.text) start_script(e.text); }
        else if (got && e.type == EV_DESIGN) { heap_caps_free(last_design); last_design = e.text; e.text = NULL; if (ctx) call_p("ondesign", last_design); }
        else if (got && e.type == EV_HA && ctx) call_p("onha", e.text);
        else if (got && e.type == EV_TOUCH && ctx && e.n > 0 && e.n < MAX_OBJ && !JS_IsUndefined(cbs[e.n])) {
            JSValue args[4] = {JS_NewString(ctx, e.what), JS_NewInt32(ctx, e.x), JS_NewInt32(ctx, e.y), JS_NewInt32(ctx, e.value)};
            JSValue fn = JS_DupValue(ctx, cbs[e.n]), r = JS_Call(ctx, fn, JS_UNDEFINED, 4, args);
            if (JS_IsException(r)) complain("touch");
            JS_FreeValue(ctx, r); JS_FreeValue(ctx, fn);
            for (int i = 0; i < 4; i++) JS_FreeValue(ctx, args[i]);
            settle();
        }
        if (got) heap_caps_free(e.text);
        now = esp_timer_get_time();
        for (int k = 0; ctx && k < MAX_TIMER; k++) if (timers[k].used && timers[k].due <= now) {
            JSValue fn = JS_DupValue(ctx, timers[k].fn);
            if (timers[k].period) timers[k].due = now + (int64_t)timers[k].period * 1000; else { JS_FreeValue(ctx, timers[k].fn); timers[k].used = false; }
            JSValue r = JS_Call(ctx, fn, JS_UNDEFINED, 0, NULL);
            if (JS_IsException(r)) complain("timer");
            JS_FreeValue(ctx, r); JS_FreeValue(ctx, fn);
            settle();
        }
        esp_lv_adapter_unlock();
    }
}
void js_start(void)
{
    objs = heap_caps_calloc(MAX_OBJ, sizeof *objs, BIG);
    cbs = heap_caps_malloc(MAX_OBJ * sizeof *cbs, BIG);
    for (int n = 0; n < MAX_OBJ; n++) cbs[n] = JS_UNDEFINED;
    line = xQueueCreate(64, sizeof(ev_t));
    /* the script's own stack is deep; it goes in the large memory too */
    xTaskCreatePinnedToCoreWithCaps(run, "js", 64 * 1024, NULL, 3, NULL, tskNO_AFFINITY, BIG);
}
