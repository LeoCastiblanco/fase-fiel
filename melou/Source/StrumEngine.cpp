#include "StrumEngine.h"
#include <algorithm>

namespace strum
{
void Engine::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    passThrough.ensureSize (2048);
    reset();
}

void Engine::reset()
{
    clock = 0;
    queued = 0;
    groupCount = 0;
    nextUp = true;
    for (auto& ch : scheduledOn) ch.fill (-1);
    for (auto& ch : arrivalAt) ch.fill (0);
}

void Engine::push (juce::int64 time, bool on, int ch, int note, juce::uint8 vel)
{
    if (on)
    {
        // The same key still waiting to start from an earlier chord (fast chords with long strums):
        // the new chord takes over, the old note and its note-off are dropped.
        juce::int64 removedFrom = -1;
        for (int i = queued; --i >= 0;)
        {
            const auto& e = queue[(size_t) i];
            if (e.on && e.ch == ch && e.note == note && e.time >= time)
            {
                removedFrom = removedFrom < 0 ? e.time : juce::jmin (removedFrom, e.time);
                queue[(size_t) i] = queue[(size_t) --queued];
            }
        }
        if (removedFrom >= 0)
            for (int i = queued; --i >= 0;)
            {
                const auto& e = queue[(size_t) i];
                if (! e.on && e.ch == ch && e.note == note && e.time >= removedFrom)
                    queue[(size_t) i] = queue[(size_t) --queued];
            }

        // A note-off of the same key waiting for later would cut this new note: send it first.
        for (int i = 0; i < queued; ++i)
        {
            auto& e = queue[(size_t) i];
            if (! e.on && e.ch == ch && e.note == note && e.time > time)
                e.time = time;
        }
    }
    if (queued >= (int) queue.size())
    {
        // Full (should never happen): drop note-ons rather than note-offs.
        if (on) return;
        int victim = -1;
        for (int i = 0; i < queued; ++i) if (queue[(size_t) i].on) { victim = i; break; }
        if (victim < 0) return;
        queue[(size_t) victim] = queue[(size_t) --queued];
    }
    queue[(size_t) queued++] = { time, on, ch, note, vel, seqCounter++ };
}

void Engine::handleNoteOff (juce::int64 t, int ch, int note)
{
    for (int i = 0; i < groupCount; ++i)
        if (group[(size_t) i].ch == ch && group[(size_t) i].note == note)
        {
            group[(size_t) i].offArrival = t;
            return;
        }

    auto& on = scheduledOn[(size_t) ch - 1][(size_t) note];
    if (on >= 0)
    {
        // Same delay as its note-on, so the note keeps its length.
        const auto delay = juce::jmax ((juce::int64) 0, on - arrivalAt[(size_t) ch - 1][(size_t) note]);
        push (juce::jmax (t + delay, on + 1), false, ch, note, 0);
        on = -1;
        return;
    }
    push (t, false, ch, note, 0);
}

void Engine::closeGroup (juce::int64 at, const Settings& s)
{
    const int n = groupCount;
    groupCount = 0;
    if (n == 0) return;

    std::sort (group.begin(), group.begin() + n, [] (const Entry& a, const Entry& b)
               { return a.note != b.note ? a.note < b.note : a.ch < b.ch; });

    bool up = true;
    switch (s.direction)
    {
        case Down:      up = false; break;
        case Alternate: up = nextUp; nextUp = ! nextUp; break;
        case Random:    up = rng.nextBool(); break;
        case Groove:
            if (blockHasPpq)
            {
                // On the beat (or close to it) = up, on the "and" = down, like a hand going up and down.
                const double ppq = blockPpq + (double) (groupStart - clock) / sr * blockBpm / 60.0;
                const double frac = ppq - std::floor (ppq);
                up = ! (frac >= 0.25 && frac < 0.75);
            }
            break;
        default: break;
    }

    const bool single = (n == 1);
    const double total = (single && s.chordsOnly) ? 0.0 : s.totalMs * 0.001 * sr;

    for (int k = 0; k < n; ++k)
    {
        const auto& e = group[(size_t) k];
        const int pos = up ? k : n - 1 - k;   // order of this note in the strum
        const double x = n > 1 ? (double) pos / (double) (n - 1) : 0.0;
        double delay = total * onsetFraction (pos, n, s.curve);
        float vel = (float) e.vel;
        if (! (single && s.chordsOnly))
        {
            vel *= 1.0f + s.velocity * (float) x;
            if (s.humanize > 0.0f)
            {
                if (pos > 0) delay += rng.nextDouble() * s.humanize * 0.010 * sr;
                vel *= 1.0f + s.humanize * 0.15f * (rng.nextFloat() * 2.0f - 1.0f);
            }
        }
        const auto v = (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (vel));
        const juce::int64 onTime = at + (juce::int64) delay;
        push (onTime, true, e.ch, e.note, v);

        if (e.offArrival >= 0)
            push (juce::jmax (onTime + 1, onTime + (e.offArrival - e.arrival)), false, e.ch, e.note, 0);
        else
        {
            scheduledOn[(size_t) e.ch - 1][(size_t) e.note] = onTime;
            arrivalAt[(size_t) e.ch - 1][(size_t) e.note] = e.arrival;
        }
    }

    if (n >= 2 || ! s.chordsOnly)
    {
        const juce::SpinLock::ScopedTryLockType lock (snapLock);
        if (lock.isLocked())
        {
            snap.count = juce::jmin (n, Snapshot::maxNotes);
            for (int k = 0; k < snap.count; ++k)
            {
                snap.notes[(size_t) k] = group[(size_t) k].note;
                snap.velocity[(size_t) k] = group[(size_t) k].vel / 127.0f;
            }
            snap.up = up;
            ++snap.serial;
        }
    }
}

bool Engine::sameInstant() const
{
    for (int i = 0; i < groupCount; ++i)
        if (group[(size_t) i].arrival != groupStart) return false;
    return true;
}

void Engine::panic (juce::int64 t)
{
    groupCount = 0;
    // Pending note-ons are dropped; note-offs go out now.
    int w = 0;
    for (int i = 0; i < queued; ++i)
        if (! queue[(size_t) i].on)
        {
            queue[(size_t) i].time = juce::jmin (queue[(size_t) i].time, t);
            queue[(size_t) w++] = queue[(size_t) i];
        }
    queued = w;
    for (auto& ch : scheduledOn) ch.fill (-1);
}

Snapshot Engine::snapshot() const
{
    const juce::SpinLock::ScopedLockType lock (snapLock);
    return snap;
}

void Engine::process (juce::MidiBuffer& midi, int numSamples, const Settings& s,
                      double ppqAtBlockStart, double bpm, bool hasPpq)
{
    blockPpq = ppqAtBlockStart;
    blockBpm = bpm > 0.0 ? bpm : 120.0;
    blockHasPpq = hasPpq;
    const auto window = (juce::int64) (groupWindowMs * 0.001 * sr);
    const juce::int64 blockEnd = clock + numSamples;

    passThrough.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const juce::int64 t = clock + meta.samplePosition;

        if (groupCount > 0 && t >= groupStart + window)
            closeGroup (groupStart + window, s);
        else if (groupCount >= 2 && t > groupStart && sameInstant())
            closeGroup (groupStart, s);              // a chord from a MIDI clip (all at once): no waiting

        if (m.isNoteOn())
        {
            const int ch = m.getChannel(), note = m.getNoteNumber();
            if (! s.active)
            {
                push (t, true, ch, note, m.getVelocity());
                continue;
            }
            bool dup = false;
            for (int i = 0; i < groupCount; ++i)
                if (group[(size_t) i].ch == ch && group[(size_t) i].note == note) dup = true;
            if (dup) continue;
            if (groupCount == 0) groupStart = t;
            group[(size_t) groupCount++] = { ch, note, m.getVelocity(), t, -1 };
            if (groupCount == (int) group.size()) closeGroup (t, s);
        }
        else if (m.isNoteOff())
        {
            handleNoteOff (t, m.getChannel(), m.getNoteNumber());
        }
        else if (m.isAllNotesOff() || m.isAllSoundOff())
        {
            panic (t);
            passThrough.addEvent (m, meta.samplePosition);
        }
        else
        {
            passThrough.addEvent (m, meta.samplePosition);
        }
    }

    if (groupCount >= 2 && sameInstant())
        closeGroup (groupStart, s);
    if (groupCount > 0 && (! s.active || groupStart + window < blockEnd))
        closeGroup (juce::jmax (clock, juce::jmin (groupStart + window, blockEnd - 1)), s);

    // Send what is due in this block, in time order (note-offs before note-ons at the same time).
    std::sort (queue.begin(), queue.begin() + queued, [] (const Ev& a, const Ev& b)
    {
        if (a.time != b.time) return a.time < b.time;
        if (a.on != b.on) return ! a.on;
        return a.seq < b.seq;
    });

    midi.clear();
    int sent = 0;
    float peak = 0.0f;
    for (; sent < queued && queue[(size_t) sent].time < blockEnd; ++sent)
    {
        const auto& e = queue[(size_t) sent];
        const int pos = (int) juce::jlimit ((juce::int64) 0, (juce::int64) numSamples - 1, e.time - clock);
        if (e.on)
        {
            midi.addEvent (juce::MidiMessage::noteOn (e.ch, e.note, e.vel), pos);
            peak = juce::jmax (peak, e.vel / 127.0f);
            if (e.vel >= 127) hit127.store (true);
        }
        else
            midi.addEvent (juce::MidiMessage::noteOff (e.ch, e.note), pos);
    }
    std::move (queue.begin() + sent, queue.begin() + queued, queue.begin());
    queued -= sent;
    midi.addEvents (passThrough, 0, numSamples, 0);

    if (peak > lastVelocity.load()) lastVelocity.store (peak);
    clock = blockEnd;
}
} // namespace strum
