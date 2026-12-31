// PC tests: the names of QNX's resource managers that usb_direct.cpp's driver path claim uses. No such manager can be made here.
// SPDX-License-Identifier: GPL-3.0-only
#ifndef NBT_TEST_DISPATCH_H
#define NBT_TEST_DISPATCH_H
#include <stddef.h>
#include <sys/stat.h>
#include <time.h>
struct dispatch_t {};
struct dispatch_context_t {};
struct resmgr_context_t {};
struct io_open_t {};
struct iofunc_attr_t {};
typedef void RESMGR_HANDLE_T;
typedef int (*resmgr_any_t)(resmgr_context_t*, io_open_t*, RESMGR_HANDLE_T*, void*);
struct resmgr_connect_funcs_t { resmgr_any_t open, unlink, rename, mknod, readlink, link, mount; };
struct resmgr_io_funcs_t {};
struct resmgr_attr_t { unsigned nparts_max, msg_max_size; };
enum { _RESMGR_CONNECT_NFUNCS, _RESMGR_IO_NFUNCS, _RESMGR_FLAG_SELF, _RESMGR_DETACH_ALL, _FTYPE_ANY };
inline dispatch_t* dispatch_create() { return NULL; }
inline int dispatch_destroy(dispatch_t*) { return 0; }
inline dispatch_context_t* dispatch_context_alloc(dispatch_t*) { return NULL; }
inline void dispatch_context_free(dispatch_context_t*) {}
inline dispatch_context_t* dispatch_block(dispatch_context_t*) { return NULL; }
inline int dispatch_handler(dispatch_context_t*) { return 0; }
inline int dispatch_timeout(dispatch_t*, struct timespec*) { return 0; }
inline int resmgr_attach(dispatch_t*, resmgr_attr_t*, const char*, int, int, resmgr_connect_funcs_t*, resmgr_io_funcs_t*, iofunc_attr_t*) { return -1; }
inline int resmgr_detach(dispatch_t*, int, int) { return 0; }
inline void iofunc_func_init(int, resmgr_connect_funcs_t*, int, resmgr_io_funcs_t*) {}
inline void iofunc_attr_init(iofunc_attr_t*, unsigned, void*, void*) {}
#endif
