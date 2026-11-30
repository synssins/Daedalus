/* The card in the panel's slot, where there is one. What the panel has shown before is kept on it under a name:
 * pictures cut to their size, and the lists of the folders a player offers. A panel without a card keeps none of
 * this and fetches everything each time. The card is never formatted here: one this panel cannot read is left as
 * it is. Everything of the panel's is in the folder "daedalus"; taking that folder away empties what is kept.
 *
 * A name is any text. Its file is found by a number made from the name, and the name is written at the head of the
 * file, so two names with the same number do not get each other's data. */
#include <stdio.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include "esp_heap_caps.h"
#include "app.h"

#define BIG (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
static volatile bool ready;
static char state[48] = "none";

#ifdef ESP_PLATFORM
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdmmc_host.h"
#define ROOT "/sd/daedalus"
#define MKDIR(p) mkdir(p, 0775)
#define LOW_MB 64   /* less room than this on the card: what is kept is thrown away and begun again */

static void empty(void)   /* shortcut: all of it goes at once, not the oldest first; sort by age if cards run full often */
{
    char dir[40], path[300];
    for (int k = 0; k < 256; k++) {
        snprintf(dir, sizeof dir, ROOT "/%02x", k);
        DIR *d = opendir(dir);
        if (!d) continue;
        for (struct dirent *e; (e = readdir(d)) != NULL;) { snprintf(path, sizeof path, "%s/%s", dir, e->d_name); unlink(path); }
        closedir(d);
    }
}
static void mount(void *arg)
{
    /* the board's own wiring: one data line, as its maker's example has it */
    esp_vfs_fat_sdmmc_mount_config_t mc = {.format_if_mount_failed = false, .max_files = 6, .allocation_unit_size = 16 * 1024};
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    sdmmc_card_t *card = NULL;
    host.max_freq_khz = SDMMC_FREQ_HIGHSPEED;
    slot.width = 1; slot.clk = 12; slot.cmd = 11; slot.d0 = 13;
    slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
    esp_err_t e = esp_vfs_fat_sdmmc_mount("/sd", &host, &slot, &mc, &card);
    if (e == ESP_OK) {
        uint64_t total = 0, room = 0;
        MKDIR(ROOT);
        esp_vfs_fat_info("/sd", &total, &room);
        if (room / (1024 * 1024) < LOW_MB) { empty(); esp_vfs_fat_info("/sd", &total, &room); }
        snprintf(state, sizeof state, "%u MB, %u MB free", (unsigned)(total / (1024 * 1024)), (unsigned)(room / (1024 * 1024)));
        ready = true;
    } else if (e == ESP_FAIL) {
        strlcpy(state, "not read: format it as FAT32", sizeof state);
    }
    vTaskDelete(NULL);
}
void card_start(void) { xTaskCreate(mount, "card", 6144, NULL, 2, NULL); }
#else
#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir(p, 0775)
#endif
#define ROOT "sim-card"   /* the emulator's card is a folder beside the program */
void card_start(void) { MKDIR(ROOT); ready = true; strcpy(state, "a folder"); }
#endif

const char *card_state(void) { return state; }

static void where(const char *name, char *dir, size_t dcap, char *path, size_t pcap)
{
    uint32_t h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)name; *p; p++) h = (h ^ *p) * 16777619u;
    snprintf(dir, dcap, ROOT "/%02x", (unsigned)(h >> 24));
    snprintf(path, pcap, "%s/%06x", dir, (unsigned)(h & 0xFFFFFF));
}
/* What is kept under a name; a 0 follows the data, so text can be used as it is. */
bool card_get(const char *name, uint8_t **data, size_t *len)
{
    char dir[40], path[56]; struct stat st;
    uint16_t nl = 0; size_t want = strlen(name);
    *data = NULL; *len = 0;
    if (!ready) return false;
    where(name, dir, sizeof dir, path, sizeof path);
    if (stat(path, &st) || st.st_size < (long)(2 + want)) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    size_t n = st.st_size - 2 - want;
    uint8_t *buf = heap_caps_malloc(want + n + 1, BIG);
    /* the name first, to see that the file is this name's; then the data is read over it */
    bool ok = buf && fread(&nl, 1, 2, f) == 2 && nl == want && fread(buf, 1, want, f) == want && !memcmp(buf, name, want) && fread(buf, 1, n, f) == n;
    fclose(f);
    if (!ok) { heap_caps_free(buf); return false; }
    buf[n] = 0;
    *data = buf; *len = n;
    return true;
}
/* A file cut short by a power loss is found out by its length when it is read: a picture's by the size in its own
 * head, a list's by not being whole JSON. */
bool card_put(const char *name, const void *data, size_t len)
{
    char dir[40], path[56];
    uint16_t nl = (uint16_t)strlen(name);
    if (!ready || strlen(name) > 4000) return false;
    where(name, dir, sizeof dir, path, sizeof path);
    MKDIR(dir);
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    bool ok = fwrite(&nl, 1, 2, f) == 2 && fwrite(name, 1, nl, f) == nl && fwrite(data, 1, len, f) == len;
    fclose(f);
    if (!ok) unlink(path);
    return ok;
}
