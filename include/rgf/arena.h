// rgf/arena.h — arena allocators for the FlexGui layout engine.
//
// The layout engine performs zero internal heap allocations. Every per-frame
// node and string is carved out of an IArenaAllocator supplied by the caller.
// Two concrete flavors are provided:
//
//   StaticArenaAllocator<N> : a fixed stack/static buffer, never touches the
//                             heap. On exhaustion it logs to stderr and tallies
//                             the bytes it could not satisfy so the buffer size
//                             can be tuned, instead of crashing.
//
//   DynamicArenaAllocator   : grows in heap slabs. Pointers handed out are
//                             stable until reset()/release(). Only the slab
//                             bookkeeping list itself uses std::vector.
//
// This header is raylib-free and safe to include anywhere.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <new>
#include <vector>

namespace FlexGui {

// Round `n` up to the next multiple of `align` (a power of two).
constexpr std::size_t AlignUp(std::size_t n, std::size_t align) noexcept {
    return (n + (align - 1)) & ~(align - 1);
}

// Abstract arena interface. alloc() must be noexcept and return nullptr on
// failure rather than throwing — callers are expected to null-check.
struct IArenaAllocator {
    virtual void* alloc(std::size_t bytes, std::size_t align) noexcept = 0;
    virtual void  reset() noexcept = 0;
    virtual ~IArenaAllocator() = default;
};

// ---------------------------------------------------------------------------
// StaticArenaAllocator — fixed buffer, no heap.
// ---------------------------------------------------------------------------
template <std::size_t N>
class StaticArenaAllocator final : public IArenaAllocator {
public:
    void* alloc(std::size_t bytes, std::size_t align) noexcept override {
        const std::size_t aligned = AlignUp(offset_, align);
        if (aligned + bytes > N) {
            failed_bytes_ += bytes;
            std::fprintf(stderr,
                         "[FlexGui] StaticArenaAllocator<%zu> out of space: needed "
                         "%zu byte(s), only %zu free. Cumulative failed: %zu byte(s). "
                         "Increase the buffer size.\n",
                         N, bytes, (aligned < N ? N - aligned : std::size_t{0}),
                         failed_bytes_);
            return nullptr;
        }
        void* p = storage_ + aligned;
        offset_ = aligned + bytes;
        return p;
    }

    void reset() noexcept override {
        offset_       = 0;
        failed_bytes_ = 0;
    }

    std::size_t used()   const noexcept { return offset_; }
    std::size_t failed() const noexcept { return failed_bytes_; }
    static constexpr std::size_t capacity() noexcept { return N; }

private:
    alignas(alignof(std::max_align_t)) std::byte storage_[N];
    std::size_t offset_       = 0;
    std::size_t failed_bytes_ = 0;
};

// ---------------------------------------------------------------------------
// DynamicArenaAllocator — grows in heap slabs.
// ---------------------------------------------------------------------------
class DynamicArenaAllocator final : public IArenaAllocator {
public:
    explicit DynamicArenaAllocator(std::size_t slab_size = 64 * 1024) noexcept
        : slab_size_(slab_size) {}

    DynamicArenaAllocator(const DynamicArenaAllocator&)            = delete;
    DynamicArenaAllocator& operator=(const DynamicArenaAllocator&) = delete;

    ~DynamicArenaAllocator() override { release(); }

    void* alloc(std::size_t bytes, std::size_t align) noexcept override {
        // Try to satisfy from the current slab.
        for (Slab& s : slabs_) {
            const std::size_t aligned = AlignUp(s.offset, align);
            if (aligned + bytes <= s.size) {
                void* p  = s.data + aligned;
                s.offset = aligned + bytes;
                return p;
            }
        }
        // Need a fresh slab big enough for this request.
        const std::size_t cap = bytes > slab_size_ ? bytes : slab_size_;
        std::byte* mem = static_cast<std::byte*>(::operator new(
            cap, std::align_val_t{alignof(std::max_align_t)}, std::nothrow));
        if (!mem) {
            std::fprintf(stderr,
                         "[FlexGui] DynamicArenaAllocator failed to grow by %zu "
                         "byte(s) (heap exhausted).\n",
                         cap);
            return nullptr;
        }
        slabs_.push_back(Slab{mem, cap, bytes});
        return mem;
    }

    // Reset reuses the slab memory; pointers are invalidated but no free() runs.
    void reset() noexcept override {
        for (Slab& s : slabs_) s.offset = 0;
    }

    // Free all heap slabs.
    void release() noexcept {
        for (Slab& s : slabs_)
            ::operator delete(s.data, std::align_val_t{alignof(std::max_align_t)});
        slabs_.clear();
    }

    std::size_t slab_count() const noexcept { return slabs_.size(); }

private:
    struct Slab {
        std::byte*  data;
        std::size_t size;
        std::size_t offset;
    };
    std::vector<Slab> slabs_;
    std::size_t       slab_size_;
};

}  // namespace FlexGui
