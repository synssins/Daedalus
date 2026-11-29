/* The emulator's road to the house: what esp32/main/net.c does on the chip, with a PC's means. It registers with the
 * Workshop as a panel of its own, is approved there like any other, pulls the engine script and its design, and
 * speaks to Home Assistant through the Workshop's relay. No WiFi set-up and no firmware update: a PC has neither. */
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <curl/curl.h>
#include "compat.h"
#include "cJSON.h"
#include "app.h"

static char host[80], key[100], dev_id[48];
static int port;
static volatile int want_design, want_script, ha_restart, let_in;
static CURL *ha;
static pthread_mutex_t ha_lock = PTHREAD_MUTEX_INITIALIZER;
static QueueHandle_t outbox;

/* ---------- HTTP ---------- */
typedef struct { char *p; size_t n; } buf_t;
static size_t grow(char *data, size_t size, size_t count, void *user)
{
    buf_t *b = user; size_t n = size * count;
    char *more = realloc(b->p, b->n + n + 1);
    if (!more) return 0;
    b->p = more; memcpy(b->p + b->n, data, n); b->n += n; b->p[b->n] = 0;
    return n;
}
static long http(const char *url, const char *body, buf_t *out)
{
    CURL *c = curl_easy_init();
    struct curl_slist *h = NULL;
    char auth[140];
    long status = 0;
    out->p = NULL; out->n = 0;
    if (key[0]) { snprintf(auth, sizeof auth, "Authorization: Bearer %s", key); h = curl_slist_append(h, auth); }
    if (body) { h = curl_slist_append(h, "Content-Type: application/json"); curl_easy_setopt(c, CURLOPT_POSTFIELDS, body); }
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, h);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, grow);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, out);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    if (curl_easy_perform(c) == CURLE_OK) curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
    curl_slist_free_all(h);
    curl_easy_cleanup(c);
    return status;
}
static long workshop(const char *path, const char *body, buf_t *out)
{
    char url[400];
    snprintf(url, sizeof url, "http://%s:%d%s", host, port, path);
    return http(url, body, out);
}
bool net_get(const char *src, uint8_t **out, size_t *len)
{
    buf_t b;
    long status = !strncmp(src, "http", 4) ? http(src, NULL, &b) : workshop(src, NULL, &b);
    if (status != 200 || !b.n) { free(b.p); *out = NULL; *len = 0; return false; }
    *out = (uint8_t *)b.p; *len = b.n;
    return true;
}
static void log_line(const char *text)
{
    cJSON *j = cJSON_CreateObject(); buf_t b;
    cJSON_AddStringToObject(j, "text", text);
    char *s = cJSON_PrintUnformatted(j);
    workshop("/api/log", s, &b);
    printf("log: %s\n", text); fflush(stdout);
    free(s); free(b.p); cJSON_Delete(j);
}

/* ---------- what the script sends: a message for Home Assistant, or a line for the log ---------- */
static void put(const char *text, int log)
{
    size_t n = strlen(text);
    char *s = malloc(n + 2);
    s[0] = log ? 1 : 2; memcpy(s + 1, text, n + 1);
    if (xQueueSend(outbox, &s, 0) != pdTRUE) free(s);
}
void net_ha_send(const char *text) { if (let_in) put(text, 0); }
void net_tell_later(const char *text) { put(text, 1); }
static void ws_text(CURL *c, const char *s)
{
    size_t sent = 0;
    pthread_mutex_lock(&ha_lock);
    if (c) curl_ws_send(c, s, strlen(s), &sent, 0, CURLWS_TEXT);
    pthread_mutex_unlock(&ha_lock);
}
static void *sender(void *arg)
{
    char *s;
    for (;;) {
        if (xQueueReceive(outbox, &s, portMAX_DELAY) != pdTRUE) continue;
        if (s[0] == 1) log_line(s + 1); else ws_text(ha, s + 1);
        free(s);
    }
    return NULL;
}

/* ---------- websockets ---------- */
static CURL *ws_open(const char *path)
{
    char url[400];
    CURL *c = curl_easy_init();
    snprintf(url, sizeof url, "ws://%s:%d%s", host, port, path);
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_CONNECT_ONLY, 2L);
    if (curl_easy_perform(c) != CURLE_OK) { curl_easy_cleanup(c); return NULL; }
    return c;
}
/* One whole text message, or NULL: nothing for a moment (again = 1) or the line is gone (again = 0). */
static char *ws_read(CURL *c, int *again)
{
    static __thread char *msg; static __thread size_t cap;
    size_t got = 0, n = 0;
    const struct curl_ws_frame *meta = NULL;
    *again = 1;
    for (;;) {
        if (got + 4096 > cap) { cap = cap ? cap * 2 : 65536; msg = realloc(msg, cap); }
        pthread_mutex_lock(&ha_lock);
        CURLcode r = curl_ws_recv(c, msg + got, cap - got - 1, &n, &meta);
        pthread_mutex_unlock(&ha_lock);
        if (r == CURLE_AGAIN) {
            if (!got) { curl_socket_t s; fd_set set; struct timeval tv = {0, 200000}; curl_easy_getinfo(c, CURLINFO_ACTIVESOCKET, &s); FD_ZERO(&set); FD_SET(s, &set); select((int)s + 1, &set, NULL, NULL, &tv); return NULL; }
            usleep(2000); continue;
        }
        if (r != CURLE_OK || (meta && meta->flags & CURLWS_CLOSE)) { *again = 0; return NULL; }
        if (meta && !(meta->flags & (CURLWS_TEXT | CURLWS_CONT))) { if (!got) return NULL; continue; }   /* a ping: curl answers it */
        got += n;
        if (meta && meta->bytesleft == 0 && !(meta->flags & CURLWS_CONT)) { msg[got] = 0; return msg; }
    }
}
static void *ha_line(void *arg)
{
    for (;;) {
        while (!key[0]) usleep(200000);
        CURL *c = ws_open("/api/websocket");
        if (!c) { sleep(2); continue; }
        pthread_mutex_lock(&ha_lock); ha = c; ha_restart = 0; let_in = 0; pthread_mutex_unlock(&ha_lock);
        for (int again = 1; again && !ha_restart;) {
            char *m = ws_read(c, &again);
            if (!m) continue;
            if (strstr(m, "\"auth_required\"")) { char a[200]; snprintf(a, sizeof a, "{\"type\":\"auth\",\"access_token\":\"%s\"}", key); ws_text(c, a); }
            else if (strstr(m, "\"auth_invalid\"")) { printf("Home Assistant refused the panel\n"); fflush(stdout); break; }
            else { if (!let_in && strstr(m, "\"auth_ok\"")) let_in = 1; js_ha(m); }
        }
        pthread_mutex_lock(&ha_lock); ha = NULL; let_in = 0; pthread_mutex_unlock(&ha_lock);
        curl_easy_cleanup(c);
        usleep(300000);
    }
    return NULL;
}
static void *events_line(void *arg)
{
    char path[200];
    for (;;) {
        while (!key[0]) usleep(200000);
        snprintf(path, sizeof path, "/api/events?key=%s", key);
        CURL *c = ws_open(path);
        if (!c) { sleep(2); continue; }
        want_script = 1;   /* back in touch with the Workshop: the engine may have changed meanwhile */
        for (int again = 1; again;) {
            char *m = ws_read(c, &again);
            if (!m) continue;
            if (strstr(m, "script")) want_script = 1; else if (!strstr(m, "firmware")) want_design = 1;
        }
        curl_easy_cleanup(c);
        sleep(2);
    }
    return NULL;
}

/* ---------- the flow: register, be approved, pull the engine and the design ---------- */
static volatile int again_script;   /* the order "script": read the engine script once more, changed or not */
void sim_script_again(void) { again_script = 1; }
static const char *script_file;   /* an engine script from a file here, in place of the Workshop's: to try a change before it goes to any panel */
static bool load_script(void)
{
    static char have[24];
    if (script_file) {
        FILE *f = fopen(script_file, "rb"); static long seen = -1;
        if (!f) { printf("no script at %s\n", script_file); fflush(stdout); return false; }
        fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
        char *text = malloc(len + 1); fread(text, 1, len, f); text[len] = 0; fclose(f);
        bool changed = len != seen || again_script; seen = len; again_script = 0;
        if (changed) { js_load(text); printf("engine script from file, %ld bytes\n", len); fflush(stdout); }
        free(text);
        return changed;
    }
    char path[80]; buf_t b; bool changed = false;
    snprintf(path, sizeof path, "/api/script?have=%s", have);
    long status = workshop(path, NULL, &b);
    if (status == 200 && b.p) {
        cJSON *j = cJSON_Parse(b.p);
        const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(j, "text")), *v = cJSON_GetStringValue(cJSON_GetObjectItem(j, "version"));
        if (text && v) { strlcpy(have, v, sizeof have); js_load(text); changed = true; printf("engine script %s\n", v); fflush(stdout); }
        cJSON_Delete(j);
    } else if (status == 404) { printf("the Workshop serves no engine script\n"); fflush(stdout); }
    free(b.p);
    return changed;
}
static void load_design(void)
{
    buf_t b;
    if (workshop("/api/design", NULL, &b) == 200 && b.p) {
        cJSON *doc = cJSON_Parse(b.p), *d = cJSON_GetObjectItem(doc, "design");
        if (cJSON_IsObject(d)) {
            /* a panel that follows a theme from the Workshop's library gets it beside its design: both go to the engine as one */
            cJSON *th = cJSON_GetObjectItem(doc, "theme");
            if (cJSON_IsObject(th)) cJSON_AddItemReferenceToObject(d, "themeRec", th);
            char *t = cJSON_PrintUnformatted(d); js_design(t); free(t); ha_restart = 1;
        }   /* a new line to Home Assistant for every design, as on the chip */
        else { printf("no panel is assigned to this device in the Workshop\n"); fflush(stdout); }
        cJSON_Delete(doc);
    }
    free(b.p);
}
static void *flow(void *arg)
{
    char body[300]; buf_t b;
    snprintf(body, sizeof body, "{\"id\":\"%s\",\"name\":\"Emulator %s\",\"model\":\"Daedalus Panel emulator\",\"width\":%d,\"height\":%d,\"scale\":1}", dev_id, dev_id, scr_w, scr_h);
    for (int n = 0; !key[0]; n++) {
        if (workshop("/api/hello", body, &b) == 200 && b.p) {
            cJSON *j = cJSON_Parse(b.p); const char *k = cJSON_GetStringValue(cJSON_GetObjectItem(j, "key"));
            if (k) strlcpy(key, k, sizeof key); else if (!n) { printf("waiting for approval in the Workshop as %s\n", dev_id); fflush(stdout); }
            cJSON_Delete(j);
        }
        free(b.p);
        if (!key[0]) sleep(3);
    }
    printf("approved\n"); fflush(stdout);
    load_script();
    load_design();
    want_script = want_design = 0;
    for (;;) {
        usleep(200000);
        if (want_script || again_script) { want_script = 0; if (load_script()) want_design = 1; }
        if (want_design) { want_design = 0; load_design(); }
    }
    return NULL;
}
void sim_net_start(const char *h, int p, const char *id, const char *script)
{
    script_file = script;
    pthread_t t;
    curl_global_init(CURL_GLOBAL_DEFAULT);
    strlcpy(host, h, sizeof host); port = p; snprintf(dev_id, sizeof dev_id, "%s", id);
    outbox = xQueueCreate(64, sizeof(char *));
    pthread_create(&t, NULL, sender, NULL);
    pthread_create(&t, NULL, flow, NULL);
    pthread_create(&t, NULL, ha_line, NULL);
    pthread_create(&t, NULL, events_line, NULL);
}
