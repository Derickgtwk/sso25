#pragma once
// Notes played in the editor (the standalone's computer keyboard), passed to the audio thread.
// One producer (the message thread), one consumer (the audio thread), nothing allocated or locked.
//
// Until 0.8.4 this was a ring whose writer never looked at the reader: with more than 256 events
// waiting (audio stopped or not yet prepared while keys were played), the writer went round over
// events not read yet and the reader then read slots out of order, so a note off could be lost
// or come before its note on: a stuck note. Now a full queue refuses the event and says so; the
// audio thread then releases every note the editor had started and not yet stopped, so whatever
// was lost, nothing keeps sounding. Notes started from MIDI are not touched by that.

#include <array>
#include <atomic>
#include <cstdint>

namespace lowrey
{
class UiNoteQueue
{
public:
    static constexpr uint32_t kSize = 256;   // a power of two
    static constexpr int kDivisions = 3, kKeys = 128;

    // message thread; false when full (the event is dropped, the audio thread will release all)
    bool push (int division, int key, bool on) noexcept
    {
        if (division < 0 || division >= kDivisions || key < 0 || key >= kKeys) return true;   // nothing to play
        const uint32_t w = write.load (std::memory_order_relaxed);
        if (w - read.load (std::memory_order_acquire) >= kSize)
        {
            overflow.store (true, std::memory_order_release);
            return false;
        }
        slots[w % kSize] = Event { (uint8_t) division, (uint8_t) key, on };
        write.store (w + 1, std::memory_order_release);
        return true;
    }

    // audio thread: hands every waiting event to noteOn (division, key) / noteOff (division, key)
    // in order; after an overflow, also a noteOff for every note the editor left on.
    template <typename On, typename Off>
    void drain (On&& noteOn, Off&& noteOff) noexcept
    {
        const bool lost = overflow.exchange (false, std::memory_order_acq_rel);
        uint32_t r = read.load (std::memory_order_relaxed);
        const uint32_t w = write.load (std::memory_order_acquire);
        for (; r != w; ++r)
        {
            const Event e = slots[r % kSize];
            if (e.on) { held[e.division][e.key] = true; noteOn ((int) e.division, (int) e.key); }
            else      { held[e.division][e.key] = false; noteOff ((int) e.division, (int) e.key); }
        }
        read.store (r, std::memory_order_release);
        if (lost)
            for (int d = 0; d < kDivisions; ++d)
                for (int k = 0; k < kKeys; ++k)
                    if (held[d][k]) { held[d][k] = false; noteOff (d, k); }
    }

private:
    struct Event { uint8_t division = 0, key = 0; bool on = false; };
    std::array<Event, kSize> slots {};
    std::atomic<uint32_t> write { 0 }, read { 0 };
    std::atomic<bool> overflow { false };
    std::array<std::array<bool, kKeys>, kDivisions> held {};   // audio thread only
};
} // namespace lowrey
