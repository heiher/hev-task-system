/*
 ============================================================================
 Name        : task-swap.c
 Author      : Heiher <r@hev.cc>
 Copyright   : Copyright (c) 2026 everyone.
 Description : Task Stack Swap Test
 ============================================================================
 */

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>

#include <hev-sys.h>
#include <hev-task.h>
#include <hev-task-call.h>
#include <hev-task-dns.h>
#include <hev-task-mutex.h>
#include <hev-task-system.h>

#ifdef __linux__
#include <unistd.h>
#include <sys/mman.h>
#endif

#define FILL_SIZE (8 * 1024)
#define SLEEPERS (16)
#define CALL_STACK_SIZE (64 * 1024)

static volatile unsigned char *swap_addr;
static HevTaskMutex mutex;
static HevTaskCall *call;

/* Whether the page holding addr is resident, -1 if unknown. */
static int
resident (volatile void *addr)
{
#ifdef __linux__
    uintptr_t page_size = getpagesize ();
    void *page = (void *)((uintptr_t)addr & ~(page_size - 1));
    unsigned char vec;

    if (mincore (page, page_size, &vec) < 0)
        return -1;

    return vec & 1;
#else
    return -1;
#endif
}

static void
fill (volatile unsigned char *buf, size_t size, unsigned int seed)
{
    size_t i;

    for (i = 0; i < size; i++)
        buf[i] = (unsigned char)(seed + i * 7);
}

static void
check (volatile unsigned char *buf, size_t size, unsigned int seed)
{
    size_t i;

    for (i = 0; i < size; i++)
        assert (buf[i] == (unsigned char)(seed + i * 7));
}

/* Keep live data in a frame on the stack across a swapped wait. */
static __attribute__ ((noinline)) void
wait_on_stack (unsigned int seed, int swap)
{
    volatile unsigned char buf[FILL_SIZE];

    fill (buf, sizeof (buf), seed);
    swap_addr = buf;

    if (swap)
        hev_task_swap_out_stack (hev_task_self ());
    hev_task_yield (HEV_TASK_WAITIO);

    check (buf, sizeof (buf), seed);
}

static __attribute__ ((noinline)) void
sleep_swapped (unsigned int seed, unsigned int ms)
{
    volatile unsigned char buf[256];

    fill (buf, sizeof (buf), seed);

    hev_task_swap_out_stack (hev_task_self ());
    assert (hev_task_sleep (ms) == 0);

    check (buf, sizeof (buf), seed);
}

static void
waiter_entry (void *data)
{
    wait_on_stack (0x11, 1);

    /* A request taken by a plain yield is dropped, not kept for later. */
    hev_task_swap_out_stack (hev_task_self ());
    hev_task_yield (HEV_TASK_YIELD);
    wait_on_stack (0x22, 0);
}

static void
waker_entry (void *data)
{
    HevTask *task = data;
    int i;

    for (i = 0; i < 2; i++) {
        while (hev_task_get_state (task) != HEV_TASK_WAITING)
            hev_task_yield (HEV_TASK_YIELD);

        /* All the stack pages, the live frame included, are released. */
        if (i == 0)
            assert (resident (swap_addr) != 1);
        else
            assert (resident (swap_addr) != 0);

        hev_task_wakeup (task);
        hev_task_yield (HEV_TASK_YIELD);
    }

    hev_task_unref (task);
}

static void
sleeper_entry (void *data)
{
    uintptr_t id = (uintptr_t)data;

    /* Interleaved expiries rebalance the timer tree while swapped out. */
    sleep_swapped (id, 1 + (id * 7) % SLEEPERS);
    sleep_swapped (id + 1, 1 + (id * 3) % SLEEPERS);
}

static void
locker_entry (void *data)
{
    hev_task_mutex_lock (&mutex);
    hev_task_yield (HEV_TASK_YIELD);
    hev_task_yield (HEV_TASK_YIELD);
    hev_task_mutex_unlock (&mutex);
}

static void
contender_entry (void *data)
{
    volatile unsigned char buf[256];

    fill (buf, sizeof (buf), 0x33);

    /* The waiter node is on the stack, the request must be dropped. */
    hev_task_swap_out_stack (hev_task_self ());
    hev_task_mutex_lock (&mutex);
    hev_task_mutex_unlock (&mutex);

    check (buf, sizeof (buf), 0x33);
}

static void
call_entry (HevTaskCall *call)
{
    /* Not on the task's stack, the request must be dropped. */
    hev_task_swap_out_stack (hev_task_self ());
    hev_task_sleep (1);
}

static void
caller_entry (void *data)
{
    volatile unsigned char buf[256];
    HevTask *other = data;

    /* Not the running task, must be a no-op. */
    hev_task_swap_out_stack (other);

    fill (buf, sizeof (buf), 0x44);
    hev_task_call_jump (call, call_entry);
    check (buf, sizeof (buf), 0x44);

    hev_task_unref (other);
}

static void
run (HevTaskEntry entry, void *data)
{
    HevTask *task;

    task = hev_task_new (-1);
    assert (task);
    hev_task_run (task, entry, data);
}

int
main (int argc, char *argv[])
{
    unsigned char call_stack[CALL_STACK_SIZE] __attribute__ ((aligned (16)));
    HevTaskCall call_obj;
    struct addrinfo *ai;
    HevTask *task;
    uintptr_t i;

    assert (hev_task_system_init () == 0);

    /* Waits that drop the request may be made outside of tasks. */
    assert (hev_task_dns_getaddrinfo ("127.0.0.1", "80", NULL, &ai) == 0);
    freeaddrinfo (ai);

    task = hev_task_new (-1);
    assert (task);
    hev_task_run (task, waiter_entry, NULL);
    run (waker_entry, hev_task_ref (task));

    for (i = 0; i < SLEEPERS; i++)
        run (sleeper_entry, (void *)i);

    hev_task_mutex_init (&mutex);
    run (locker_entry, NULL);
    run (contender_entry, NULL);

    call_obj.stack_top = call_stack + CALL_STACK_SIZE;
    call = &call_obj;
    run (caller_entry, hev_task_new (-1));

    hev_task_system_run ();

    hev_task_system_fini ();

    return 0;
}
