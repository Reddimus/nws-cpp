#pragma once

#include <cstddef>
#include <cstdint>

namespace nws::bench {

void reset_alloc_counters() noexcept;
void set_alloc_counting(bool enabled) noexcept;
std::uint64_t alloc_count() noexcept;
std::uint64_t alloc_bytes() noexcept;

} // namespace nws::bench
