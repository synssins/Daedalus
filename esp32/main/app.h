/* Daedalus Panel for a microcontroller with a screen. The same panel as on a tablet: it finds the Workshop,
 * registers, is approved there, gets its design from it and talks to Home Assistant through it. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"

#define FW_VERSION "0.7.1"
#define PANEL_W 1024   /* the glass as it is built; the picture may be turned on it */
#define PANEL_H 600
extern int scr_w, scr_h;   /* the picture as it is drawn now */
extern int rot_now;        /* 0, 90, 180 or 270: how far the picture is turned */

/* One entity as Home Assistant reports it: its state and its attributes. */
typedef struct { char id[72]; char state[48]; cJSON *attrs; } ent_t;
ent_t *ent_find(const char *id);

/* net.c */
void net_init(void);    /* before the screen */
void net_start(void);   /* once there is a screen */
void net_wifi_chosen(const char *ssid, const char *pass);
void net_ha_send(const char *text);     /* a message to Home Assistant, from the script */
void net_tell_later(const char *text);  /* a line in the Workshop's log, sent by another task */

/* js.c: the engine script */
void js_start(void);
void js_load(const char *source);       /* run this engine; NULL stops the one running */
void js_design(const char *text);       /* the panel's design, for the engine */
void js_ha(const char *text);           /* a message from Home Assistant, for the engine */
bool js_active(void);
void js_picture(int n, uint32_t gen, uint8_t *px, int w, int h);   /* a picture has come; taken over or freed */

void crash_line(char *out, size_t cap);   /* crash.c: the crash before this start, or empty */

/* pic.c: icons and pictures */
uint8_t *pic_icon(const char *path, int size);                       /* an SVG outline filled, size by size, 0 to 255 */
void pic_load(int n, uint32_t gen, const char *src, int w, int h);   /* fetch and decode, then js_picture */
bool net_get(const char *src, uint8_t **out, size_t *len);           /* net.c: the bytes of a picture */
void ha_call(const char *domain, const char *service, const char *entity, cJSON *data);  /* data is taken over */

/* ui.c: every function here takes the screen lock itself */
void ui_status(const char *text);
void ui_wifi_setup(const char **ssids, int count);
void ui_build(cJSON *design);
void ui_entity_changed(const char *id);
void ui_clock(const char *text);
int ui_tile_count(void);
