// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Calls of the unit's own /lib/libdce.so.1 and /lib/libmemmgr.so.1 (TI IVA-HD H.264 decoder). The unit ships no
// headers. Offsets and values were read from BMW's caller, libNmeVideoDCE.so of NBTevo_D15252I, which uses these
// block sizes: params 148, dynamic params 80, status 596, in args 16, out args 688, buffer descriptor 324.
#ifndef DCE_ABI_H
#define DCE_ABI_H
#include <stddef.h>
#include <stdint.h>

typedef struct {               // IH264VDEC_Params
    int32_t size, maxHeight, maxWidth, maxFrameRate, maxBitRate, dataEndianness, forceChromaFormat, operatingMode;
    int32_t displayDelay, inputDataMode, outputDataMode, numInputDataUnits, numOutputDataUnits, errorInfoMode;
    int32_t displayBufsMode, metadataType[3];
    int32_t maxNumRefFrames, pConstantMemory, bitStreamFormat, errConcealmentMode, temporalDirModePred;
    int32_t svc[4], presetLevelIdc, presetProfileIdc, detectCabacAlignErr, rest[7];
} DceParams;

typedef struct { int32_t size, decodeHeader, displayWidth, frameSkipMode, newFrameFlag, rest[15]; } DceDynParams;
typedef struct { int32_t size, extendedError, rest[147]; } DceStatus;

typedef struct {               // XDM2_SingleBufDesc; buf is a physical address
    uint32_t buf;
    int16_t memType, usageMode;
    int32_t bytes, unused, accessMask;   // tiled memory: width, height
} DceBuf;
typedef struct { int32_t numBufs; DceBuf descs[16]; } DceBufDesc;

typedef struct { int32_t size, numBytes, inputID, rest; } DceInArgs;
typedef struct {
    int32_t size, extendedError, bytesConsumed, outputID[20], displayBufs[63], freeBufID[20], outBufsInUseFlag;
    int32_t rest[65];
} DceOutArgs;

typedef struct {               // MemAllocBlock; format 4 = page mode (1D)
    int32_t pixelFormat;
    uint32_t len, stride;
    void* ptr;
    uint32_t reserved;
} MemBlock;

#define DCE_ASSERT(name, cond) typedef char dce_assert_##name[(cond) ? 1 : -1]
DCE_ASSERT(params, sizeof(DceParams) == 148);
DCE_ASSERT(delay, offsetof(DceParams, displayDelay) == 32);
DCE_ASSERT(bufsmode, offsetof(DceParams, displayBufsMode) == 56);
DCE_ASSERT(refs, offsetof(DceParams, maxNumRefFrames) == 72);
DCE_ASSERT(conceal, offsetof(DceParams, errConcealmentMode) == 84);
DCE_ASSERT(level, offsetof(DceParams, presetLevelIdc) == 108);
DCE_ASSERT(cabac, offsetof(DceParams, detectCabacAlignErr) == 116);
DCE_ASSERT(dyn, sizeof(DceDynParams) == 80);
DCE_ASSERT(status, sizeof(DceStatus) == 596);
DCE_ASSERT(buf, sizeof(DceBuf) == 20);
DCE_ASSERT(desc, sizeof(DceBufDesc) == 324);
DCE_ASSERT(inargs, sizeof(DceInArgs) == 16);
DCE_ASSERT(outargs, sizeof(DceOutArgs) == 688);
DCE_ASSERT(freebuf, offsetof(DceOutArgs, freeBufID) == 344);

enum { XDM_SETPARAMS = 1, XDM_FLUSH = 4 };
#define XDM_IS_FATAL(e) (((e) >> 15) & 1)

#ifdef __cplusplus
extern "C" {
#endif
void* Engine_open(const char* name, void* attrs, int32_t* err);
void Engine_close(void* engine);
void* VIDDEC3_create(void* engine, const char* codec, DceParams*);
int32_t VIDDEC3_control(void* codec, int32_t cmd, DceDynParams*, DceStatus*);
int32_t VIDDEC3_process(void* codec, DceBufDesc* in, DceBufDesc* out, DceInArgs*, DceOutArgs*);
void VIDDEC3_delete(void* codec);
void* dce_alloc(int size);
void dce_free(void*);
void* MemMgr_Alloc(MemBlock*, int count);
int MemMgr_Free(void*);
uint32_t TilerMem_VirtToPhys(void*);
int MemMgr_IsMapped(void*);
#ifdef __cplusplus
}
#endif
#endif
