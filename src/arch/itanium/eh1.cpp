#include "../../leb128.hpp"
#include "eh.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <cxxabi.h>
#include <string_view>
#include <type_traits>
#include <unwind.h>

extern "C" {

extern std::byte const __eh_frame_hdr[];
extern std::byte const __eh_frame_hdr_end[];

uint64_t _Unwind_GetLanguageSpecificData(struct _Unwind_Context* context) noexcept {
    return reinterpret_cast<uintptr_t>(context->lsda);
}

uintptr_t _Unwind_GetCFA(struct _Unwind_Context* context) noexcept {
    return context->cfa;
}

uint64_t _Unwind_GetGR(struct _Unwind_Context* context, int index) noexcept {
    return context->regs[index];
}
void _Unwind_SetGR(struct _Unwind_Context* context, int index, uint64_t new_value) noexcept {
    context->regs[index] = new_value;
}

uint64_t _Unwind_GetIP(struct _Unwind_Context* context) noexcept {
    return context->regs[16];
}
void _Unwind_SetIP(struct _Unwind_Context* context, uint64_t new_value) noexcept {
    context->regs[16] = new_value;
}

void _Unwind_DeleteException(struct _Unwind_Exception* exception_object) noexcept {
    if (exception_object->exception_cleanup)
        exception_object->exception_cleanup(_URC_FOREIGN_EXCEPTION_CAUGHT, exception_object);
}

uintptr_t _Unwind_GetRegionStart(struct _Unwind_Context* context) noexcept {
    return context->region_start;
}
}

using std::byte;

// TODO should we also restore r11
[[gnu::naked, clang::nouwtable, noreturn, gnu::noinline]] static void
install_context(_Unwind_Context const* ctx) noexcept {
    asm volatile(R"(
        mov %rdi, %rsp
        mov 0*8(%rsp), %rax
        mov 1*8(%rsp), %rdx
        mov 2*8(%rsp), %rcx
        mov 3*8(%rsp), %rbx
        mov 4*8(%rsp), %rsi
        mov 5*8(%rsp), %rdi
        mov 6*8(%rsp), %rbp
        mov 8*8(%rsp), %r8
        mov 9*8(%rsp), %r9
        mov 10*8(%rsp), %r10
        mov 12*8(%rsp), %r12
        mov 13*8(%rsp), %r13
        mov 14*8(%rsp), %r14
        mov 15*8(%rsp), %r15

        mov 16*8(%rsp), %r11
        mov 7*8(%rsp), %rsp
        jmp *%r11
    )");
}

struct hdr_entry {
    uint32_t initial_loc;
    uint32_t fde_addr;
};

struct CIE_Info {
    byte const* cie_ptr              = nullptr;
    uint64_t code_align_factor       = 1;
    int64_t data_align_factor        = -8;
    uint64_t return_address_reg      = 16;          // DWARF register 16 is RIP on x86-64
    byte fde_ptr_encoding            = byte(0x00);  // DW_EH_PE_absptr default
    byte lsda_encoding               = byte(0xFF);  // DW_EH_PE_omit default
    uintptr_t personality_fn         = 0;
    byte const* initial_instructions = nullptr;
    byte const* instructions_end     = nullptr;
    char const* augmentation         = nullptr;
};

struct FDE_Info {
    uintptr_t initial_location   = 0;
    uintptr_t address_range      = 0;
    uintptr_t lsda               = 0;
    byte const* instructions     = nullptr;
    byte const* instructions_end = nullptr;
    CIE_Info cie;
};

bool parse_cie(byte const* cie_ptr, CIE_Info& out_cie) noexcept {
    byte const* p   = cie_ptr;
    out_cie.cie_ptr = cie_ptr;

    // 1. Length
    uint32_t length;
    std::memcpy(&length, p, 4);
    p += 4;

    byte const* end = nullptr;
    if (length == 0xFFFFFFFF) {
        // Extended 64-bit DWARF length
        uint64_t len64;
        std::memcpy(&len64, p, 8);
        p   += 8;
        end  = p + len64;
    } else {
        end = p + length;
    }

    // 2. CIE ID (in .eh_frame, 0 means CIE; in .debug_frame, 0xFFFFFFFF means CIE)
    uint32_t cie_id;
    std::memcpy(&cie_id, p, 4);
    p += 4;
    if (cie_id != 0) return false;  // Not a CIE

    // 3. Version (usually 1 or 3)
    uint8_t version = std::to_integer<uint8_t>(*p++);
    if (version != 1) return false;

    // 4. Augmentation String (null-terminated ASCII)
    auto aug_str          = std::string_view(reinterpret_cast<char const*>(p));
    out_cie.augmentation  = aug_str.data();
    p                    += aug_str.size() + 1;

    // 5. Code alignment factor & Data alignment factor
    out_cie.code_align_factor = read_uleb128(p);
    out_cie.data_align_factor = read_sleb128(p);

    // 6. Return Address Register
    if (version == 1) {
        out_cie.return_address_reg = std::to_integer<uint8_t>(*p++);
    } else {
        out_cie.return_address_reg = read_uleb128(p);
    }

    // 7. Parse Augmentation Data (if starting with 'z')
    if (aug_str[0] == 'z') {
        aug_str.remove_prefix(1);
        uint64_t aug_len    = read_uleb128(p);
        byte const* aug_end = p + aug_len;

        for (char ch: aug_str) {
            switch (ch) {
            case 'L':  // LSDA encoding byte
                out_cie.lsda_encoding = *p++;
                break;
            case 'R':  // FDE pointer encoding byte
                out_cie.fde_ptr_encoding = *p++;
                break;
            case 'P': {  // Personality routine
                byte pers_encoding = *p++;
                out_cie.personality_fn =
                    *read_encoded_pointer(p, pers_encoding, reinterpret_cast<uintptr_t>(p));
                break;
            }
            default:
                // Unknown augmentation character; jump past remaining augmentation data
                goto end;
            }
            continue;
        end:
            p = aug_end;
            break;
        }
    }

    // 8. Remainder of CIE contains initial CFI instructions
    out_cie.initial_instructions = p;
    out_cie.instructions_end     = end;
    return true;
}

bool parse_fde(byte const* fde_ptr, FDE_Info& out_fde) noexcept {
    byte const* p = fde_ptr;

    // 1. Length
    uint32_t length;
    std::memcpy(&length, p, 4);
    p += 4;

    byte const* end = nullptr;
    if (length == 0xFFFFFFFF) {
        uint64_t len64;
        std::memcpy(&len64, p, 8);
        p   += 8;
        end  = p + len64;
    } else {
        end = p + length;
    }

    // 2. CIE Pointer (in .eh_frame this is a backward offset from this field)
    byte const* cie_field_addr = p;
    uint32_t cie_offset;
    std::memcpy(&cie_offset, p, 4);
    p += 4;

    byte const* resolved_cie_ptr = cie_field_addr - cie_offset;
    if (!parse_cie(resolved_cie_ptr, out_fde.cie)) { return false; }

    // 3. Initial Location and Address Range
    // Address range format masks off relative/indirect bits; only lower 4 bits (data format) apply
    byte range_enc = byte(std::to_integer<uint8_t>(out_fde.cie.fde_ptr_encoding) & 0x0F);

    out_fde.initial_location =
        *read_encoded_pointer(p, out_fde.cie.fde_ptr_encoding, reinterpret_cast<uintptr_t>(p));
    out_fde.address_range = *read_encoded_pointer(p, range_enc, 0);

    // 4. Augmentation Data
    // Look at parent CIE's augmentation: if it begins with 'z', FDE has augmentation data
    // std::string_view aug_str(out_fde.cie.augmentation);

    if (std::to_integer<uint8_t>(out_fde.cie.lsda_encoding) != 0xFF) {
        // Read ULEB128 augmentation length
        uint64_t aug_len    = read_uleb128(p);
        byte const* aug_end = p + aug_len;

        // If 'L' was present in CIE, LSDA pointer is stored here
        out_fde.lsda =
            *read_encoded_pointer(p, out_fde.cie.lsda_encoding, reinterpret_cast<uintptr_t>(p));
        p = aug_end;
    }

    // 5. Instruction Bytecode
    out_fde.instructions     = p;
    out_fde.instructions_end = end;
    return true;
}

enum class RegRuleType : uint64_t {
    SAME_VALUE,
    UNDEFINED,
    OFFSET,      // Value stored at CFA + offset
    VAL_OFFSET,  // Value IS CFA + offset
    REGISTER     // Value is in another register
};

struct RegRule {
    RegRuleType type = RegRuleType::SAME_VALUE;
    int64_t offset   = 0;
};

struct frame_rules {
    RegRule regs[17]   = {};  // 0-15 GPRs, 16 RIP
    int64_t cfa_offset = 0;
    uint8_t cfa_reg    = 7;  // Default: RSP (DWARF reg 7 on x86-64)
};

static bool execute_dwarf(
    byte const*& p, byte const* end, frame_rules* rules, FDE_Info const& fde, uintptr_t& curr_pc,
    uintptr_t target_pc, frame_rules const* initial_rules = nullptr
) noexcept {
    frame_rules stack[8];
    size_t stack_depth = 0;

    using enum RegRuleType;

    // TODO bounds checks?

    while (p < end && curr_pc <= target_pc) {
        uint8_t op = std::to_integer<uint8_t>(*p++);

        switch ((op >> 6) & 3) {  // NOLINT
        case 1: {
            uint8_t delta = op & 0x3f;
            curr_pc       = curr_pc + delta * fde.cie.code_align_factor;
            break;
        }
        case 2: {
            auto reg         = op & 0x3f;
            intptr_t off     = read_uleb128(p);
            rules->regs[reg] = {.type = OFFSET, .offset = off * fde.cie.data_align_factor};
            break;
        }
        case 3: {
            auto reg = op & 0x3f;
            if (initial_rules) rules->regs[reg] = initial_rules->regs[reg];
            break;
        }
        case 0:
            switch (op) {
            case 0: break;
            case 1: {
                auto tgt = read_encoded_pointer(p, fde.cie.fde_ptr_encoding);
                curr_pc  = *tgt;
                break;
            }
            case 2: curr_pc += uint8_t(*p++) * fde.cie.code_align_factor; break;
            case 3: {
                uint16_t val;
                std::memcpy(&val, p, 2);
                p       += 2;
                curr_pc += val * fde.cie.code_align_factor;
                break;
            }
            case 4: {
                uint32_t val;
                std::memcpy(&val, p, 4);
                p       += 4;
                curr_pc += val * fde.cie.code_align_factor;
                break;
            }
            case 5: {
                auto reg         = read_uleb128(p);
                auto off         = read_uleb128(p);
                rules->regs[reg] = {
                    .type = OFFSET, .offset = static_cast<intptr_t>(off * fde.cie.data_align_factor)
                };
                break;
            }
            case 6: {
                auto reg = read_uleb128(p);
                if (initial_rules) rules->regs[reg] = initial_rules->regs[reg];
                break;
            }
            case 7: {
                auto reg              = read_uleb128(p);
                rules->regs[reg].type = UNDEFINED;
                break;
            }
            case 8: {
                auto reg         = read_uleb128(p);
                rules->regs[reg] = {.type = SAME_VALUE};
                break;
            }
            case 9: {
                auto reg1         = read_uleb128(p);
                auto reg2         = read_uleb128(p);
                rules->regs[reg1] = {.type = REGISTER, .offset = intptr_t(reg2)};
                break;
            }
            case 0xa: stack[stack_depth++] = *rules; break;
            case 0xb: *rules = stack[--stack_depth]; break;
            case 0xc:
                rules->cfa_reg    = read_uleb128(p);
                rules->cfa_offset = read_uleb128(p);
                break;
            case 0xd: rules->cfa_reg = read_uleb128(p); break;
            case 0xe: rules->cfa_offset = read_uleb128(p); break;
            case 0xf: assert(false);
            case 0x10: assert(false);  // TODO expressions
            case 0x11: {
                auto reg         = read_uleb128(p);
                rules->regs[reg] = {
                    .type = OFFSET, .offset = read_sleb128(p) * fde.cie.data_align_factor
                };
                break;
            }
            case 0x12:
                rules->cfa_reg    = read_uleb128(p);
                rules->cfa_offset = read_sleb128(p) * fde.cie.data_align_factor;
                break;
            case 0x13: rules->cfa_offset = read_sleb128(p) * fde.cie.data_align_factor; break;
            case 0x14: {
                auto reg         = read_uleb128(p);
                rules->regs[reg] = {
                    .type   = VAL_OFFSET,
                    .offset = (intptr_t)read_uleb128(p) * fde.cie.data_align_factor
                };
                break;
            }
            case 0x15: {
                auto reg         = read_uleb128(p);
                rules->regs[reg] = {
                    .type = VAL_OFFSET, .offset = read_sleb128(p) * fde.cie.data_align_factor
                };
                break;
            }
            case 0x16: assert(false);
            default: return false;
            }
            break;
        }
    }
    return true;
}

static void apply_rules(frame_rules const& rules, _Unwind_Context& ctx) noexcept {
    std::array<uint64_t, 17> next;
    next[__builtin_dwarf_sp_column()] = ctx.cfa;

    using enum RegRuleType;
#pragma clang loop unroll(disable)
    for (size_t r = 0; r < 17; ++r) {
        if (r == __builtin_dwarf_sp_column()) continue;
        switch (rules.regs[r].type) {
        case SAME_VALUE: next[r] = ctx.regs[r]; break;
        case OFFSET:
            next[r] = *reinterpret_cast<uintptr_t const*>(ctx.cfa + rules.regs[r].offset);
            break;
        case VAL_OFFSET: next[r] = ctx.cfa + rules.regs[r].offset; break;
        case REGISTER: next[r] = ctx.regs[rules.regs[r].offset]; break;
        case UNDEFINED: next[r] = 0; break;
        }
    }
    ctx.regs = next;
}

// TODO implement some sort of caching, static or in unwind_context
static byte const* find_fde(uintptr_t target_ip) noexcept {
    bool has_hdr = +__eh_frame_hdr != +__eh_frame_hdr_end && __eh_frame_hdr[0] == std::byte(1);
    if (!has_hdr) return {};

    byte frame_ptr_enc = __eh_frame_hdr[1];
    byte fde_enc       = __eh_frame_hdr[2];
    byte table_enc     = __eh_frame_hdr[3];
    if (table_enc == byte(0xff)) has_hdr = false;
    if (!has_hdr) return {};  // TODO fall back to .eh_frame

    uintptr_t const datarel_base  = reinterpret_cast<uintptr_t>(__eh_frame_hdr);
    byte const* cur_ptr           = __eh_frame_hdr;
    cur_ptr                      += 4;
    [[maybe_unused]] byte const* eh_frame_ptr =
        reinterpret_cast<byte const*>(*read_encoded_pointer(cur_ptr, frame_ptr_enc, datarel_base));
    uint32_t fde_count = *read_encoded_pointer(cur_ptr, fde_enc, datarel_base);

    auto const* table = reinterpret_cast<hdr_entry const*>(cur_ptr);
    hdr_entry const* tgt =
        std::ranges::upper_bound(table, table + fde_count, target_ip, {}, [&](hdr_entry const& e) {
            auto p = (byte const*)&e.initial_loc;
            return *read_encoded_pointer(p, table_enc, datarel_base);
        });

    if (tgt <= table) return {};
    tgt -= 1;

    byte const* fde = reinterpret_cast<byte const*>(&tgt->fde_addr);
    return reinterpret_cast<byte const*>(*read_encoded_pointer(fde, table_enc, datarel_base));
}

// 1 -> phase1
// 2 -> phase2
// 3 -> forced unwind
template<int Phase>
[[clang::nouwtable, gnu::used]] static _Unwind_Reason_Code
unwind_phase(_Unwind_Exception* exception_object, _Unwind_Context* ctx) noexcept {
    static_assert(Phase == 1 || Phase == 2 || Phase == 3);
    std::conditional_t<Phase == 1, _Unwind_Context, std::__empty> saved_ctx;
    constexpr auto fatal_error = Phase == 1 ? _URC_FATAL_PHASE1_ERROR : _URC_FATAL_PHASE2_ERROR;
    if constexpr (Phase == 1) {
        exception_object->private_1 = 0;
        exception_object->private_2 = 0;
        saved_ctx                   = *ctx;
    }

    while (ctx->regs[16] != 0) {
        uintptr_t const target_ip = ctx->regs[16];
        auto fde                  = find_fde(target_ip - 1);

        FDE_Info info;
        if (!parse_fde(fde, info)) return fatal_error;

        if (target_ip - 1 < info.initial_location
            || target_ip - 1 >= (info.initial_location + info.address_range))
            return fatal_error;

        frame_rules rules;
        uintptr_t dummy_pc = 0;

        if (!execute_dwarf(
                info.cie.initial_instructions, info.cie.instructions_end, &rules, info, dummy_pc,
                UINTPTR_MAX
            ))
            return fatal_error;

        frame_rules const init_rules = rules;
        uintptr_t cur_pc             = info.initial_location;
        if (!execute_dwarf(
                info.instructions, info.instructions_end, &rules, info, cur_pc, target_ip - 1,
                &init_rules
            ))
            return fatal_error;

        ctx->cfa          = ctx->regs[rules.cfa_reg] + rules.cfa_offset;
        ctx->lsda         = reinterpret_cast<byte const*>(info.lsda);
        ctx->region_start = info.initial_location;

        if constexpr (Phase == 3) {
            // Execute stop fn
            auto stop_fn = reinterpret_cast<_Unwind_Stop_Fn>(exception_object->private_2);
            if (stop_fn == 0) return _URC_FATAL_PHASE2_ERROR;
            auto ret = stop_fn(
                1, _UA_FORCE_UNWIND | _UA_CLEANUP_PHASE, exception_object->exception_class,
                exception_object, ctx, reinterpret_cast<void*>(exception_object->private_1)
            );

            if (ret != _URC_NO_REASON) return _URC_FATAL_PHASE2_ERROR;
        }

        if (info.cie.personality_fn) {
            auto ua_phase = Phase == 1 ? _UA_SEARCH_PHASE : _UA_CLEANUP_PHASE;
            if (Phase == 2 && ctx->cfa == exception_object->private_1)
                ua_phase |= _UA_HANDLER_FRAME;
            else if constexpr (Phase == 3)
                ua_phase |= _UA_FORCE_UNWIND;

            auto personality = reinterpret_cast<__personality_routine>(info.cie.personality_fn);
            auto ret =
                personality(1, ua_phase, exception_object->exception_class, exception_object, ctx);

            if constexpr (Phase == 1) {
                if (ret == _URC_HANDLER_FOUND) {
                    // Store target frame
                    exception_object->private_1 = ctx->cfa;
                    *ctx                        = saved_ctx;
                    [[clang::musttail]] return unwind_phase<2>(exception_object, ctx);
                }
                if (ret != _URC_CONTINUE_UNWIND) return _URC_FATAL_PHASE1_ERROR;
            } else {
                if (ret == _URC_INSTALL_CONTEXT) {
                    // ctx->regs[__builtin_dwarf_sp_column()] = ctx->cfa;
                    install_context(ctx);
                } else if (ret != _URC_CONTINUE_UNWIND)
                    return _URC_FATAL_PHASE2_ERROR;
            }
        }

        apply_rules(rules, *ctx);
    }
    if constexpr (Phase == 1 || Phase == 2) {
        return Phase == 1 ? _URC_END_OF_STACK : _URC_FATAL_PHASE2_ERROR;
    } else {
        auto stop = reinterpret_cast<_Unwind_Stop_Fn>(exception_object->private_2);
        ctx->regs[__builtin_dwarf_sp_column()] = 0;
        ctx->cfa                               = 0;
        stop(
            1, _UA_CLEANUP_PHASE | _UA_FORCE_UNWIND, exception_object->exception_class,
            exception_object, ctx, reinterpret_cast<void*>(exception_object->private_1)
        );
        return _URC_FATAL_PHASE2_ERROR;
    }
}

static constexpr std::string_view __capture_asm = R"(
        sub %[size], %%rsp
        mov %%rax, (%%rsp) # ctx->regs[0]  (RAX)

        # Callers return address
        mov %c[size](%%rsp), %%rax
        mov %%rax, 16*8(%%rsp)

        # Caller's rsp = rsp + size + 8
        lea (%c[size] + 8)(%%rsp), %%rax
        mov %%rax, 7*8(%%rsp)

        mov %%rbx, 3*8(%%rsp)           # ctx->regs[3]  (RBX)
        mov %%rbp, 6*8(%%rsp)           # ctx->regs[6]  (RBP)
        mov %%r12, 12*8(%%rsp)          # ctx->regs[12] (R12)
        mov %%r13, 13*8(%%rsp)          # ctx->regs[13] (R13)
        mov %%r14, 14*8(%%rsp)          # ctx->regs[14] (R14)
        mov %%r15, 15*8(%%rsp)          # ctx->regs[15] (R15)

        mov %%rdx, 1*8(%%rsp)           # ctx->regs[1]  (RDX)
        mov %%rcx, 2*8(%%rsp)           # ctx->regs[2]  (RCX)
        mov %%rsi, 4*8(%%rsp)           # ctx->regs[4]  (RSI)
        mov %%rdi, 5*8(%%rsp)           # ctx->regs[5]  (RDI = exception_object)
        mov %%r8,  8*8(%%rsp)           # ctx->regs[8]  (R8)
        mov %%r9,  9*8(%%rsp)           # ctx->regs[9]  (R9)
        mov %%r10, 10*8(%%rsp)          # ctx->regs[10] (R10)
        mov %%r11, 11*8(%%rsp)          # ctx->regs[11] (R11)
    )";
// mov %%rsp, %%rsi
// call %P[next]
// add %[size], %%rsp

static_assert(alignof(_Unwind_Context) == 16);

template _Unwind_Reason_Code unwind_phase<1>(_Unwind_Exception*, _Unwind_Context*) noexcept;
template _Unwind_Reason_Code unwind_phase<2>(_Unwind_Exception*, _Unwind_Context*) noexcept;

[[gnu::naked, clang::nouwtable, gnu::noinline]] _Unwind_Reason_Code
_Unwind_RaiseException(struct _Unwind_Exception* exception_object) {
    asm((__capture_asm) : : [size] "i"(sizeof(_Unwind_Context) + 8) : "memory");
    asm(R"(
        mov %%rsp, %%rsi
        call %P[next]
        add %[size], %%rsp
        ret
    )" ::[size] "i"(sizeof(_Unwind_Context) + 8),
        [next] "Ws"(&unwind_phase<1>));
}

[[gnu::naked, clang::nouwtable, noreturn, gnu::noinline]] void
_Unwind_Resume(struct _Unwind_Exception* exception_object) {
    asm((__capture_asm) : : [size] "i"(sizeof(_Unwind_Context) + 8) : "memory");
    asm(R"(
        mov %%rsp, %%rsi
        cmpq $0, %c[priv2](%%rdi)
        jne 1f
        call %P[phase2]
        jmp 2f

    1:
        call %P[forced]
    2:
        add %[size], %%rsp
        jmp %P[abort]
    )"
        :
        : [size] "i"(sizeof(_Unwind_Context) + 8), [phase2] "Ws"(&unwind_phase<2>),
          [abort] "Ws"(&std::abort), [forced] "Ws"(&unwind_phase<3>),
          [priv2] "i"(offsetof(_Unwind_Exception, private_2)));
}

[[gnu::naked, clang::nouwtable, gnu::noinline]] _Unwind_Reason_Code _Unwind_ForcedUnwind(
    _Unwind_Exception* exception_object, _Unwind_Stop_Fn stop, void* stop_parameter
) {
    asm((__capture_asm) : : [size] "i"(sizeof(_Unwind_Context) + 8) : "memory");
    asm(R"(
        mov %%rdx, %c[priv1](%%rdi)
        mov %%rsi, %c[priv2](%%rdi)
        mov %%rsp, %%rsi

        call %P[next]
        add %[size], %%rsp
        ret
    )" ::[size] "i"(sizeof(_Unwind_Context) + 8),
        [next] "Ws"(&unwind_phase<3>), [priv1] "i"(offsetof(_Unwind_Exception, private_1)),
        [priv2] "i"(offsetof(_Unwind_Exception, private_2)));
}

[[gnu::nothrow]] bool __Unwind_Is_Forced(_Unwind_Exception const* exc) noexcept {
    return exc->private_2 != 0;
}
