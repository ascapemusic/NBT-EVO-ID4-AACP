/* nbt-wifi on iDrive 4: what lwIP's system layer (src/carplay/lwip_port/sys_arch.c) needs from the program around it.
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Valentin Radu (cond_init_mono, deadline_mono: src/carplay/cp_util.c)
 */
#include <pthread.h>
#include <time.h>
#include "cp_clock.h"
#include "wifi_os.h"

void cond_init_mono(pthread_cond_t* c)
{
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(c, &a);
    pthread_condattr_destroy(&a);
}

void deadline_mono(struct timespec* t, unsigned ms)
{
    clock_gettime(CLOCK_MONOTONIC, t);
    t->tv_sec += ms / 1000;
    t->tv_nsec += (long)(ms % 1000) * 1000000L;
    if (t->tv_nsec >= 1000000000L) {
        t->tv_nsec -= 1000000000L;
        ++t->tv_sec;
    }
}

unsigned cp_rand32(void)   /* TCP's first numbers */
{
    unsigned v = 0;
    random_bytes((unsigned char*)&v, sizeof(v));
    return v;
}
