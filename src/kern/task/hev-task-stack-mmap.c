/*
 ============================================================================
 Name        : hev-task-stack-mmap.c
 Author      : hev <r@hev.cc>
 Copyright   : Copyright (c) 2021 - 2026 hev
 Description :
 ============================================================================
 */

#include <stdint.h>

#include <hev-memory-allocator.h>

#include "sys/hev-sys-private.h"
#include "lib/misc/hev-compiler.h"

#include "hev-task-stack.h"

#if CONFIG_STACK_BACKEND == STACK_MMAP

struct _HevTaskStack
{
    int size;
    void *stack;
};

HevTaskStack *
hev_task_stack_new (int size)
{
    HevTaskStack *self;
    int page_size = hev_sys_page_size ();

    size = ALIGN_UP (size, page_size);
#ifdef ENABLE_STACK_OVERFLOW_DETECTION
    size += page_size;
#endif

    self = hev_malloc (sizeof (HevTaskStack));
    if (!self)
        return NULL;

    self->stack = hev_sys_page_map (size);
    if (!self->stack) {
        hev_free (self);
        return NULL;
    }

#ifdef ENABLE_STACK_OVERFLOW_DETECTION
    if (hev_sys_page_guard (self->stack, page_size) < 0) {
        hev_sys_page_unmap (self->stack, size);
        hev_free (self);
        return NULL;
    }
#endif

    self->size = size;

    return self;
}

void
hev_task_stack_destroy (HevTaskStack *self)
{
    hev_sys_page_unmap (self->stack, self->size);
    hev_free (self);
}

void
hev_task_stack_release (HevTaskStack *self, void *sp)
{
    uintptr_t start = (uintptr_t)self->stack;

#ifdef ENABLE_STACK_OVERFLOW_DETECTION
    start += hev_sys_page_size ();
#endif
    hev_task_stack_discard (start, sp);
}

void *
hev_task_stack_get_base (HevTaskStack *self)
{
    return self->stack;
}

void *
hev_task_stack_get_bottom (HevTaskStack *self)
{
    return (char *)self->stack + self->size;
}

#endif /* CONFIG_STACK_BACKEND == STACK_MMAP */
