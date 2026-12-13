/* SPDX-License-Identifier: MIT */
/* A plugin's module entry (fw.h, "plugins"): a core built on its own into a .suprx. The host loads it when the
 * core is chosen and unloads it after. Linked with the core's objects, its own newlib, and FW_PLUGIN_CORE
 * naming the core (fw_core_<id>). */
#include <stdint.h>
#include <stddef.h>
#include "fw.h"

#ifndef FW_PLUGIN_CORE
#error "FW_PLUGIN_CORE: the core's symbol (fw_core_<id>)"
#endif
extern const fw_core_t FW_PLUGIN_CORE;

/* the host's clock, through the pointer it gives at start */
static uint64_t (*host_clock)(void);
uint64_t fw_clock_us(void) { return host_clock ? host_clock() : 0; }

/* the list a host links in (src cores_gen.c): a plugin has just its own core */
const fw_core_t *const FW_CORES[] = {&FW_PLUGIN_CORE, 0};
const int FW_CORE_COUNT = 1;

extern char __bss_start[], __bss_end[];
void fw_run_constructors(void);

int module_start(uint32_t args, void *argp) __attribute__((used));
int module_start(uint32_t args, void *argp)
{
    fw_plugin_args_t *a = argp;
    char *p;
    if (!a || args < sizeof(uint32_t) * 3 || a->magic != FW_PLUGIN_MAGIC) return 1;   /* (not for us: don't stay) */
    if (a->plugin_version) *a->plugin_version = FW_PLUGIN_VERSION;
    if (a->version != FW_PLUGIN_VERSION || a->size < sizeof *a) { if (a->core) *a->core = 0; return 1; }
    for (p = __bss_start; p < __bss_end; p++) *p = 0;   /* (zero, as the host's own start does) */
    fw_run_constructors();
    host_clock = a->clock_us;
    *a->core = &FW_PLUGIN_CORE;
    return 0;                                   /* SCE_KERNEL_START_SUCCESS: stay loaded */
}

int module_stop(uint32_t args, void *argp) __attribute__((used));
int module_stop(uint32_t args, void *argp)
{
    (void)args; (void)argp;
    return 0;                                   /* SCE_KERNEL_STOP_SUCCESS */
}
