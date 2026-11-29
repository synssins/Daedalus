/* The road to the house: WiFi, finding the Workshop, registering with it, its design, and Home Assistant's
 * websocket through the Workshop's relay. The panel holds its own key only, never a Home Assistant token. */
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_https_ota.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_websocket_client.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "nvs.h"
#include "app.h"

static const char *TAG = "net";
#define BIG (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define GOT_IP BIT0
#define LOST BIT1
#define CHOSEN BIT2
#define NEW_DESIGN BIT3
#define REFUSED BIT4
#define NEW_FIRMWARE BIT5
#define NEW_SCRIPT BIT6
#define BOARD "waveshare-s3-7b"   /* the name the Workshop keeps this board's firmware under */

static EventGroupHandle_t flags;
static char host[40], key[80], dev_id[24], ssid[33], pass[65];
static int port;
static esp_websocket_client_handle_t ha_ws, ev_ws;
static cJSON *design_doc;   /* the whole answer of /api/design; the drawn design points into it */
static int next_id = 10;
volatile int64_t ui_beat;
static volatile int64_t net_beat;
#define ALIVE() (net_beat = esp_timer_get_time())   /* this task still runs; see watch() */
static volatile bool joining;   /* a lost connection is taken up again, except while the networks are being listed */

/* ---------- entities ---------- */
#define MAX_ENTS 400
static ent_t *ents;
static int ent_n;
ent_t *ent_find(const char *id)
{
    for (int i = 0; i < ent_n; i++) if (!strcmp(ents[i].id, id)) return &ents[i];
    return NULL;
}
static ent_t *ent_get(const char *id)
{
    ent_t *e = ent_find(id);
    if (e || ent_n >= MAX_ENTS) return e;
    e = &ents[ent_n++];
    memset(e, 0, sizeof *e);
    strlcpy(e->id, id, sizeof e->id);
    strcpy(e->state, "unavailable");
    return e;
}

/* ---------- WiFi ---------- */
static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) { xEventGroupClearBits(flags, GOT_IP); xEventGroupSetBits(flags, LOST); if (joining) esp_wifi_connect(); }
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) { xEventGroupClearBits(flags, LOST); xEventGroupSetBits(flags, GOT_IP); }
}
void net_wifi_chosen(const char *s, const char *p)
{
    strlcpy(ssid, s, sizeof ssid); strlcpy(pass, p, sizeof pass);
    xEventGroupSetBits(flags, CHOSEN);
}
static void creds(bool save)
{
    nvs_handle_t h;
    if (nvs_open("daedalus", NVS_READWRITE, &h) != ESP_OK) return;
    if (save) { nvs_set_str(h, "ssid", ssid); nvs_set_str(h, "pass", pass); nvs_commit(h); }
    else { size_t n = sizeof ssid; if (nvs_get_str(h, "ssid", ssid, &n) != ESP_OK) ssid[0] = 0; n = sizeof pass; if (nvs_get_str(h, "pass", pass, &n) != ESP_OK) pass[0] = 0; }
    nvs_close(h);
}
/* The networks in reach are listed on the screen; the one touched and its password come back through net_wifi_chosen. */
static void ask_wifi(void)
{
    static char names[20][33];
    const char *list[20];
    wifi_ap_record_t found[20];
    uint16_t n = 20;
    int count = 0;
    ui_status("Looking for WiFi networks");
    joining = false;
    esp_wifi_disconnect();
    /* looked for until at least one is found: the radio may not be ready on the first try */
    for (int tries = 0; !count; tries++) {
        esp_err_t e = esp_wifi_scan_start(NULL, true);
        n = 20;
        if (e == ESP_OK) e = esp_wifi_scan_get_ap_records(&n, found);
        for (int i = 0; e == ESP_OK && i < n; i++) {
            bool dup = !found[i].ssid[0];
            for (int k = 0; k < count && !dup; k++) dup = !strcmp(names[k], (char *)found[i].ssid);
            if (!dup) { strlcpy(names[count], (char *)found[i].ssid, 33); list[count] = names[count]; count++; }
        }
        if (!count) {
            char line[80];
            if (e != ESP_OK) snprintf(line, sizeof line, "Looking for WiFi networks\n%s", esp_err_to_name(e));
            else snprintf(line, sizeof line, "Looking for WiFi networks\nnone found, try %d", tries + 2);
            ui_status(line);
            vTaskDelay(pdMS_TO_TICKS(2000));
        }
    }
    xEventGroupClearBits(flags, CHOSEN);
    ui_wifi_setup(list, count);
    while (!(xEventGroupWaitBits(flags, CHOSEN, pdTRUE, pdFALSE, pdMS_TO_TICKS(2000)) & CHOSEN)) ALIVE();
}
static bool join(void)
{
    char line[80];
    wifi_config_t wc = {0};
    strlcpy((char *)wc.sta.ssid, ssid, sizeof wc.sta.ssid);
    strlcpy((char *)wc.sta.password, pass, sizeof wc.sta.password);
    snprintf(line, sizeof line, "Connecting to %s", ssid);
    ui_status(line);
    xEventGroupClearBits(flags, GOT_IP | LOST);
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    joining = true;
    esp_wifi_connect();
    return xEventGroupWaitBits(flags, GOT_IP, pdFALSE, pdFALSE, pdMS_TO_TICKS(20000)) & GOT_IP;
}

/* ---------- the Workshop over HTTP ---------- */
static int http_json(const char *path, const char *body, char **out)
{
    char url[200], auth[100];
    snprintf(url, sizeof url, "http://%s:%d%s", host, port, path);
    esp_http_client_config_t c = {.url = url, .timeout_ms = 8000};
    esp_http_client_handle_t h = esp_http_client_init(&c);
    int blen = body ? strlen(body) : 0, status = -1;
    *out = NULL;
    esp_http_client_set_method(h, body ? HTTP_METHOD_POST : HTTP_METHOD_GET);
    if (key[0]) { snprintf(auth, sizeof auth, "Bearer %s", key); esp_http_client_set_header(h, "Authorization", auth); }
    if (body) esp_http_client_set_header(h, "Content-Type", "application/json");
    if (esp_http_client_open(h, blen) == ESP_OK) {
        if (blen) esp_http_client_write(h, body, blen);
        int64_t len = esp_http_client_fetch_headers(h);
        size_t cap = len > 0 ? (size_t)len + 1 : 16384, n = 0;
        char *buf = heap_caps_malloc(cap, BIG);
        status = esp_http_client_get_status_code(h);
        while (buf) {
            if (n + 1 >= cap) { cap *= 2; char *more = heap_caps_realloc(buf, cap, BIG); if (!more) break; buf = more; }
            int r = esp_http_client_read(h, buf + n, cap - n - 1);
            if (r <= 0) break;
            n += r;
        }
        if (buf) { buf[n] = 0; *out = buf; }
    }
    esp_http_client_cleanup(h);
    return status;
}
/* The bytes of a picture: a path is asked of the Workshop, which fetches it from Home Assistant; a whole address is
 * asked for directly. Up to 2 MB. */
bool net_get(const char *src, uint8_t **out, size_t *len)
{
    char url[1300];
    bool whole = !strncmp(src, "http", 4);
    if (whole) strlcpy(url, src, sizeof url); else snprintf(url, sizeof url, "http://%s:%d%s", host, port, src);
    esp_http_client_config_t c = {.url = url, .timeout_ms = 10000, .crt_bundle_attach = esp_crt_bundle_attach, .buffer_size_tx = 2048};
    esp_http_client_handle_t h = esp_http_client_init(&c);
    bool ok = false;
    *out = NULL; *len = 0;
    if (h && esp_http_client_open(h, 0) == ESP_OK) {
        int64_t total = esp_http_client_fetch_headers(h);
        size_t cap = total > 0 ? (size_t)total + 1 : 65536, got = 0;
        uint8_t *buf = esp_http_client_get_status_code(h) == 200 && cap < 2 * 1024 * 1024 ? heap_caps_malloc(cap, BIG) : NULL;
        while (buf) {
            if (got + 1 >= cap) { if (cap >= 2 * 1024 * 1024) break; cap *= 2; uint8_t *more = heap_caps_realloc(buf, cap, BIG); if (!more) break; buf = more; }
            int r = esp_http_client_read(h, (char *)buf + got, cap - got - 1);
            if (r <= 0) break;
            got += r;
        }
        if (buf && got) { *out = buf; *len = got; ok = true; } else heap_caps_free(buf);
    }
    if (h) esp_http_client_cleanup(h);
    return ok;
}
static void tell(const char *text)   /* a line in the Workshop's log, so a panel on the wall can be diagnosed from there */
{
    cJSON *j = cJSON_CreateObject(); char *out, *s;
    cJSON_AddStringToObject(j, "text", text);
    s = cJSON_PrintUnformatted(j);
    http_json("/api/log", s, &out);
    cJSON_free(s); cJSON_Delete(j); heap_caps_free(out);
}
static bool find_workshop(void)
{
    mdns_result_t *r = NULL;
    if (mdns_query_ptr("_daedalus", "_tcp", 3000, 4, &r) != ESP_OK || !r) return false;
    bool ok = false;
    for (mdns_result_t *x = r; x && !ok; x = x->next)
        for (mdns_ip_addr_t *a = x->addr; a && !ok; a = a->next)
            if (a->addr.type == ESP_IPADDR_TYPE_V4) { snprintf(host, sizeof host, IPSTR, IP2STR(&a->addr.u_addr.ip4)); port = x->port; ok = true; }
    mdns_query_results_free(r);
    return ok;
}
/* Announce this panel. The Workshop lists it as waiting until it is approved there; then it hands out the key. */
static bool hello(char *name, size_t cap)
{
    char body[240], *out;
    snprintf(body, sizeof body, "{\"id\":\"%s\",\"name\":\"ESP32 Panel %s\",\"model\":\"Waveshare ESP32-S3-Touch-LCD-7B\",\"width\":%d,\"height\":%d,\"scale\":1}",
             dev_id, dev_id + strlen(dev_id) - 4, PANEL_W, PANEL_H);
    bool ok = false;
    if (http_json("/api/hello", body, &out) == 200 && out) {
        cJSON *j = cJSON_Parse(out), *k = cJSON_GetObjectItem(j, "key"), *n = cJSON_GetObjectItem(j, "name");
        if (cJSON_IsString(n)) strlcpy(name, n->valuestring, cap);
        if (cJSON_IsString(k)) { strlcpy(key, k->valuestring, sizeof key); ok = true; }
        cJSON_Delete(j);
    }
    heap_caps_free(out);
    return ok;
}

/* ---------- Home Assistant, through the relay ---------- */
/* Nothing is sent from the task that asks: a touch comes from the screen's task, and the screen must never wait
 * for the network. What is to be sent is put in a line; one task of its own sends it. */
static QueueHandle_t outbox;
static SemaphoreHandle_t ws_guard;   /* held while the line to Home Assistant is written to, or taken down and put up */
static void ws_send(cJSON *j)
{
    char *s = cJSON_PrintUnformatted(j);
    cJSON_Delete(j);
    if (s && xQueueSend(outbox, &s, 0) != pdTRUE) cJSON_free(s);
}
/* From the script: a message for Home Assistant, or a line for the Workshop's log. Both go in the same line. */
static void put(const char *text, bool log)
{
    size_t n = strlen(text);
    char *s = cJSON_malloc(n + 2);
    if (!s) return;
    if (log) s[0] = 1;
    memcpy(s + (log ? 1 : 0), text, n + 1);
    if (xQueueSend(outbox, &s, 0) != pdTRUE) cJSON_free(s);
}
/* Home Assistant takes one thing first on a new connection: the panel's key. Whatever the script wants to say
 * before the panel has been let in is not sent, or the connection would be refused. */
static volatile bool let_in;
void net_ha_send(const char *text) { if (let_in) put(text, false); }
void net_tell_later(const char *text) { put(text, true); }
static void sender(void *arg)
{
    char *s;
    for (;;) {
        if (xQueueReceive(outbox, &s, portMAX_DELAY) != pdTRUE) continue;
        if (s[0] == 1) tell(s + 1);   /* a line for the Workshop's log, from the script */
        else {
            xSemaphoreTake(ws_guard, portMAX_DELAY);
            if (ha_ws && esp_websocket_client_is_connected(ha_ws)) esp_websocket_client_send_text(ha_ws, s, strlen(s), pdMS_TO_TICKS(3000));
            xSemaphoreGive(ws_guard);
        }
        cJSON_free(s);
    }
}
/* A panel on a wall has nobody to restart it. The screen's task and this one each say regularly that they still
 * run; when either falls silent, the panel starts again by itself. */
static void watch(void *arg)
{
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(5000));
        int64_t now = esp_timer_get_time();
        if (now - ui_beat > 45LL * 1000000 || now - net_beat > 600LL * 1000000) esp_restart();
    }
}
void ha_call(const char *domain, const char *service, const char *entity, cJSON *data)
{
    cJSON *j = cJSON_CreateObject(), *t = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "id", next_id++);
    cJSON_AddStringToObject(j, "type", "call_service");
    cJSON_AddStringToObject(j, "domain", domain);
    cJSON_AddStringToObject(j, "service", service);
    if (entity && entity[0]) { cJSON_AddStringToObject(t, "entity_id", entity); cJSON_AddItemToObject(j, "target", t); } else cJSON_Delete(t);
    cJSON_AddItemToObject(j, "service_data", data ? data : cJSON_CreateObject());
    ws_send(j);
}
static void add_entity(cJSON *list, cJSON *e)
{
    if (!cJSON_IsString(e) || !strchr(e->valuestring, '.')) return;
    cJSON *x; cJSON_ArrayForEach(x, list) if (!strcmp(x->valuestring, e->valuestring)) return;
    cJSON_AddItemToArray(list, cJSON_CreateString(e->valuestring));
}
/* Only the entities the design shows are asked for: a whole house is megabytes, a panel is a few dozen. */
static void subscribe(void)
{
    cJSON *j = cJSON_CreateObject(), *list = cJSON_CreateArray(), *page, *tile, *e;
    cJSON *d = design_doc ? cJSON_GetObjectItem(design_doc, "design") : NULL;
    cJSON_ArrayForEach(page, cJSON_GetObjectItem(d, "pages")) cJSON_ArrayForEach(tile, cJSON_GetObjectItem(page, "tiles")) {
        add_entity(list, cJSON_GetObjectItem(tile, "entity"));
        cJSON_ArrayForEach(e, cJSON_GetObjectItem(tile, "entities")) add_entity(list, e);
    }
    cJSON_AddNumberToObject(j, "id", 1);
    cJSON_AddStringToObject(j, "type", "subscribe_entities");
    cJSON_AddItemToObject(j, "entity_ids", list);
    if (cJSON_GetArraySize(list)) ws_send(j); else cJSON_Delete(j);
    /* the time and the date are Home Assistant's, in its time zone and language; it sends a new line each minute */
    j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "id", 2);
    cJSON_AddStringToObject(j, "type", "render_template");
    cJSON_AddStringToObject(j, "template", "{{ now().strftime('%-I:%M') }}|{{ now().strftime('%A, %B %-d') }}");
    ws_send(j);
}
static void take(const char *id, cJSON *s, cJSON *a, cJSON *gone, bool whole)
{
    ent_t *e = ent_get(id); cJSON *x;
    if (!e) return;
    if (cJSON_IsString(s)) strlcpy(e->state, s->valuestring, sizeof e->state);
    if (whole) { cJSON_Delete(e->attrs); e->attrs = a ? cJSON_Duplicate(a, true) : cJSON_CreateObject(); }
    else {
        if (!e->attrs) e->attrs = cJSON_CreateObject();
        cJSON_ArrayForEach(x, a) { cJSON_DeleteItemFromObject(e->attrs, x->string); cJSON_AddItemToObject(e->attrs, x->string, cJSON_Duplicate(x, true)); }
        cJSON_ArrayForEach(x, gone) if (cJSON_IsString(x)) cJSON_DeleteItemFromObject(e->attrs, x->valuestring);
    }
    ui_entity_changed(id);
}
/* A group of lights names its members. They are asked for too, so the group's popup can show each one. */
static void ask_members(void)
{
    cJSON *list = cJSON_CreateArray(), *m;
    int n = ent_n;
    for (int i = 0; i < n; i++) cJSON_ArrayForEach(m, cJSON_GetObjectItem(ents[i].attrs, "entity_id"))
        if (cJSON_IsString(m) && strchr(m->valuestring, '.') && !ent_find(m->valuestring) && ent_get(m->valuestring)) cJSON_AddItemToArray(list, cJSON_CreateString(m->valuestring));
    if (!cJSON_GetArraySize(list)) { cJSON_Delete(list); return; }
    cJSON *j = cJSON_CreateObject();
    cJSON_AddNumberToObject(j, "id", 3);
    cJSON_AddStringToObject(j, "type", "subscribe_entities");
    cJSON_AddItemToObject(j, "entity_ids", list);
    ws_send(j);
}
static bool scripted;   /* an engine script was pulled and draws the panel; without one, the built-in engine does */
static void on_ha_message(const char *text)
{
    cJSON *m = cJSON_Parse(text), *x;
    const char *type = cJSON_GetStringValue(cJSON_GetObjectItem(m, "type"));
    if (!type) { cJSON_Delete(m); return; }
    if (!strcmp(type, "auth_required")) {
        cJSON *j = cJSON_CreateObject();
        cJSON_AddStringToObject(j, "type", "auth"); cJSON_AddStringToObject(j, "access_token", key);
        ws_send(j);
    } else if (!strcmp(type, "auth_invalid")) xEventGroupSetBits(flags, REFUSED);
    else if (scripted) { if (!strcmp(type, "auth_ok")) let_in = true; js_ha(text); }   /* everything after signing in is the engine's business */
    else if (!strcmp(type, "auth_ok")) subscribe();
    else if (!strcmp(type, "event")) {
        cJSON *ev = cJSON_GetObjectItem(m, "event");
        int id = (int)cJSON_GetNumberValue(cJSON_GetObjectItem(m, "id"));
        if (id == 2) { const char *r = cJSON_GetStringValue(cJSON_GetObjectItem(ev, "result")); if (r) ui_clock(r); }
        if (id == 1 || id == 3) {
            cJSON_ArrayForEach(x, cJSON_GetObjectItem(ev, "a")) take(x->string, cJSON_GetObjectItem(x, "s"), cJSON_GetObjectItem(x, "a"), NULL, true);
            cJSON_ArrayForEach(x, cJSON_GetObjectItem(ev, "c")) { cJSON *plus = cJSON_GetObjectItem(x, "+"), *minus = cJSON_GetObjectItem(x, "-");
                take(x->string, cJSON_GetObjectItem(plus, "s"), cJSON_GetObjectItem(plus, "a"), cJSON_GetObjectItem(minus, "a"), false); }
            if (id == 1) ask_members();
            cJSON_ArrayForEach(x, cJSON_GetObjectItem(ev, "r")) if (cJSON_IsString(x)) { ent_t *e = ent_find(x->valuestring); if (e) { strcpy(e->state, "unavailable"); ui_entity_changed(e->id); } }
        }
    }
    cJSON_Delete(m);
}
/* A message can arrive in pieces; it is put together before it is read. */
static void on_ws(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    static char *buf[2]; static size_t cap[2];
    int which = (int)(intptr_t)arg;
    esp_websocket_event_data_t *d = data;
    if (id == WEBSOCKET_EVENT_CONNECTED && which == 1) xEventGroupSetBits(flags, NEW_SCRIPT);   /* back in touch with the Workshop: the engine may have changed meanwhile */
    if (id != WEBSOCKET_EVENT_DATA || (d->op_code != 1 && d->op_code != 0) || d->payload_len <= 0) return;
    if (which == 1) {   /* the Workshop: the design changed, or another firmware waits */
        if (d->payload_offset == 0) xEventGroupSetBits(flags, memmem(d->data_ptr, d->data_len, "firmware", 8) ? NEW_FIRMWARE : memmem(d->data_ptr, d->data_len, "script", 6) ? NEW_SCRIPT : NEW_DESIGN);
        return;
    }
    if ((size_t)d->payload_len + 1 > cap[which]) { heap_caps_free(buf[which]); cap[which] = d->payload_len + 1; buf[which] = heap_caps_malloc(cap[which], BIG); }
    if (!buf[which]) { cap[which] = 0; return; }
    memcpy(buf[which] + d->payload_offset, d->data_ptr, d->data_len);
    if (d->payload_offset + d->data_len >= d->payload_len) { buf[which][d->payload_len] = 0; on_ha_message(buf[which]); }
}
static void sockets(bool up)
{
    char url[220];
    let_in = false;
    xSemaphoreTake(ws_guard, portMAX_DELAY);
    if (ha_ws) { esp_websocket_client_stop(ha_ws); esp_websocket_client_destroy(ha_ws); ha_ws = NULL; }
    if (ev_ws) { esp_websocket_client_stop(ev_ws); esp_websocket_client_destroy(ev_ws); ev_ws = NULL; }
    if (!up) { xSemaphoreGive(ws_guard); return; }
    snprintf(url, sizeof url, "ws://%s:%d/api/websocket", host, port);
    esp_websocket_client_config_t c = {.uri = url, .buffer_size = 4096, .task_stack = 8192, .reconnect_timeout_ms = 5000, .network_timeout_ms = 10000};
    ha_ws = esp_websocket_client_init(&c);
    esp_websocket_register_events(ha_ws, WEBSOCKET_EVENT_ANY, on_ws, (void *)0);
    esp_websocket_client_start(ha_ws);
    snprintf(url, sizeof url, "ws://%s:%d/api/events?key=%s", host, port, key);
    c.uri = url;
    ev_ws = esp_websocket_client_init(&c);
    esp_websocket_register_events(ev_ws, WEBSOCKET_EVENT_ANY, on_ws, (void *)1);
    esp_websocket_client_start(ev_ws);
    xSemaphoreGive(ws_guard);
}
static void my_build(char *out)   /* which build runs: the start of its own fingerprint, as the Workshop reads it from the file */
{
    const esp_app_desc_t *d = esp_app_get_description();
    for (int i = 0; i < 8; i++) sprintf(out + 2 * i, "%02x", d->app_elf_sha256[i]);
}
/* The engine itself: a script the Workshop serves. It is asked for at the start and when the Workshop says it
 * changed. With none on offer, the engine built into this firmware draws the panel. */
static bool load_script(void)   /* true when the engine changed */
{
    bool changed = false;
    static char have[20];
    char path[60], *out;
    snprintf(path, sizeof path, "/api/script?have=%s", have);
    int status = http_json(path, NULL, &out);
    if (status == 200 && out) {
        cJSON *j = cJSON_Parse(out);
        const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(j, "text")), *v = cJSON_GetStringValue(cJSON_GetObjectItem(j, "version"));
        if (text && v) { strlcpy(have, v, sizeof have); ui_status(""); scripted = true; js_load(text); changed = true; }
        cJSON_Delete(j);
    } else if (status == 404 && scripted) { scripted = false; have[0] = 0; js_load(NULL); changed = true; }
    heap_caps_free(out);
    return changed;
}
/* 200 with a design to draw, 401 when the approval was withdrawn, anything else when the Workshop did not answer. */
static int load_design(void)
{
    char *out, line[140], build[17];
    int status = http_json("/api/design", NULL, &out);
    if (status == 200 && out) {
        cJSON *doc = cJSON_Parse(out), *d = cJSON_GetObjectItem(doc, "design");
        /* The design says how the panel hangs: upright or on its side, and whether upside down. The screen is set
         * up once, at the start, so another turn is kept and the panel starts again in it. */
        if (cJSON_IsObject(d)) {
            const char *o = cJSON_GetStringValue(cJSON_GetObjectItem(d, "orientation"));
            bool tall = o && !strcmp(o, "portrait"), flip = cJSON_IsTrue(cJSON_GetObjectItem(d, "flip"));
            int want = tall ? (flip ? 270 : 90) : (flip ? 180 : 0);
            nvs_handle_t h;
            if (want != rot_now && nvs_open("daedalus", NVS_READWRITE, &h) == ESP_OK) {
                nvs_set_i32(h, "rot", want); nvs_commit(h); nvs_close(h);
                esp_restart();
            }
        }
        sockets(false);            /* nothing may read the old design while it is replaced */
        if (scripted && cJSON_IsObject(d)) { char *t = cJSON_PrintUnformatted(d); if (t) { js_design(t); cJSON_free(t); } }
        else ui_build(cJSON_IsObject(d) ? d : NULL);
        cJSON_Delete(design_doc); design_doc = doc;
        if (!cJSON_IsObject(d)) ui_status("No panel is assigned to this device in Daedalus Workshop");
        sockets(true);
        my_build(build);
        snprintf(line, sizeof line, "engine esp32 %s build %s, drew %d buttons, %dx%d, start reason %d, up %d s", FW_VERSION, build, ui_tile_count(), PANEL_W, PANEL_H, (int)esp_reset_reason(), (int)(esp_timer_get_time() / 1000000));
        tell(line);
        { static bool told; char crash[220]; if (!told) { told = true; crash_line(crash, sizeof crash); if (crash[0]) tell(crash); } }
        /* a firmware that got this far works: it is kept. One that does not is given up for the one before it. */
        esp_ota_mark_app_valid_cancel_rollback();
    }
    heap_caps_free(out);
    return status;
}

/* ---------- a new firmware, over the network ----------
 * The Workshop keeps one firmware for this kind of board. The panel says which build it runs; when the Workshop
 * has another, the panel fetches it into its second slot and starts from there. True when the screen was used. */
static esp_err_t ota_auth(esp_http_client_handle_t h)
{
    static char auth[100];
    snprintf(auth, sizeof auth, "Bearer %s", key);
    return esp_http_client_set_header(h, "Authorization", auth);
}
static bool update_firmware(void)
{
    char path[100], url[220], build[17], line[100], *out;
    bool want = false;
    my_build(build);
    snprintf(path, sizeof path, "/api/firmware/" BOARD "?have=%s&check=1", build);
    if (http_json(path, NULL, &out) == 200 && out) { cJSON *j = cJSON_Parse(out); want = cJSON_IsTrue(cJSON_GetObjectItem(j, "update")); cJSON_Delete(j); }
    heap_caps_free(out);
    if (!want) return false;
    sockets(false);
    ui_status("Updating");
    snprintf(url, sizeof url, "http://%s:%d/api/firmware/" BOARD "?have=%s", host, port, build);
    esp_http_client_config_t hc = {.url = url, .timeout_ms = 15000, .keep_alive_enable = true};
    esp_https_ota_config_t oc = {.http_config = &hc, .http_client_init_cb = ota_auth};
    /* Fetched piece by piece, so the screen can say how far it is, and so a fetch that stops moving is given up
     * instead of waited for. */
    esp_https_ota_handle_t ota = NULL;
    esp_err_t e = esp_https_ota_begin(&oc, &ota);
    int total = e == ESP_OK ? esp_https_ota_get_image_size(ota) : 0, shown = -1, last = 0;
    int64_t moved = esp_timer_get_time();
    while (e == ESP_OK) {
        e = esp_https_ota_perform(ota);
        if (e != ESP_ERR_HTTPS_OTA_IN_PROGRESS) break;
        e = ESP_OK;
        int got = esp_https_ota_get_image_len_read(ota), pct = total > 0 ? (int)((int64_t)got * 100 / total) : 0;
        if (got != last) { last = got; moved = esp_timer_get_time(); ALIVE(); }
        else if (esp_timer_get_time() - moved > 30LL * 1000000) { e = ESP_ERR_TIMEOUT; break; }
        if (pct / 5 != shown) { shown = pct / 5; snprintf(line, sizeof line, "Updating\n%d%%", pct); ui_status(line); }
    }
    if (e == ESP_OK && !esp_https_ota_is_complete_data_received(ota)) e = ESP_ERR_INVALID_SIZE;
    if (e == ESP_OK) e = esp_https_ota_finish(ota); else if (ota) esp_https_ota_abort(ota);
    if (e == ESP_OK) { tell("firmware fetched, restarting"); vTaskDelay(pdMS_TO_TICKS(300)); esp_restart(); }
    snprintf(line, sizeof line, "firmware update failed: %s", esp_err_to_name(e));
    tell(line);
    return true;
}
/* A fetched firmware has three minutes to reach the Workshop and draw. If it does not, the panel goes back. */
static void give_up(void *arg)
{
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) esp_ota_mark_app_invalid_rollback_and_reboot();
}

static void run(void *arg)
{
    char name[48] = "", line[140];
    creds(false);
    for (;;) {
        ALIVE();
        if (!ssid[0]) ask_wifi();
        if (join()) break;
        ssid[0] = 0;
    }
    creds(true);
    mdns_init();
    for (;;) {
        ui_status("Looking for Daedalus Workshop");
        while (!find_workshop()) { ALIVE(); vTaskDelay(pdMS_TO_TICKS(2000)); }
        key[0] = 0;
        while (!hello(name, sizeof name)) {
            ALIVE();
            snprintf(line, sizeof line, "Waiting for approval in Daedalus Workshop\n%s", name[0] ? name : dev_id);
            ui_status(line);
            vTaskDelay(pdMS_TO_TICKS(4000));
        }
        xEventGroupClearBits(flags, NEW_DESIGN | REFUSED);
        load_script();
        int status = load_design(), quiet = 0, offline = 0, since = 1800;
   /* a firmware is looked for at the start, when told, and each hour */
        while (status != 401 && quiet < 30) {
            if (status == 200 && since++ >= 1800) { since = 0; if (update_firmware()) status = load_design(); }
            EventBits_t b = xEventGroupWaitBits(flags, NEW_DESIGN | REFUSED | NEW_FIRMWARE | NEW_SCRIPT, pdTRUE, pdFALSE, pdMS_TO_TICKS(2000));
            ALIVE();
            /* the Workshop's line gone quiet for a while: the design is asked for again, which also finds a Workshop that moved */
            if (ev_ws && !esp_websocket_client_is_connected(ev_ws)) { if (++offline > 30) { offline = 0; status = 0; } } else offline = 0;
            if (b & REFUSED) break;
            if (b & NEW_FIRMWARE) since = 1800;
            if (b & NEW_SCRIPT && load_script()) status = 0;   /* drawn anew only when the engine really changed: a new connection alone is no reason */
            if (b & NEW_DESIGN || status != 200) status = load_design();
            quiet = status == 200 ? 0 : quiet + 1;   /* a Workshop gone for a minute is looked for again; its address may have changed */
        }
        sockets(false);
    }
}

/* The radio is set up before the screen: it needs its share of the small internal memory, and the screen takes
 * what is left. What went wrong, if anything, is kept to be shown once there is a screen. */
static char radio_fault[96];
void net_init(void)
{
    uint8_t mac[6];
    esp_err_t e;
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(dev_id, sizeof dev_id, "esp32-%02x%02x%02x%02x%02x%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    flags = xEventGroupCreate();
    ents = heap_caps_calloc(MAX_ENTS, sizeof(ent_t), BIG);
    wifi_init_config_t wic = WIFI_INIT_CONFIG_DEFAULT();
    const char *step = "netif";
    if ((e = esp_netif_init()) == ESP_OK) { step = "event loop"; e = esp_event_loop_create_default(); }
    if (e == ESP_OK) { step = "wifi init"; esp_netif_create_default_wifi_sta(); e = esp_wifi_init(&wic); }
    if (e == ESP_OK) {
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL);
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, NULL);
        step = "wifi mode"; e = esp_wifi_set_mode(WIFI_MODE_STA);
    }
    if (e == ESP_OK) { step = "wifi start"; e = esp_wifi_start(); }
    if (e != ESP_OK) snprintf(radio_fault, sizeof radio_fault, "WiFi does not start\n%s: %s\nfree memory %u", step, esp_err_to_name(e), (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    ESP_LOGI(TAG, "panel %s", dev_id);
}
void net_start(void)
{
    static esp_timer_handle_t timer;
    const esp_timer_create_args_t ta = {.callback = give_up, .name = "give_up"};
    if (esp_timer_create(&ta, &timer) == ESP_OK) esp_timer_start_once(timer, 180ULL * 1000000);
    outbox = xQueueCreate(32, sizeof(char *));
    ws_guard = xSemaphoreCreateMutex();
    js_start();
    xTaskCreate(sender, "send", 4096, NULL, 4, NULL);
    ui_beat = net_beat = esp_timer_get_time();
    xTaskCreate(watch, "watch", 3072, NULL, 6, NULL);
    if (radio_fault[0]) { ui_status(radio_fault); return; }
    xTaskCreate(run, "net", 8192, NULL, 4, NULL);
}
