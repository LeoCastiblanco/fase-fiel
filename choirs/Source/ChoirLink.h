#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <cmath>
#include <limits>

class LevelProcessor;

/** LACH Level Choirs: every copy of the plugin in the song (one per coro track) joins this list.

    - The list of coros the interface shows (with the track names Ableton gives us).
    - IGUAL A TODOS: when a knob moves on one coro, every coro with IGUAL A TODOS on takes the same
      value. Each coro still has its own analysis (its own breaths and S's, at its own times).
    - CAPTURAR TODOS: arms every coro at once.

    It lives on the message thread (a timer compares the knobs 15 times a second), so the audio
    thread never waits for it. One list per running copy of the plugin binary = per Ableton set. */
class ChoirLink : private juce::Timer
{
public:
    ChoirLink() { startTimerHz (15); }
    ~ChoirLink() override { stopTimer(); }

    /** The knobs every coro shares (ids in the processor's parameter tree). */
    static constexpr int numShared = 6;
    static const char* sharedId (int i)
    {
        static const char* ids[numShared] = { "amount", "level", "breath", "speed", "ess", "listen" };
        return ids[i];
    }

    struct Listener
    {
        virtual ~Listener() = default;
        /** Called right before a coro leaves (its plugin was deleted), on the message thread. */
        virtual void choirLeaving (LevelProcessor*) = 0;
    };
    void addListener (Listener* l)    { listeners.add (l); }
    void removeListener (Listener* l) { listeners.remove (l); }

    void join (LevelProcessor* p)
    {
        const juce::ScopedLock sl (lock);
        members.addIfNotAlreadyThere (p);
        order.set (p, ++joinCounter);
    }

    void leave (LevelProcessor* p)
    {
        {
            const juce::ScopedLock sl (lock);
            members.removeAllInstancesOf (p);
            order.remove (p);
        }
        listeners.call ([p] (Listener& l) { l.choirLeaving (p); });
    }

    /** The coros in the order they were added to the song. */
    juce::Array<LevelProcessor*> getMembers() const
    {
        const juce::ScopedLock sl (lock);
        return members;
    }

    bool contains (LevelProcessor* p) const
    {
        const juce::ScopedLock sl (lock);
        return members.contains (p);
    }

    /** "Coro 3" when Ableton didn't tell us the track's name. */
    int numberOf (LevelProcessor* p) const
    {
        const juce::ScopedLock sl (lock);
        return members.indexOf (p) + 1;
    }

    /** Compare the knobs now (the timer does it by itself; the tests call it directly). */
    void syncNow();

    /** CAPTURAR TODOS / DETENER TODOS. */
    bool anyRecording() const;
    void captureAll();

private:
    void timerCallback() override { syncNow(); }

    juce::CriticalSection lock;
    juce::Array<LevelProcessor*> members;
    juce::HashMap<LevelProcessor*, int> order;
    int joinCounter = 0;
    juce::ListenerList<Listener> listeners;

    float group[numShared] {};
    bool haveGroup = false;
};
