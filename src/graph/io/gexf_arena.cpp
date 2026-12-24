#include "gexf_arena.hpp"

#include <cstdlib>
#include <pugixml.hpp>

namespace {

unsigned char *g_buffer = nullptr;
size_t g_capacity = 0;
size_t g_offset = 0;

bool Owns(void *ptr) {
  auto *p = static_cast<unsigned char *>(ptr);
  return p >= g_buffer && p < g_buffer + g_capacity;
}

void *ArenaAllocate(size_t size) {
  size_t aligned = (size + 15u) & ~size_t(15u);
  if (g_offset + aligned <= g_capacity) {
    void *ptr = g_buffer + g_offset;
    g_offset += aligned;
    return ptr;
  }
  return std::malloc(size);
}

void ArenaDeallocate(void *ptr) {
  if (ptr == nullptr || Owns(ptr))
    return;
  std::free(ptr);
}

} // namespace

namespace gexf_arena {

void Install(size_t capacity) {
  if (g_buffer != nullptr)
    return;
  g_buffer = static_cast<unsigned char *>(std::malloc(capacity));
  g_capacity = capacity;
  g_offset = 0;
  pugi::set_memory_management_functions(ArenaAllocate, ArenaDeallocate);
}

void Reset() { g_offset = 0; }

} // namespace gexf_arena
