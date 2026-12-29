/**
 * @file z8ui_port_hooks.h
 * Freestanding hooks for LV_ENABLE_GLOBAL_CUSTOM and LV_MEM_POOL_ALLOC.
 */
#ifndef Z8UI_PORT_HOOKS_H
#define Z8UI_PORT_HOOKS_H

#include <stddef.h>

struct _lv_global_t;

struct _lv_global_t *z8ui_port_get_global(void);
void *z8ui_port_get_mem_pool(size_t size);

#endif /* Z8UI_PORT_HOOKS_H */
