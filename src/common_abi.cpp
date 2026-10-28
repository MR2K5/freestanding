#include <cxxabi.h>
#include <exception>

namespace __cxxabiv1 {

void __cxa_pure_virtual() noexcept {
    std::terminate();
}
void __cxa_deleted_virtual() noexcept {
    std::terminate();
}

}  // namespace __cxxabiv1
