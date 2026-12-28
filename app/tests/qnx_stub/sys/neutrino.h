// Host tests only: what video_manager.cpp uses of QNX. No mdev server exists here, so every call fails.
#ifndef NBT_TEST_NEUTRINO_H
#define NBT_TEST_NEUTRINO_H
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/uio.h>
typedef struct iovec iov_t;
#define SETIOV(i, b, l) ((i)->iov_base = (void*)(b), (i)->iov_len = (l))
#define _NTO_TIMEOUT_SEND 1
#define _NTO_TIMEOUT_REPLY 2
static inline int TimerTimeout(int, int, void*, const uint64_t*, uint64_t*) { return 0; }
static inline int MsgSendvs_r(int, const iov_t*, int, void*, int) { return -EBADF; }
static inline int name_open(const char*, int) { errno = ENOENT; return -1; }
static inline int name_close(int) { return 0; }
#endif
