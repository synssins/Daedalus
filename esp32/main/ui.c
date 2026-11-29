/* What the firmware itself draws: the few screens before there is an engine. One line of words in the middle of
 * the screen (starting, looking for the Workshop, waiting to be approved, updating), and the list of WiFi networks
 * with a keyboard for the password. Everything else on the screen is the engine script's (js.c). */
#include <stdio.h>
#include <string.h>
#include "esp_lv_adapter.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "app.h"

static bool lock(void) { return esp_lv_adapter_lock(-1) == ESP_OK; }
static void unlock(void) { esp_lv_adapter_unlock(); }

/* The screen's task says once a second that it still runs; net.c restarts the panel when it stops saying so. */
extern volatile int64_t ui_beat;
static void beat(lv_timer_t *t) { ui_beat = esp_timer_get_time(); }
static void clear(void)
{
    static lv_timer_t *beating;
    if (!beating) beating = lv_timer_create(beat, 1000, NULL);
    lv_obj_clean(lv_layer_top());
    lv_obj_clean(lv_screen_active());
}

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
