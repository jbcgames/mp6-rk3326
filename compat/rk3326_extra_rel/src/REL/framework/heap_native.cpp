#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

extern "C" {
#include "dolphin/types.h"
}
#include "REL/framework/heap_buffer.h"
#include "REL/framework/heap.h"

/* Keep the C++ minigame heap in a low-4GB static BSS section (0x1xxxxxxx)
 * outside mp6b_fw so mp6_fw_arena_reset() only resets the active prefix. */
enum { MP6_FW_ARENA_BYTES = 8 * 1024 * 1024 };

struct NativeHeapBlock {
    std::size_t size; /* payload bytes, multiple of 16 */
    int free;
    NativeHeapBlock *prev;
    NativeHeapBlock *next;
};

static unsigned char s_fw_arena[MP6_FW_ARENA_BYTES]
    __attribute__((aligned(16), section(".bss.mp6_fw_arena")));
static NativeHeapBlock *s_head
    __attribute__((section(".bss.mp6_fw_arena"))) = nullptr;
static std::size_t s_high_water
    __attribute__((section(".bss.mp6_fw_arena"))) = 0;

static inline std::size_t align16(std::size_t n)
{
    return (n + 15u) & ~std::size_t(15u);
}

static void init_arena_if_needed(void)
{
    if (s_head != nullptr) {
        return;
    }
    std::size_t hdr = align16(sizeof(NativeHeapBlock));
    NativeHeapBlock *b = reinterpret_cast<NativeHeapBlock *>(s_fw_arena);
    b->size = MP6_FW_ARENA_BYTES - hdr;
    b->free = 1;
    b->prev = nullptr;
    b->next = nullptr;
    s_head = b;
    if (s_high_water < hdr) {
        s_high_water = hdr;
    }
}

static void *arena_alloc(std::size_t req)
{
    init_arena_if_needed();
    std::size_t size = align16(req == 0 ? 16 : req);
    std::size_t hdr = align16(sizeof(NativeHeapBlock));

    for (NativeHeapBlock *b = s_head; b != nullptr; b = b->next) {
        if (!b->free || b->size < size) {
            continue;
        }
        if (b->size >= size + hdr + 16u) {
            unsigned char *raw = reinterpret_cast<unsigned char *>(b);
            NativeHeapBlock *split =
                reinterpret_cast<NativeHeapBlock *>(raw + hdr + size);
            split->size = b->size - size - hdr;
            split->free = 1;
            split->prev = b;
            split->next = b->next;
            if (b->next != nullptr) {
                b->next->prev = split;
            }
            b->next = split;
            b->size = size;
            std::size_t split_end =
                static_cast<std::size_t>((raw + hdr + size + hdr) - s_fw_arena);
            if (split_end > s_high_water) {
                s_high_water = split_end;
            }
        }
        b->free = 0;
        unsigned char *payload = reinterpret_cast<unsigned char *>(b) + hdr;
        std::size_t end_off =
            static_cast<std::size_t>((payload + b->size) - s_fw_arena);
        if (end_off > s_high_water) {
            s_high_water = end_off;
        }
        std::memset(payload, 0, b->size);
        return payload;
    }

    std::fprintf(stderr,
                 "[FATAL] mp6_fw_arena exhausted requesting %zu bytes (high_water=%zu / %u, ret0=%p)\n",
                 req, s_high_water, (unsigned)MP6_FW_ARENA_BYTES, __builtin_return_address(0));
    std::fflush(stderr);
    std::abort();
}

static void arena_free(void *ptr)
{
    if (ptr == nullptr) {
        return;
    }
    std::uintptr_t addr = reinterpret_cast<std::uintptr_t>(ptr);
    std::uintptr_t base = reinterpret_cast<std::uintptr_t>(s_fw_arena);
    std::uintptr_t limit = base + sizeof(s_fw_arena);
    if (addr < base || addr >= limit) {
        std::free(ptr);
        return;
    }

    std::size_t hdr = align16(sizeof(NativeHeapBlock));
    NativeHeapBlock *b =
        reinterpret_cast<NativeHeapBlock *>(reinterpret_cast<unsigned char *>(ptr) - hdr);
    b->free = 1;

    if (b->next != nullptr && b->next->free) {
        NativeHeapBlock *nx = b->next;
        b->size += hdr + nx->size;
        b->next = nx->next;
        if (nx->next != nullptr) {
            nx->next->prev = b;
        }
    }
    if (b->prev != nullptr && b->prev->free) {
        NativeHeapBlock *pv = b->prev;
        pv->size += hdr + b->size;
        pv->next = b->next;
        if (b->next != nullptr) {
            b->next->prev = pv;
        }
    }
}

extern "C" void mp6_fw_arena_reset(void)
{
    if (s_high_water > 0) {
        std::size_t n = s_high_water;
        if (n > sizeof(s_fw_arena)) {
            n = sizeof(s_fw_arena);
        }
        std::memset(s_fw_arena, 0, n);
        s_high_water = 0;
    }
    s_head = nullptr;
    init_arena_if_needed();
}

/* Framework header symbols preserved for any TU referencing them directly. */
HeapSettings heapSettings = { 0 };
MemoryManager *g_memman = nullptr;

void *allocateHeapMemory(s32 byteCount)
{
    return arena_alloc(byteCount > 0 ? static_cast<std::size_t>(byteCount) : 16u);
}

void initializeMemoryManager()
{
    init_arena_if_needed();
}

void *operator new(std::size_t byteCount)
{
    return arena_alloc(byteCount);
}

void *operator new[](std::size_t byteCount)
{
    return arena_alloc(byteCount);
}

void *operator new(std::size_t byteCount, const std::nothrow_t &) noexcept
{
    return arena_alloc(byteCount);
}

void *operator new[](std::size_t byteCount, const std::nothrow_t &) noexcept
{
    return arena_alloc(byteCount);
}

void operator delete(void *allocation) noexcept
{
    arena_free(allocation);
}

void operator delete[](void *allocation) noexcept
{
    arena_free(allocation);
}

void operator delete(void *allocation, std::size_t) noexcept
{
    arena_free(allocation);
}

void operator delete[](void *allocation, std::size_t) noexcept
{
    arena_free(allocation);
}

