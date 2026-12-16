#include "allocation-sentinel.h"

#include <cstdlib>
#include <new>

// Global operator new/delete overrides that count heap traffic per thread. Kept
// in one translation unit so the counters and the overrides share linkage. The
// counters are thread-local: the test resets them on the audio-processing thread
// and asserts zero across a prepare-then-N-process sequence (FR-014).

namespace {
thread_local std::size_t g_allocations = 0;
thread_local std::size_t g_deallocations = 0;
} // namespace

namespace acfx::test {

void AllocationSentinel::reset() noexcept {
    g_allocations = 0;
    g_deallocations = 0;
}
std::size_t AllocationSentinel::allocations() noexcept { return g_allocations; }
std::size_t AllocationSentinel::deallocations() noexcept { return g_deallocations; }

} // namespace acfx::test

void* operator new(std::size_t size) {
    ++g_allocations;
    if (void* p = std::malloc(size != 0 ? size : 1))
        return p;
    throw std::bad_alloc();
}

void* operator new[](std::size_t size) {
    ++g_allocations;
    if (void* p = std::malloc(size != 0 ? size : 1))
        return p;
    throw std::bad_alloc();
}

void operator delete(void* p) noexcept {
    if (p) {
        ++g_deallocations;
        std::free(p);
    }
}
void operator delete[](void* p) noexcept {
    if (p) {
        ++g_deallocations;
        std::free(p);
    }
}
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }
void operator delete[](void* p, std::size_t) noexcept { ::operator delete[](p); }

// The aligned family (C++17, std::align_val_t): a type over-aligned beyond
// __STDCPP_DEFAULT_NEW_ALIGNMENT__ allocates through these, so they count too.
// std::aligned_alloc needs a size that is a multiple of the alignment.
namespace {
void* alignedAllocate(std::size_t size, std::align_val_t alignment) {
    ++g_allocations;
    const std::size_t a = static_cast<std::size_t>(alignment);
    const std::size_t rounded = ((size != 0 ? size : 1) + a - 1) / a * a;
    if (void* p = std::aligned_alloc(a, rounded))
        return p;
    throw std::bad_alloc();
}
void alignedRelease(void* p) noexcept {
    if (p) {
        ++g_deallocations;
        std::free(p);
    }
}
} // namespace

void* operator new(std::size_t size, std::align_val_t alignment) { return alignedAllocate(size, alignment); }
void* operator new[](std::size_t size, std::align_val_t alignment) { return alignedAllocate(size, alignment); }
void operator delete(void* p, std::align_val_t) noexcept { alignedRelease(p); }
void operator delete[](void* p, std::align_val_t) noexcept { alignedRelease(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { alignedRelease(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { alignedRelease(p); }
