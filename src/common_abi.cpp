#include "platform.hpp"
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cxxabi.h>
#include <exception>
#include <typeinfo>

namespace __cxxabiv1 {

void __cxa_pure_virtual() noexcept {
    std::terminate();
}
void __cxa_deleted_virtual() noexcept {
    std::terminate();
}

void __cxa_bad_cast() {
    _THROW(std::bad_cast());
}

void __cxa_bad_typeid() {
    _THROW(std::bad_typeid());
}

}  // namespace __cxxabiv1

extern "C" [[noreturn]] void __stack_chk_fail() noexcept {
    __debug_print("***Stack smashing detected***: aborting...");
    std::abort();
}

// For ubsan-minimal-runtime
extern "C" intptr_t write(int fd, void const* buf, size_t count) {
    assert(fd == 2);
    std::__debug_print_n((char const*)buf, count);
    return count;
}
