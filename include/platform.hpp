#pragma once

#include <cstdlib>
#include <debugging>

extern "C" {

[[gnu::weak]] void std::_Exit(int) noexcept;

void std::__debug_print(char const* s) noexcept;

}

bool std::is_debugger_present() noexcept;