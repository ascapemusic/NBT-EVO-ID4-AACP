// PC tests: no QNX device answers here. SPDX-License-Identifier: GPL-3.0-only
#ifndef NBT_TEST_DEVCTL_H
#define NBT_TEST_DEVCTL_H
#include <errno.h>
#include <stddef.h>
inline int devctl(int, int, void*, size_t, int*) { return ENOTTY; }
#endif
