#include <assert.h>
#include "esp_heap_caps.h"
#include "esp_lcd_touch.h"
#include "esp_lv_adapter.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "io_extension.h"
#include "rgb_lcd_port.h"
#include "app.h"

int scr_w = PANEL_W, scr_h = PANEL_H, rot_now = 0;

static void *big_malloc(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

void app_main(void)
{
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) { nvs_flash_erase(); nvs_flash_init(); }
    /* a design and the states of a house do not fit in the small internal memory */
    cJSON_Hooks hooks = {.malloc_fn = big_malloc, .free_fn = heap_caps_free};
    cJSON_InitHooks(&hooks);
    net_init();
    cache_start();

    /* How the panel hangs is part of its design. The turn it asked for last is kept, and the screen starts in it. */
    nvs_handle_t h;
    int32_t rot = 0;
    if (nvs_open("daedalus", NVS_READONLY, &h) == ESP_OK) { nvs_get_i32(h, "rot", &rot); nvs_close(h); }
    if (rot != 90 && rot != 180 && rot != 270) rot = 0;
    rot_now = rot;
    const esp_lv_adapter_rotation_t rotation = (esp_lv_adapter_rotation_t)rot;
    esp_lcd_panel_handle_t panel = NULL;
    esp_lcd_touch_handle_t touch = NULL;
    ESP_ERROR_CHECK(waveshare_esp32_s3_rgb_lcd_init(ESP_LV_ADAPTER_TEAR_AVOID_MODE_DEFAULT_RGB, rotation, &panel, &touch));
    wavesahre_rgb_lcd_bl_on();
    IO_EXTENSION_Output(IO_EXTENSION_IO_4, 1);   /* the card's fourth line held high: the card is spoken to the SD way */
    card_start();

    esp_lv_adapter_config_t cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    cfg.task_stack_size = 16 * 1024;
    cfg.stack_in_psram = true;
    ESP_ERROR_CHECK(esp_lv_adapter_init(&cfg));
    esp_lv_adapter_display_config_t dc = ESP_LV_ADAPTER_DISPLAY_RGB_DEFAULT_CONFIG(panel, NULL, PANEL_W, PANEL_H, rotation);
    dc.profile.use_psram = true;
    lv_display_t *disp = esp_lv_adapter_register_display(&dc);
    assert(disp != NULL);
    scr_w = lv_display_get_horizontal_resolution(disp);
    scr_h = lv_display_get_vertical_resolution(disp);
    if (touch != NULL) {
        /* a finger follows the picture: the glass reports where it was touched as built, and that is turned the same way */
        esp_lcd_touch_set_mirror_x(touch, rot == 90 || rot == 180);
        esp_lcd_touch_set_mirror_y(touch, rot == 270 || rot == 180);
        esp_lcd_touch_set_swap_xy(touch, rot == 90 || rot == 270);
        esp_lv_adapter_touch_config_t tc = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, touch);
        lv_indev_t *in = esp_lv_adapter_register_touch(&tc);
        assert(in != NULL);
        screen_start(in);
    }
    ESP_ERROR_CHECK(esp_lv_adapter_start());

    ui_status("Daedalus Panel " FW_VERSION);
    net_start();
}
