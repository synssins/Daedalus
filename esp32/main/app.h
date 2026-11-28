/* Daedalus Panel for a microcontroller with a screen. The same panel as on a tablet: it finds the Workshop,
 * registers, is approved there, gets its design from it and talks to Home Assistant through it. */
#pragma once
#include <stdbool.h>
#include "cJSON.h"

#define FW_VERSION "0.1.0"
#define SCREEN_W 1024
#define SCREEN_H 600

/* One entity as Home Assistant reports it: its state and its attributes. */
typedef struct { char id[72]; char state[48]; cJSON *attrs; } ent_t;
ent_t *ent_find(const char *id);

/* net.c */
void net_init(void);    /* before the screen */
void net_start(void);   /* once there is a screen */
void net_wifi_chosen(const char *ssid, const char *pass);
void ha_call(const char *domain, const char *service, const char *entity, cJSON *data);  /* data is taken over */

/* ui.c: every function here takes the screen lock itself */
void ui_status(const char *text);
void ui_wifi_setup(const char **ssids, int count);
void ui_build(cJSON *design);
void ui_entity_changed(const char *id);
void ui_clock(const char *text);
int ui_tile_count(void);
