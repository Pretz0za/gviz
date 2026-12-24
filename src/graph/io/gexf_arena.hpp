#pragma once

#include <cstddef>

namespace gexf_arena {

// Installs a bump allocator as pugixml's global memory hook (affects every
// pugi::xml_document in the process, not just ones we create -- safe to
// leave installed, since anything outside our arena range falls back to
// plain malloc/free, which is exactly pugixml's own default). Allocations
// are served from one fixed buffer and never individually freed; Reset()
// rewinds the whole buffer at once, which is only safe to call once every
// xml_document built since the last Reset() has gone out of scope.
void Install(size_t capacity);
void Reset();

} // namespace gexf_arena
