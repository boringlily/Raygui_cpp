// src/arena.cpp — translation-unit anchor for the arena allocators.
//
// Both StaticArenaAllocator<N> and DynamicArenaAllocator are fully defined
// (header-only) in rgf/arena.h so callers can instantiate them with any size.
// This TU exists to give the library a stable object file for the arena code
// and a home for any future out-of-line helpers. Including the header here also
// ensures it stays self-contained and compilable on its own.
#include "rgf/arena.h"

namespace FlexGui {

// Compile-time sanity checks on the public allocator contract.
static_assert(sizeof(StaticArenaAllocator<64>) >= 64,
              "static arena must embed its buffer");

}  // namespace FlexGui
