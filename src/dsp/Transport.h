#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

/** When the echoes are cut (DESIGN.md, STOP CUT): the host's transport, block by block.

      playing -> stopped           cut (the stop command)
      a jump while playing         cut (a locate: the position is not where the last block ended)
      a loop wrap                  no cut (the position goes back to the loop's start: seamless)
      stopped -> playing           no cut (reverb played live while stopped rings on)

    Ardour runs a resting track's plugins in a "silent" pass that says playing (speed 1) while the
    position stands still: a position that does not move between two "playing" blocks counts as
    stopped, every block of it (the first block of a real play start stands where stop left it). No host info (the
    standalone app): never a cut. Plain C++, no JUCE: the tests drive it directly. */
namespace eko
{

struct TransportInfo
{
    bool valid = false;        // the host gave a position at all
    bool playing = false;
    bool hasTime = false;
    std::int64_t timeSamples = 0;
    bool hasPpq = false;
    double ppq = 0.0;
    double bpm = 120.0;
    bool looping = false;      // a loop range is active
    double loopStartPpq = 0.0, loopEndPpq = 0.0;
};

class TransportWatch
{
public:
    /** One block of n samples at sampleRate: true when the tail must be cut now. */
    bool update (const TransportInfo& t, int n, double sampleRate) noexcept
    {
        if (! t.valid)
        {
            reset();
            return false;
        }
        // A position that stands still while "playing" (Ardour's silent pass) is stopped.
        bool playing = t.playing;
        if (playing && lastRaw && t.hasTime && t.timeSamples == lastTime)
            playing = false;
        lastRaw = t.playing;

        bool cut = false;
        if (! playing)
            cut = wasPlaying;
        else if (wasPlaying && hasLast && t.hasTime)
        {
            const std::int64_t expected = lastTime + lastN;
            if (std::llabs (t.timeSamples - expected) > kTolerance && ! loopWrap (t, sampleRate))
                cut = true;
        }

        wasPlaying = playing;
        hasLast = playing && t.hasTime;
        lastTime = t.timeSamples;
        lastN = n;
        lastPpq = t.ppq;
        lastHasPpq = t.hasPpq;
        return cut;
    }

    void reset() noexcept
    {
        wasPlaying = false;
        hasLast = false;
        lastRaw = false;
    }

    /** The last block was really playing (moving). */
    bool playing() const noexcept { return wasPlaying; }

private:
    static constexpr std::int64_t kTolerance = 2; // samples

    /** The position went back to the loop's start from near its end. */
    bool loopWrap (const TransportInfo& t, double sampleRate) const noexcept
    {
        if (! t.looping || ! t.hasPpq || ! lastHasPpq || t.loopEndPpq <= t.loopStartPpq)
            return false;
        const double blockPpq = double (lastN) / sampleRate * t.bpm / 60.0;
        const double tol = std::max (2.0 * blockPpq, 0.01);
        const bool atStart = std::abs (t.ppq - t.loopStartPpq) <= tol;
        const bool fromEnd = lastPpq + blockPpq >= t.loopEndPpq - tol;
        return atStart && fromEnd;
    }

    bool wasPlaying = false, hasLast = false, lastHasPpq = false, lastRaw = false;
    std::int64_t lastTime = 0;
    int lastN = 0;
    double lastPpq = 0.0;
};

} // namespace eko
