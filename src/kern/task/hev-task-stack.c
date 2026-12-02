/*
 ============================================================================
 Name        : hev-task-stack.c
 Author      : Heiher <r@hev.cc>
 Copyright   : Copyright (c) 2026 everyone.
 Description :
 ============================================================================
 */

#include <stdint.h>

#include "sys/hev-sys-private.h"
#include "lib/misc/hev-compiler.h"

#include "hev-task-stack.h"

/*
 * Keep a margin below sp for the red zone and callee frames. It must cover
 * every frame still live below the caller while the pages are discarded,
 * i.e. the return addresses of hev_task_stack_release and the system
 * discard call.
 */
#define STACK_RELEASE_MARGIN (512 + HEV_SYS_PAGE_DISCARD_STACK_SIZE)

void
hev_task_stack_discard (uintptr_t start, void *sp)
{
    uintptr_t page_size = hev_sys_page_size ();
    uintptr_t end;

    start = ALIGN_UP (start, page_size);
    end = ALIGN_DOWN ((uintptr_t)sp - STACK_RELEASE_MARGIN, page_size);
    if (end > start)
        hev_sys_page_discard ((void *)start, end - start);
}
