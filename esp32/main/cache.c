/* What the panel last pulled, kept in its own flash: the engine script, the design and the font. With these it
 * shows its panel at once when it starts, and still shows it when the Workshop cannot be reached. The first time
 * the flash is used it has to be laid out, which takes a while; that happens in the background, and until it is
 * done nothing is kept and nothing is found. */
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_spiffs.h"
#include "app.h"

#define BIG (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
static volatile bool ready;

static void mount(void *arg)
{
    esp_vfs_spiffs_conf_t c = {.base_path = "/c", .partition_label = "storage", .max_files = 4, .format_if_mount_failed = true};
    ready = esp_vfs_spiffs_register(&c) == ESP_OK;
    vTaskDelete(NULL);
}
void cache_start(void) { xTaskCreate(mount, "cache", 4096, NULL, 2, NULL); }
bool cache_ready(void) { return ready; }

bool cache_get(const char *name, uint8_t **data, size_t *len)
{
    char path[48]; struct stat st;
    *data = NULL; *len = 0;
    if (!ready) return false;
    snprintf(path, sizeof path, "/c/%s", name);
    if (stat(path, &st) || st.st_size <= 0) return false;
    FILE *f = fopen(path, "rb");
    uint8_t *buf = f ? heap_caps_malloc(st.st_size + 1, BIG) : NULL;
    bool ok = buf && fread(buf, 1, st.st_size, f) == (size_t)st.st_size;
    if (f) fclose(f);
    if (!ok) { heap_caps_free(buf); return false; }
    buf[st.st_size] = 0;   /* text can be used as it is */
    *data = buf; *len = st.st_size;
    return true;
}
/* Written only when it differs from what is kept: flash wears with every write. */
bool cache_put(const char *name, const void *data, size_t len)
{
    char path[48], tmp[52]; uint8_t *old; size_t had;
    if (!ready) return false;
    if (cache_get(name, &old, &had)) { bool same = had == len && !memcmp(old, data, len); heap_caps_free(old); if (same) return true; }
    snprintf(path, sizeof path, "/c/%s", name); snprintf(tmp, sizeof tmp, "/c/%s.new", name);
    FILE *f = fopen(tmp, "wb");
    bool ok = f && fwrite(data, 1, len, f) == len;
    if (f) fclose(f);
    if (ok) { unlink(path); ok = rename(tmp, path) == 0; } else unlink(tmp);
    return ok;
}
