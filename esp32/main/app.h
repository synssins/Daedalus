/* Daedalus Panel for a microcontroller with a screen. The same panel as on a tablet: it finds the Workshop,
 * registers, is approved there, pulls its engine and its design from it and talks to Home Assistant through it.
 * The firmware is the shell; what a tile is and what a popup does is the engine script's. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

#define FW_VERSION "0.9.5"
#define PANEL_W 1024   /* the glass as it is built; the picture may be turned on it */
#define PANEL_H 600
extern int scr_w, scr_h;   /* the picture as it is drawn now */
extern int rot_now;        /* 0, 90, 180 or 270: how far the picture is turned */

/* net.c */
void net_init(void);    /* before the screen */
void net_start(void);   /* once there is a screen */
void net_wifi_chosen(const char *ssid, const char *pass);
void net_ha_send(const char *text);     /* a message to Home Assistant, from the script */
void net_tell_later(const char *text);  /* a line in the Workshop's log, sent by another task */
bool net_get(const char *src, uint8_t **out, size_t *len);   /* the bytes of a picture or a font */

/* js.c: the engine script */
void js_start(void);
void js_load(const char *source);       /* run this engine; NULL stops the one running */
void js_design(const char *text);       /* the panel's design, for the engine */
void js_ha(const char *text);           /* a message from Home Assistant, for the engine */
bool js_active(void);
void js_picture(int n, uint32_t gen, uint8_t *px, int w, int h);   /* a picture has come; taken over or freed */

/* pic.c: icons and pictures */
uint8_t *pic_icon(const char *path, int size);                       /* an SVG outline filled, size by size, 0 to 255 */
void pic_load(int n, uint32_t gen, const char *src, int w, int h);   /* fetch and decode, then js_picture */

/* ui.c: the firmware's own screens; each takes the screen lock itself */
void ui_status(const char *text);
void ui_wifi_setup(const char **ssids, int count);

/* cache.c: what was last pulled, kept in flash */
void cache_start(void);
bool cache_ready(void);
bool cache_get(const char *name, uint8_t **data, size_t *len);   /* a 0 follows the data, so text can be used as it is */
bool cache_put(const char *name, const void *data, size_t len);

/* card.c: the card in the slot, where there is one; what was shown before is kept on it under a name */
void card_start(void);
const char *card_state(void);   /* for the Workshop's log: its size, or why it is not used */
bool card_get(const char *name, uint8_t **data, size_t *len);   /* a 0 follows the data */
bool card_put(const char *name, const void *data, size_t len);

/* screen.c: the screen's light when the panel is left alone */
void screen_start(void *touch);          /* the glass, as LVGL knows it; before the screen's task runs */
void screen_design(const cJSON *design);

void crash_line(char *out, size_t cap);   /* crash.c: the crash before this start, or empty */
