#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef __arm__

typedef enum {
    _URC_NO_REASON                = 0,
    _URC_FOREIGN_EXCEPTION_CAUGHT = 1,
    _URC_FATAL_PHASE2_ERROR       = 2,
    _URC_FATAL_PHASE1_ERROR       = 3,
    _URC_NORMAL_STOP              = 4,
    _URC_END_OF_STACK             = 5,
    _URC_HANDLER_FOUND            = 6,
    _URC_INSTALL_CONTEXT          = 7,
    _URC_CONTINUE_UNWIND          = 8
} _Unwind_Reason_Code;

typedef void (*_Unwind_Exception_Cleanup_Fn)(
    _Unwind_Reason_Code reason, struct _Unwind_Exception* exc
);

struct _Unwind_Exception {
    uint64_t exception_class;
    _Unwind_Exception_Cleanup_Fn exception_cleanup;
    uint64_t private_1; // Holds cached cfa, or stop_param in forced unwind
    uint64_t private_2; // stop_fn in forced unwind, 0 normally
};

typedef int _Unwind_Action;
static _Unwind_Action const _UA_SEARCH_PHASE  = 1;
static _Unwind_Action const _UA_CLEANUP_PHASE = 2;
static _Unwind_Action const _UA_HANDLER_FRAME = 4;
static _Unwind_Action const _UA_FORCE_UNWIND  = 8;

struct _Unwind_Context;

_Unwind_Reason_Code _Unwind_RaiseException(struct _Unwind_Exception* exception_object);

typedef _Unwind_Reason_Code (*_Unwind_Stop_Fn)(
    int version, _Unwind_Action actions, uint64_t exceptionClass,
    struct _Unwind_Exception* exceptionObject, struct _Unwind_Context* context, void* stop_parameter
);

_Unwind_Reason_Code _Unwind_ForcedUnwind(
    struct _Unwind_Exception* exception_object, _Unwind_Stop_Fn stop, void* stop_parameter
);

[[noreturn]] void _Unwind_Resume(struct _Unwind_Exception* exception_object);

[[gnu::nothrow]] void _Unwind_DeleteException(struct _Unwind_Exception* exception_object);

[[gnu::nothrow]] uint64_t _Unwind_GetGR(struct _Unwind_Context* context, int index);
[[gnu::nothrow]] void _Unwind_SetGR(struct _Unwind_Context* context, int index, uint64_t new_value);

[[gnu::nothrow]] uint64_t _Unwind_GetIP(struct _Unwind_Context* context);
[[gnu::nothrow]] void _Unwind_SetIP(struct _Unwind_Context* context, uint64_t new_value);

[[gnu::nothrow]] uintptr_t _Unwind_GetLanguageSpecificData(struct _Unwind_Context* context);
[[gnu::nothrow]] uint64_t _Unwind_GetRegionStart(struct _Unwind_Context* context);
[[gnu::nothrow]] uintptr_t _Unwind_GetCFA(struct _Unwind_Context* context);

[[gnu::nothrow]] bool __Unwind_Is_Forced(_Unwind_Exception const* exc);

typedef _Unwind_Reason_Code (*__personality_routine)(
    int version, _Unwind_Action actions, uint64_t exceptionClass,
    struct _Unwind_Exception* exceptionObject, struct _Unwind_Context* context
);

#else

typedef enum {
    _URC_OK                       = 0, /* operation completed successfully */
    _URC_FOREIGN_EXCEPTION_CAUGHT = 1,
    _URC_HANDLER_FOUND            = 6,
    _URC_INSTALL_CONTEXT          = 7,
    _URC_CONTINUE_UNWIND          = 8,
    _URC_FAILURE                  = 9 /* unspecified failure of some kind */
} _Unwind_Reason_Code;

typedef uint32_t _Unwind_State;

static _Unwind_State const _US_VIRTUAL_UNWIND_FRAME  = 0;
static _Unwind_State const _US_UNWIND_FRAME_STARTING = 1;
static _Unwind_State const _US_UNWIND_FRAME_RESUME   = 2;

typedef struct _Unwind_Control_Block _Unwind_Control_Block;
typedef struct _Unwind_Context _Unwind_Context;
typedef uint32_t _Unwind_EHT_Header;

typedef struct _Unwind_Control_Block {
    char exception_class[8];
    void (*exception_cleanup)(_Unwind_Reason_Code, _Unwind_Control_Block*);

    /* Unwinder cache, private fields for the unwinder's use */
    struct {
        uint32_t reserved1;  /* init reserved1 to 0, then don't touch. We cache the pr when
                                installing a ctx and read it after resume */
        uint32_t reserved2;  /* Stores VRS[15] (pc) in phase 2 */
        uint32_t reserved3;  // Used for catching foreign exceptions in c++
        uint32_t reserved4;  // next_cleanup pointer
        uint32_t reserved5;
    } unwinder_cache;

    /* Propagation barrier cache (valid after phase 1): */
    struct {
        uint32_t sp;
        uint32_t bitpattern[5];
    } barrier_cache;

    /* Cleanup cache (preserved over cleanup): */
    struct {
        uint32_t bitpattern[4];
    } cleanup_cache;

    /* Pr cache (for pr's benefit): */
    struct {
        uint32_t fnstart;         /* function start address */
        _Unwind_EHT_Header* ehtp; /* pointer to EHT entry header word */
        uint32_t additional;      /* additional data */
        uint32_t reserved1;
    } pr_cache;
    long long int : 0; /* Force alignment of next item to 8-byte boundary */
} _Unwind_Control_Block;

/* Unwinding functions */
[[gnu::nothrow]] _Unwind_Reason_Code _Unwind_RaiseException(_Unwind_Control_Block* ucbp);
[[noreturn]] void _Unwind_Resume(_Unwind_Control_Block* ucbp);
void _Unwind_Complete(_Unwind_Control_Block* ucbp);
void _Unwind_DeleteException(_Unwind_Control_Block* ucbp);

typedef enum {
    _UVRSC_CORE   = 0, /* integer register */
    _UVRSC_VFP    = 1, /* vfp */
    _UVRSC_WMMXD  = 3, /* Intel WMMX data register */
    _UVRSC_WMMXC  = 4, /* Intel WMMX control register */
    _UVRSC_PSEUDO = 5  /* Special purpose pseudo register */
} _Unwind_VRS_RegClass;

typedef enum {
    _UVRSD_UINT32 = 0,
    _UVRSD_VFPX   = 1,
    _UVRSD_UINT64 = 3,
    _UVRSD_FLOAT  = 4,
    _UVRSD_DOUBLE = 5
} _Unwind_VRS_DataRepresentation;

typedef enum { _UVRSR_OK = 0, _UVRSR_NOT_IMPLEMENTED = 1, _UVRSR_FAILED = 2 } _Unwind_VRS_Result;

_Unwind_VRS_Result _Unwind_VRS_Set(
    _Unwind_Context* context, _Unwind_VRS_RegClass regclass, uint32_t regno,
    _Unwind_VRS_DataRepresentation representation, void* valuep
);

_Unwind_VRS_Result _Unwind_VRS_Get(
    _Unwind_Context* context, _Unwind_VRS_RegClass regclass, uint32_t regno,
    _Unwind_VRS_DataRepresentation representation, void* valuep
);

_Unwind_VRS_Result _Unwind_VRS_Pop(
    _Unwind_Context* context, _Unwind_VRS_RegClass regclass, uint32_t discriminator,
    _Unwind_VRS_DataRepresentation representation
);

typedef _Unwind_Reason_Code (*PersonalityRoutine)(
    _Unwind_State, _Unwind_Control_Block*, _Unwind_Context*
);

extern "C" {
_Unwind_Reason_Code __aeabi_unwind_cpp_pr0(
    _Unwind_State state, _Unwind_Control_Block* ucbp, _Unwind_Context* context
) noexcept;
_Unwind_Reason_Code __aeabi_unwind_cpp_pr1(
    _Unwind_State state, _Unwind_Control_Block* ucbp, _Unwind_Context* context
) noexcept;
_Unwind_Reason_Code __aeabi_unwind_cpp_pr2(
    _Unwind_State state, _Unwind_Control_Block* ucbp, _Unwind_Context* context
) noexcept;
}

#endif

#ifdef __cplusplus
}
#endif
