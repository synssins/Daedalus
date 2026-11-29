/* When the panel crashes it restarts by itself, and nobody is there to read what it printed. So the place of the
 * crash is kept in a corner of memory that survives the restart, and told to the Workshop's log at the next start:
 * what kind of fault, in which task, and the addresses that lead to it. */
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_attr.h"
#include "esp_debug_helpers.h"
#include "esp_private/panic_internal.h"
#include "esp_system.h"
#include "app.h"

#define MARK 0xDAEDA105u
typedef struct { uint32_t mark; uint32_t pc[10]; int n; char reason[48]; char task[16]; } crash_t;
static RTC_NOINIT_ATTR crash_t kept;

void __real_esp_panic_handler(panic_info_t *info);
void __wrap_esp_panic_handler(panic_info_t *info)
{
    kept.mark = MARK; kept.n = 0;
    strlcpy(kept.reason, info->reason ? info->reason : "?", sizeof kept.reason);
    const char *t = xPortInIsrContext() ? "interrupt" : pcTaskGetName(NULL);
    strlcpy(kept.task, t ? t : "?", sizeof kept.task);
    kept.pc[kept.n++] = (uint32_t)info->addr;
    if (info->frame) {
        esp_backtrace_frame_t f = {.exc_frame = info->frame};
        XtExcFrame *x = info->frame;
        f.pc = x->pc; f.sp = x->a1; f.next_pc = x->a0;
        for (int i = 0; i < 8 && kept.n < 10 && f.next_pc; i++) { if (!esp_backtrace_get_next_frame(&f)) break; kept.pc[kept.n++] = (f.pc & 0x3fffffff) | 0x40000000; }   /* the address as the code map has it */
    }
    __real_esp_panic_handler(info);
}
/* The crash before this start, as one line; empty when this start was not after a crash. Read once. */
void crash_line(char *out, size_t cap)
{
    out[0] = 0;
    if (kept.mark != MARK || esp_reset_reason() != ESP_RST_PANIC) { kept.mark = 0; return; }
    int at = snprintf(out, cap, "crashed before this start: %s in task %s at", kept.reason, kept.task);
    for (int i = 0; i < kept.n && at < (int)cap - 12; i++) at += snprintf(out + at, cap - at, " 0x%08x", (unsigned)kept.pc[i]);
    kept.mark = 0;
}
