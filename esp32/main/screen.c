/* The screen's light. A panel left alone is dimmed after a time, and its light put out after a time, as its design
 * says. A touch brings the light back; a touch that meets the screen dark only wakes it and presses nothing. */
#include "esp_lv_adapter.h"
#include "io_extension.h"
#include "rgb_lcd_port.h"
#include "app.h"

static lv_indev_read_cb_t glass;    /* the reading of the glass as the board gives it */
static volatile uint32_t last;      /* when the glass was last touched, or a design last came */
static volatile int dim_s, dim_pct, off_s;   /* from the design; 0 seconds: not asked for */
static int lit = 100;               /* the light as it is, in percent; 0 is out */
static bool waking;                 /* the touch that woke the screen is still down */

/* only on the screen's own task: the light and the glass share one line to the board */
static void light(int pct)
{
    if (pct == lit) return;
    if (pct) { IO_EXTENSION_Pwm_Output(100 - pct); if (!lit) wavesahre_rgb_lcd_bl_on(); }   /* this board counts the other way: 0 is full */
    else wavesahre_rgb_lcd_bl_off();
    lit = pct;
}
static void touched(lv_indev_t *in, lv_indev_data_t *data)
{
    glass(in, data);
    if (data->state != LV_INDEV_STATE_PRESSED) { waking = false; return; }
    last = lv_tick_get();
    if (!lit) waking = true;
    light(100);
    if (waking) data->state = LV_INDEV_STATE_RELEASED;
}
static void watch(lv_timer_t *t)
{
    int idle = (int)(lv_tick_elaps(last) / 1000);
    light(off_s && idle >= off_s ? 0 : dim_s && idle >= dim_s ? dim_pct : 100);
}

void screen_start(void *indev)
{
    lv_indev_t *touch = indev;
    last = lv_tick_get();
    IO_EXTENSION_Pwm_Output(0);   /* full: the board keeps a dimmed light across a restart */
    if (touch) { glass = lv_indev_get_read_cb(touch); lv_indev_set_read_cb(touch, touched); }
    lv_timer_create(watch, 500, NULL);
}
/* "screen": {"dim": minutes, "level": percent, "off": minutes}; NULL or none of it: the light stays on */
void screen_design(const cJSON *d)
{
    const cJSON *s = cJSON_GetObjectItem(d, "screen");
    double dim = cJSON_GetNumberValue(cJSON_GetObjectItem(s, "dim")), level = cJSON_GetNumberValue(cJSON_GetObjectItem(s, "level")), off = cJSON_GetNumberValue(cJSON_GetObjectItem(s, "off"));
    dim_pct = level >= 1 && level <= 100 ? (int)level : 20;
    dim_s = dim > 0 ? (int)(dim * 60) : 0;
    off_s = off > 0 ? (int)(off * 60) : 0;
    last = lv_tick_get();   /* a new design is seen lit */
}
