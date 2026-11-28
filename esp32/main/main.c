#include <assert.h>
#include "esp_heap_caps.h"
#include "esp_lv_adapter.h"
#include "nvs_flash.h"
#include "rgb_lcd_port.h"
#include "app.h"

static void *big_malloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

void app_main(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) { nvs_flash_erase(); nvs_flash_init(); }
    /* a design and the states of a house do not fit in the small internal memory */
    cJSON_Hooks hooks = {.malloc_fn = big_malloc, .free_fn = heap_caps_free};
    cJSON_InitHooks(&hooks);
    net_init();

    const esp_lv_adapter_rotation_t rotation = ESP_LV_ADAPTER_ROTATE_0;
    esp_lcd_panel_handle_t panel = NULL;
    esp_lcd_touch_handle_t touch = NULL;
    ESP_ERROR_CHECK(waveshare_esp32_s3_rgb_lcd_init(ESP_LV_ADAPTER_TEAR_AVOID_MODE_DEFAULT_RGB, rotation, &panel, &touch));
    wavesahre_rgb_lcd_bl_on();

    esp_lv_adapter_config_t cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    cfg.task_stack_size = 16 * 1024;
    cfg.stack_in_psram = true;
    ESP_ERROR_CHECK(esp_lv_adapter_init(&cfg));
    esp_lv_adapter_display_config_t dc = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(panel, NULL, SCREEN_W, SCREEN_H, rotation);
    dc.profile.use_psram = true;
    lv_display_t *disp = esp_lv_adapter_register_display(&dc);
    assert(disp != NULL);
    if (touch != NULL) {
        esp_lv_adapter_touch_config_t tc = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, touch);
        assert(esp_lv_adapter_register_touch(&tc) != NULL);
    }
    ESP_ERROR_CHECK(esp_lv_adapter_start());

    ui_status("Daedalus Panel " FW_VERSION);
    net_start();
}
