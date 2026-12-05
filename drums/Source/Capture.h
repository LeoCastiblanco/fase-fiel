#pragma once

#include <atomic>
#include <memory>
#include <vector>
#include <cstdint>
#include <algorithm>
#include <limits>

/** The original audio of one track, stored against the song timeline (sample 0 = song
    start), stereo. Memory is only used for the parts of the song that were played: it
    is kept in pieces ("chunks") that the message thread prepares just ahead of the
    playhead, so the audio thread never allocates. */
class Capture
{
public:
    static constexpr int chunkBits = 15;
    static constexpr int chunkSize = 1 << chunkBits;    // ~0.7 s at 48 kHz
    static constexpr int chunkMask = chunkSize - 1;

    Capture() = default;
    ~Capture() { release(); }

    /** Message thread, audio stopped: room for 'maxSamples' of song timeline. */
    void reset (long long maxSamples)
    {
        release();
        numChunks = (size_t) (maxSamples / chunkSize + 1);
        table.reset (new std::atomic<float*>[numChunks]);
        for (size_t i = 0; i < numChunks; ++i) table[i].store (nullptr);
        minWritten = std::numeric_limits<long long>::max();
        maxWritten = -1;
    }

    /** Message thread: make sure the chunks around a song position exist. */
    void prepareAround (long long pos, int chunksBefore = 1, int chunksAfter = 14)
    {
        if (numChunks == 0 || pos < 0) return;
        const auto c = pos >> chunkBits;
        for (auto i = c - chunksBefore; i <= c + chunksAfter; ++i)
            ensureChunk (i);
    }

    /** Any thread except audio: create one chunk (zeros). */
    float* ensureChunk (long long c)
    {
        if (c < 0 || (size_t) c >= numChunks) return nullptr;
        if (auto* p = table[(size_t) c].load (std::memory_order_acquire)) return p;
        auto* fresh = new float[2 * chunkSize]();
        float* expected = nullptr;
        if (! table[(size_t) c].compare_exchange_strong (expected, fresh, std::memory_order_acq_rel))
        {
            delete[] fresh;
            return expected;
        }
        allocated.fetch_add (1);
        return fresh;
    }

    /** Audio thread. Returns false if part of it could not be stored (no chunk yet). */
    bool write (long long pos, const float* left, const float* right, int n)
    {
        bool complete = true;
        long long lo = -1, hi = -1;
        for (int i = 0; i < n; ++i)
        {
            const auto idx = pos + i;
            if (idx < 0) continue;
            const auto c = (size_t) (idx >> chunkBits);
            if (c >= numChunks) { complete = false; break; }
            float* p = table[c].load (std::memory_order_acquire);
            if (p == nullptr) { complete = false; continue; }
            const auto o = (size_t) (idx & chunkMask);
            p[o] = left[i];
            p[chunkSize + o] = right[i];
            if (lo < 0) lo = idx;
            hi = idx;
        }
        if (lo >= 0)
        {
            auto m = minWritten.load();
            while (lo < m && ! minWritten.compare_exchange_weak (m, lo)) {}
            auto x = maxWritten.load();
            while (hi + 1 > x && ! maxWritten.compare_exchange_weak (x, hi + 1)) {}
        }
        return complete;
    }

    /** Store audio from a non-audio thread (loading a saved capture). */
    void writeOffline (long long pos, const float* left, const float* right, int n)
    {
        for (int i = 0; i < n; ++i)
            ensureChunk ((pos + i) >> chunkBits);
        write (pos, left, right, n);
    }

    float get (int channel, long long idx) const noexcept
    {
        if (idx < 0) return 0.0f;
        const auto c = (size_t) (idx >> chunkBits);
        if (c >= numChunks) return 0.0f;
        const float* p = table[c].load (std::memory_order_acquire);
        return p == nullptr ? 0.0f : p[(size_t) (channel & 1) * chunkSize + (size_t) (idx & chunkMask)];
    }

    float getMono (long long idx) const noexcept { return 0.5f * (get (0, idx) + get (1, idx)); }

    long long firstSample() const noexcept { auto m = minWritten.load(); return m == std::numeric_limits<long long>::max() ? 0 : m; }
    long long endSample() const noexcept   { return std::max<long long> (0, maxWritten.load()); }
    bool hasAudio() const noexcept { return maxWritten.load() > minWritten.load(); }
    size_t bytesUsed() const noexcept { return (size_t) allocated.load() * 2 * chunkSize * sizeof (float); }

    /** Forget what was recorded (keeps the memory). Audio thread may keep writing. */
    void forget() { minWritten = std::numeric_limits<long long>::max(); maxWritten = -1; }

private:
    void release()
    {
        for (size_t i = 0; i < numChunks; ++i)
            delete[] table[i].exchange (nullptr);
        table.reset();
        numChunks = 0;
        allocated = 0;
    }

    std::unique_ptr<std::atomic<float*>[]> table;
    size_t numChunks = 0;
    std::atomic<int> allocated { 0 };
    std::atomic<long long> minWritten { std::numeric_limits<long long>::max() }, maxWritten { -1 };
};
