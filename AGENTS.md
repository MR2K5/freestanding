# Freestanding C++ STL - Agent Instructions

## Build System & Architecture

- **Build Tool**: Meson (`meson setup`, `ninja` or `ninja-build`)
- **Target Architectures**: x64, ARMv7, AVR (cross-compilation via separate build directories)
- **Source Layout**: Main code in `/src/`, architecture-specific overrides in `/src/{x64,arm,avr}/`

## Quick Start Commands

```bash
# Setup and build for x64 (default)
meson setup builddir && ninja -C builddir

# Build specific architecture
meson setup --buildtype=release build-x64 && ninja -C build-x64

# Run tests (x86 only, no cross-compilation)
ninja test-rtti -C builddir || meson setup test-builddir && ninja test-rtti -C test-builddir
```

## Project Structure Overview

| Directory | Purpose |
|-----------|---------|
| `/src/`   | Core C++ STL implementation (allocator, memory management) |
| `/src/x64/`  | x86_64 specific implementations and overrides |
| `/src/arm/`  | ARMv7-specific exception handling (`eh1.cpp`, `eh2.cpp`) |
| `/src/avr/`  | AVR microcontroller support with assembly helpers (.S files) |
| `/subprojects/`   | External dependencies (TLSF, cmocka) - auto-fetched via submodules |

## Testing Guidelines

- **Test Framework**: `cmocka` for unit tests
- **Single Test Execution**: Build and run specific test executable only when needed. The project has minimal tests currently; focus on verifying core functionality like memory allocation, RTTI, or STL utilities.
- **Cross-compilation limitation**: Tests cannot be built in cross-compilation mode (`meson.is_cross_build()` returns true). Run unit tests only with native builds (x64 Linux/Windows/macOS).

## Common Pitfalls & Gotchas

1. **Compiler Flags**: Project defaults to `cpp_std=c++26`. It targets only clang++-23 and can thus use compiler specific builtins.
2. **Submodules**: External dependencies like TLSF and cmocka are managed via `.gitmodules`; ensure they're initialized before building (`git submodule update --init`).
3. **Architecture Selection**: Use Meson's `--build-arg` to select targets (e.g., `-Darch=x64`) or rely on pre-built directories in root (e.g., `build-x64/`, `build-armv7/`, etc.).
4. **No CI Configured**: No GitHub Actions, GitLab CI, or similar workflows present; tests and builds must be run locally by the agent.

## References to Existing Instruction Sources

- **Meson build configs**: `/meson.build` (root), `/src/meson.build`, architecture-specific subdirectories
- **Test configuration**: `/test/meson.build` + `cmocka` integration
- **Dependencies**: Subprojects in `/subprojects/`; TLSF allocator for heap, cmocka for testing
- **C++ draft standard**: `https://eel.is/c++draft/`; The implemented standard

---

*This file is intended to help OpenCode agents quickly ramp up on the freestanding repository by providing actionable, high-signal guidance derived from executable sources rather than prose.*