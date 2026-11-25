#include <cstdio>
#include <cstdlib>
#include "host.h"
#include "REL/framework/thread.h"

namespace {

enum { MP6_FW_CORO_SLOTS = 16 };

struct FwCoroSlot {
    ThreadEntry *owner;
    Mp6Coro *coro;
    int terminated;
    int in_use;
};

static FwCoroSlot s_fw_coros[MP6_FW_CORO_SLOTS]
    __attribute__((section(".bss.mp6_fw_arena")));

static FwCoroSlot *find_slot(ThreadEntry *owner)
{
    for (int i = 0; i < MP6_FW_CORO_SLOTS; ++i) {
        if (s_fw_coros[i].in_use && s_fw_coros[i].owner == owner) {
            return &s_fw_coros[i];
        }
    }
    return 0;
}

static FwCoroSlot *alloc_slot(ThreadEntry *owner)
{
    for (int i = 0; i < MP6_FW_CORO_SLOTS; ++i) {
        if (!s_fw_coros[i].in_use) {
            s_fw_coros[i].owner = owner;
            s_fw_coros[i].coro = 0;
            s_fw_coros[i].terminated = 0;
            s_fw_coros[i].in_use = 1;
            return &s_fw_coros[i];
        }
    }
    std::fprintf(stderr, "[FATAL] fw_coro: exhausted %d coroutine slots\n", MP6_FW_CORO_SLOTS);
    std::fflush(stderr);
    std::abort();
}

static void fw_coro_trampoline(void *arg)
{
    FwCoroSlot *slot = static_cast<FwCoroSlot *>(arg);
    ThreadEntry *worker = slot->owner;
    worker->run(worker->exchangedArgument);
    slot->terminated = 1;
    for (;;) {
        mp6_coro_switch(0);
    }
}

} // namespace

extern "C" void mp6_fw_coros_destroy_all(void)
{
    for (int i = 0; i < MP6_FW_CORO_SLOTS; ++i) {
        if (s_fw_coros[i].in_use) {
            if (s_fw_coros[i].coro != 0) {
                mp6_coro_destroy(s_fw_coros[i].coro);
                s_fw_coros[i].coro = 0;
            }
            s_fw_coros[i].owner = 0;
            s_fw_coros[i].terminated = 0;
            s_fw_coros[i].in_use = 0;
        }
    }
}

void emptyThreadHook() {}

OSPriority queryCurrentThreadPriority()
{
    return 16;
}

ThreadEntry::ThreadEntry(unsigned long stackBytes)
    : m_th(entryPoint, this, stackBytes, 16, 0),
      handoffSemaphore(0),
      exchangedArgument(0)
{
    FwCoroSlot *slot = alloc_slot(this);
    slot->coro = mp6_coro_create(fw_coro_trampoline, slot, 0, 0);
}

ThreadEntry::~ThreadEntry()
{
    FwCoroSlot *slot = find_slot(this);
    if (slot != 0) {
        if (slot->coro != 0) {
            mp6_coro_destroy(slot->coro);
            slot->coro = 0;
        }
        slot->owner = 0;
        slot->terminated = 0;
        slot->in_use = 0;
    }
}

bool threadHasTerminated(ThreadEntry *worker)
{
    FwCoroSlot *slot = find_slot(worker);
    return slot == 0 || slot->terminated != 0;
}

void *ThreadEntry::resume(void *incomingArgument)
{
    FwCoroSlot *slot = find_slot(this);
    if (slot == 0 || slot->terminated != 0 || slot->coro == 0) {
        return exchangedArgument;
    }
    exchangedArgument = incomingArgument;
    mp6_coro_switch(slot->coro);
    return exchangedArgument;
}

void *ThreadEntry::suspend(void *outgoingArgument)
{
    exchangedArgument = outgoingArgument;
    mp6_coro_switch(0);
    return exchangedArgument;
}

void *ThreadEntry::entryPoint(void *)
{
    return 0;
}
