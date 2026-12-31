// A small first-fit allocator for the freestanding WebAssembly build, where
// there is no libc malloc. Blocks are 16-byte aligned; free blocks are kept in
// an address-ordered list and merged with their neighbours on release.
//
// The memory comes from a "grow" callback: memory.grow on WebAssembly, a
// static buffer in the native test build.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace heap {

// Returns the start of `bytes` new bytes directly after the previous region
// (or anywhere on the first call), or nullptr when no more memory is available.
using GrowFn = void* (*)(size_t bytes);

void set_grow(GrowFn grow);
void* alloc(size_t bytes);
void release(void* p);
// Bytes currently handed out (for tests).
size_t in_use();

}  // namespace heap
