#pragma once

#include "../internal.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>

namespace aurora::gx::fifo {

// Process a buffer of GX FIFO commands
void process(const uint8_t* data, uint32_t size, bool bigEndian);

// Invalidate memoized hashes and static display lists overlapping sorted disjoint [lo, hi) ranges
void invalidate_dl_memory_ranges(const std::pair<uintptr_t, uintptr_t>* ranges, size_t count) noexcept;

} // namespace aurora::gx::fifo
