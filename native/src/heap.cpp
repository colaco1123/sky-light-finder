#include "heap.h"

namespace heap {
namespace {

struct Block {
  size_t size;  // total size of the block including this header, multiple of 16
  Block* next;  // next free block (free blocks only)
};

const size_t kHeader = 16;
const size_t kChunk = 1 << 20;  // ask the host for at least 1 MiB at a time

GrowFn g_grow = nullptr;
Block* g_free = nullptr;  // address ordered
size_t g_used = 0;

inline size_t round16(size_t n) { return (n + 15) & ~(size_t)15; }

// Inserts b into the free list and merges it with adjacent free blocks.
void insert_free(Block* b) {
  Block* prev = nullptr;
  Block* cur = g_free;
  while (cur && cur < b) {
    prev = cur;
    cur = cur->next;
  }
  b->next = cur;
  if (prev)
    prev->next = b;
  else
    g_free = b;
  if (cur && reinterpret_cast<char*>(b) + b->size == reinterpret_cast<char*>(cur)) {
    b->size += cur->size;
    b->next = cur->next;
  }
  if (prev && reinterpret_cast<char*>(prev) + prev->size == reinterpret_cast<char*>(b)) {
    prev->size += b->size;
    prev->next = b->next;
  }
}

bool grow(size_t need) {
  if (!g_grow) return false;
  size_t bytes = need < kChunk ? kChunk : round16(need);
  void* p = g_grow(bytes);
  if (!p) return false;
  uintptr_t a = reinterpret_cast<uintptr_t>(p);
  uintptr_t aligned = (a + 15) & ~(uintptr_t)15;
  Block* b = reinterpret_cast<Block*>(aligned);
  b->size = (bytes - (aligned - a)) & ~(size_t)15;
  insert_free(b);
  return true;
}

}  // namespace

void set_grow(GrowFn fn) { g_grow = fn; }

void* alloc(size_t bytes) {
  if (bytes == 0) bytes = 1;
  size_t need = round16(bytes) + kHeader;
  for (int attempt = 0; attempt < 2; attempt++) {
    Block* prev = nullptr;
    for (Block* b = g_free; b; prev = b, b = b->next) {
      if (b->size < need) continue;
      if (b->size - need >= 2 * kHeader) {
        // split: hand out the front, keep the rest free
        Block* rest = reinterpret_cast<Block*>(reinterpret_cast<char*>(b) + need);
        rest->size = b->size - need;
        rest->next = b->next;
        b->size = need;
        if (prev)
          prev->next = rest;
        else
          g_free = rest;
      } else if (prev) {
        prev->next = b->next;
      } else {
        g_free = b->next;
      }
      g_used += b->size;
      return reinterpret_cast<char*>(b) + kHeader;
    }
    if (!grow(need)) return nullptr;
  }
  return nullptr;
}

void release(void* p) {
  if (!p) return;
  Block* b = reinterpret_cast<Block*>(static_cast<char*>(p) - kHeader);
  g_used -= b->size;
  insert_free(b);
}

size_t in_use() { return g_used; }

}  // namespace heap
