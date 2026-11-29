/* The panel's engine on a PC. The engine's own files (js.c, pic.c) are compiled as they are; this stands in for
 * what they ask of the chip: its tasks and queues, its memory pools, its clock, its lock around the screen, and
 * its JPEG decoder. Every header the engine includes for those leads here. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---------- memory: one pool on a PC ---------- */
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define MALLOC_CAP_INTERNAL 4
void *heap_caps_malloc(size_t n, uint32_t caps);
void *heap_caps_calloc(size_t count, size_t n, uint32_t caps);
void *heap_caps_realloc(void *p, size_t n, uint32_t caps);
void *heap_caps_aligned_calloc(size_t align, size_t count, size_t n, uint32_t caps);
void heap_caps_free(void *p);
size_t heap_caps_get_allocated_size(void *p);

/* ---------- time, errors ---------- */
typedef int esp_err_t;
#define ESP_OK 0
int64_t esp_timer_get_time(void);   /* microseconds since the start */
size_t strlcpy(char *dst, const char *src, size_t cap);

/* ---------- the lock around the screen ---------- */
esp_err_t esp_lv_adapter_lock(int ms);
void esp_lv_adapter_unlock(void);

/* ---------- tasks and queues ---------- */
typedef struct sim_queue *QueueHandle_t;
typedef uint32_t TickType_t;
typedef int BaseType_t;
#define pdTRUE 1
#define pdFALSE 0
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(ms) ((TickType_t)(ms))
#define tskNO_AFFINITY 0
QueueHandle_t xQueueCreate(int length, int item_size);
BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait);
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait);
BaseType_t xTaskCreatePinnedToCoreWithCaps(void (*fn)(void *), const char *name, int stack, void *arg, int prio, void *handle, int core, uint32_t caps);

/* ---------- the JPEG decoder, by the names the chip's own has ---------- */
typedef enum { JPEG_ERR_OK = 0, JPEG_ERR_FAIL = -1 } jpeg_error_t;
typedef enum { JPEG_PIXEL_FORMAT_RGB565_LE = 1, JPEG_PIXEL_FORMAT_RGB888 = 2 } jpeg_pixel_format_t;
typedef struct { uint16_t width, height; } jpeg_resolution_t;
typedef struct { jpeg_pixel_format_t output_type; jpeg_resolution_t scale, clipper; int rotate; bool block_enable; } jpeg_dec_config_t;
#define DEFAULT_JPEG_DEC_CONFIG() {.output_type = JPEG_PIXEL_FORMAT_RGB888}
typedef struct { uint16_t width, height; } jpeg_dec_header_info_t;
typedef struct { uint8_t *inbuf; int inbuf_len, inbuf_remain; uint8_t *outbuf; int out_size; } jpeg_dec_io_t;
typedef void *jpeg_dec_handle_t;
jpeg_error_t jpeg_dec_open(jpeg_dec_config_t *config, jpeg_dec_handle_t *out);
jpeg_error_t jpeg_dec_parse_header(jpeg_dec_handle_t d, jpeg_dec_io_t *io, jpeg_dec_header_info_t *info);
jpeg_error_t jpeg_dec_get_outbuf_len(jpeg_dec_handle_t d, int *len);
jpeg_error_t jpeg_dec_process(jpeg_dec_handle_t d, jpeg_dec_io_t *io);
jpeg_error_t jpeg_dec_close(jpeg_dec_handle_t d);
