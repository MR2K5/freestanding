#include <atomic>
#include <cstdlib>
#include <cxxabi.h>
#include <debugging>

namespace std {

bool is_debugger_present() noexcept {
    return false;
}

}  // namespace std

extern "C" [[gnu::weak]] void _Exit(int) noexcept {
    while (1);
}

