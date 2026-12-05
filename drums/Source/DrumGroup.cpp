#include "DrumGroup.h"
#include "PluginProcessor.h"

namespace
{
    constexpr double minRecordedSeconds = 1.0;

    juce::String onsetsToString (const std::vector<DrumEngine::Onset>& v)
    {
        juce::String s;
        s.preallocateBytes (v.size() * 14);
        for (size_t i = 0; i < v.size(); ++i)
        {
            if (i > 0) s << ',';
            s << juce::String (v[i].pos) << ':' << juce::String (v[i].strengthDb, 1) << ':' << juce::String (v[i].pos - v[i].cut);
        }
        return s;
    }

    std::vector<DrumEngine::Onset> onsetsFromString (const juce::String& s)
    {
        std::vector<DrumEngine::Onset> v;
        juce::StringArray parts;
        parts.addTokens (s, ",", {});
        for (auto& p : parts)
            if (p.isNotEmpty())
            {
                juce::StringArray f;
                f.addTokens (p, ":", {});
                DrumEngine::Onset o;
                o.pos = f[0].getLargeIntValue();
                o.strengthDb = f[1].getFloatValue();
                o.cut = f.size() > 2 ? o.pos - f[2].getLargeIntValue() : 0;
                v.push_back (o);
            }
        return v;
    }

    juce::String safeFileName (juce::String s)
    {
        s = juce::File::createLegalFileName (s.trim());
        return s.isEmpty() ? juce::String ("Pista") : s;
    }
}

DrumGroup& DrumGroup::get()
{
    static DrumGroup g;
    return g;
}

void DrumGroup::add (DrumsProcessor* p)
{
    const std::lock_guard<std::mutex> l (lock);
    members.push_back (p);
}

void DrumGroup::remove (DrumsProcessor* p)
{
    const std::lock_guard<std::mutex> l (lock);
    members.erase (std::remove (members.begin(), members.end(), p), members.end());
}

std::vector<DrumsProcessor*> DrumGroup::getMembers()
{
    const std::lock_guard<std::mutex> l (lock);
    return members;
}

int DrumGroup::size()
{
    const std::lock_guard<std::mutex> l (lock);
    return (int) members.size();
}

void DrumGroup::reportTempo (double newBpm, double ppq, juce::int64 sample, double sampleRate)
{
    if (newBpm <= 1.0) return;
    bpm.store (newBpm);
    anchorPpq.store (ppq);
    anchorSample.store (sample);
    rate.store (sampleRate);
    haveTempo.store (true);
}

DrumEngine::Grid DrumGroup::currentGrid() const
{
    DrumEngine::Grid g;
    g.bpm = bpm.load();
    g.anchorPpq = anchorPpq.load();
    g.anchorSample = anchorSample.load();
    g.sampleRate = rate.load();
    g.division = division.load();
    g.feel = feel.load();
    return g;
}

void DrumGroup::setAmount (float percent) { amount.store (juce::jlimit (0.0f, 100.0f, percent)); }

void DrumGroup::setDivision (int d)
{
    if ((d == 4 || d == 8 || d == 16 || d == 32) && d != division.load()) { pushUndo(); division.store (d); }
}

void DrumGroup::setFeel (int f)
{
    if (f >= 0 && f <= 2 && f != feel.load()) { pushUndo(); feel.store (f); }
}

//==============================================================================
DrumGroup::Snapshot DrumGroup::snapshot() const
{
    Snapshot s;
    s.amount = amount.load();
    s.division = division.load();
    s.feel = feel.load();
    const std::lock_guard<std::mutex> l (resultLock);
    s.onsets = onsets;
    s.manual = manual;
    s.grid = grid;
    s.regionStart = regionStart;
    s.regionEnd = regionEnd;
    s.regionRate = regionRate;
    s.sessionId = sessionId;
    return s;
}

void DrumGroup::restore (const Snapshot& s)
{
    amount.store (s.amount);
    division.store (s.division);
    feel.store (s.feel);
    {
        const std::lock_guard<std::mutex> l (resultLock);
        onsets = s.onsets;
        manual = s.manual;
        grid = s.grid;
        regionStart = s.regionStart;
        regionEnd = s.regionEnd;
        regionRate = s.regionRate;
        sessionId = s.sessionId;
    }
    ++manualVersion;
    if (s.onsets.empty())
    {
        publish (nullptr);                       // back to before the first ALINEAR
        stage = Stage::idle;
    }
    else
    {
        stage = Stage::ready;
        forceRebuild = true;
        tick();
    }
}

void DrumGroup::pushUndo()
{
    auto s = snapshot();
    const std::lock_guard<std::mutex> ul (undoLock);
    undoStack.push_back (std::move (s));
    if (undoStack.size() > 50) undoStack.erase (undoStack.begin());
    redoStack.clear();
}

bool DrumGroup::undo()
{
    if (busy.load()) return false;
    Snapshot s;
    {
        const std::lock_guard<std::mutex> ul (undoLock);
        if (undoStack.empty()) return false;
        s = std::move (undoStack.back());
        undoStack.pop_back();
    }
    auto now = snapshot();
    {
        const std::lock_guard<std::mutex> ul (undoLock);
        redoStack.push_back (std::move (now));
    }
    restore (s);
    return true;
}

bool DrumGroup::redo()
{
    if (busy.load()) return false;
    Snapshot s;
    {
        const std::lock_guard<std::mutex> ul (undoLock);
        if (redoStack.empty()) return false;
        s = std::move (redoStack.back());
        redoStack.pop_back();
    }
    auto now = snapshot();
    {
        const std::lock_guard<std::mutex> ul (undoLock);
        undoStack.push_back (std::move (now));
    }
    restore (s);
    return true;
}

bool DrumGroup::canUndo() const { const std::lock_guard<std::mutex> ul (undoLock); return ! undoStack.empty(); }
bool DrumGroup::canRedo() const { const std::lock_guard<std::mutex> ul (undoLock); return ! redoStack.empty(); }

std::shared_ptr<const DrumEngine::EditMap> DrumGroup::getMap() const
{
    const std::lock_guard<std::mutex> l (resultLock);
    return map;
}

juce::String DrumGroup::getSessionId() const
{
    const std::lock_guard<std::mutex> l (resultLock);
    return sessionId;
}

juce::File DrumGroup::getLastExportFolder() const
{
    const std::lock_guard<std::mutex> l (resultLock);
    return lastExport;
}

juce::File DrumGroup::captureFileFor (const juce::String& session, const juce::String& uid) const
{
    auto f = DrumsProcessor::dataFolder().getChildFile ("Capturas").getChildFile (session).getChildFile (uid + ".wav");
    // Songs saved before the rename keep their recordings in the old folder.
    auto old = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Pimp My Drums")
                   .getChildFile ("Capturas").getChildFile (session).getChildFile (uid + ".wav");
    return (! f.existsAsFile() && old.existsAsFile()) ? old : f;
}

//==============================================================================
void DrumGroup::installOn (DrumsProcessor* p, std::shared_ptr<const DrumEngine::EditMap> m)
{
    if (m == nullptr || ! m->isValid() || ! juce::approximatelyEqual (p->getRate(), m->sampleRate))
    {
        p->removeMap();
        return;
    }
    const auto& cap = p->getCapture();
    auto shapesL = DrumEngine::measureCrossfadeShapes (*m, [&cap] (juce::int64 i) { return cap.get (0, i); });
    auto shapesR = DrumEngine::measureCrossfadeShapes (*m, [&cap] (juce::int64 i) { return cap.get (1, i); });
    p->installMap (m, std::move (shapesL), std::move (shapesR));
}

void DrumGroup::publish (std::shared_ptr<const DrumEngine::EditMap> m)
{
    {
        const std::lock_guard<std::mutex> l (resultLock);
        map = m;
    }
    const std::lock_guard<std::mutex> l (lock);
    for (auto* p : members)
        installOn (p, m);
    ++generation;
}

void DrumGroup::align()
{
    if (busy.exchange (true)) return;
    stage = Stage::analysing;
    fail = Fail::none;
    progress = 0.02;

    auto before = snapshot();
    pool.addJob ([this, before]
    {
        auto failWith = [this] (Fail f) { fail = f; stage = Stage::failed; busy = false; };
        DrumEngine::Activity activity;

        std::vector<std::vector<DrumEngine::Onset>> perTrack, followers;
        juce::int64 r0 = std::numeric_limits<juce::int64>::max(), r1 = 0;
        double sr = 0.0;
        {
            std::unique_lock<std::mutex> l (lock);
            std::vector<DrumsProcessor*> guides;
            for (auto* p : members)
                if (p->isGuide()) guides.push_back (p);
            if (guides.empty()) { l.unlock(); failWith (Fail::noGuide); return; }

            sr = guides.front()->getRate();
            for (auto* g : guides)
                if (g->getCapture().hasAudio() && juce::approximatelyEqual (g->getRate(), sr))
                {
                    r0 = std::min (r0, g->getCapture().firstSample());
                    r1 = std::max (r1, g->getCapture().endSample());
                }
            if (sr <= 0.0 || r1 <= r0 || (double) (r1 - r0) < sr * minRecordedSeconds)
            {
                l.unlock(); failWith (Fail::nothingRecorded); return;
            }
            if (! haveTempo.load()) { l.unlock(); failWith (Fail::noTempo); return; }

            // Find the hits on every guide track.
            std::vector<float> mono ((size_t) (r1 - r0));
            int done = 0;
            for (auto* g : guides)
            {
                if (! juce::approximatelyEqual (g->getRate(), sr)) continue;
                const auto& cap = g->getCapture();
                for (juce::int64 i = r0; i < r1; ++i)
                    mono[(size_t) (i - r0)] = cap.getMono (i);
                auto hits = DrumEngine::detectOnsets (mono.data(), r1 - r0, sr);
                for (auto& h : hits) h.pos += r0;
                perTrack.push_back (std::move (hits));
                progress = 0.1 + 0.4 * (double) ++done / (double) guides.size();
            }

            // How busy every microphone is, to put the cuts where the whole kit is quiet.
            activity = DrumEngine::makeActivity (r0, r1);
            done = 0;
            for (auto* p : members)
            {
                if (! juce::approximatelyEqual (p->getRate(), sr)) continue;
                const auto& cap = p->getCapture();
                DrumEngine::addTrackActivity (activity, [&cap] (juce::int64 i) { return cap.getMono (i); });
                if (! p->isGuide())
                {
                    for (juce::int64 i = r0; i < r1; ++i)
                        mono[(size_t) (i - r0)] = cap.getMono (i);
                    auto hits = DrumEngine::detectOnsets (mono.data(), r1 - r0, sr);
                    for (auto& h : hits) h.pos += r0;
                    followers.push_back (std::move (hits));
                }
                progress = 0.5 + 0.3 * (double) ++done / (double) juce::jmax<size_t> (1, members.size());
            }
        }

        auto merged = DrumEngine::mergeOnsets (perTrack, sr);
        if (merged.empty()) { failWith (Fail::noHits); return; }
        DrumEngine::addLeadingHits (merged, followers, sr);
        DrumEngine::chooseCuts (merged, activity, sr);
        activity = {};

        auto g = currentGrid();
        g.sampleRate = sr;
        auto m = std::make_shared<const DrumEngine::EditMap> (
            DrumEngine::buildMap (merged, g, amount.load() / 100.0f, r0, r1, sr));
        progress = 0.8;

        {
            const std::lock_guard<std::mutex> l (resultLock);
            onsets = std::move (merged);
            manual.clear();                      // a new ALINEAR starts from scratch
            ++manualVersion;
            grid = g;
            regionStart = r0;
            regionEnd = r1;
            regionRate = sr;
            sessionId = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S");
        }
        {
            const std::lock_guard<std::mutex> ul (undoLock);
            undoStack.push_back (before);
            if (undoStack.size() > 50) undoStack.erase (undoStack.begin());
            redoStack.clear();
        }
        publish (m);
        stage = Stage::ready;
        progress = 1.0;
        busy = false;

        // Keep the recordings so the edit is still there when the song is opened again.
        const auto session = getSessionId();
        const std::lock_guard<std::mutex> l (lock);
        for (auto* p : members)
        {
            const auto file = captureFileFor (session, p->getUid());
            file.getParentDirectory().createDirectory();
            file.deleteFile();
            std::unique_ptr<juce::OutputStream> os (file.createOutputStream().release());
            if (os == nullptr) continue;
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), p->getRate(), 2, 24, {}, 0));
            if (w == nullptr) continue;
            os.release();
            const auto& cap = p->getCapture();
            const auto from = std::min (r0, cap.firstSample()), to = std::max (r1, cap.endSample());
            // First sample of the file = song position 'from' (stored in the file name list).
            std::vector<float> l2 (8192), r2 (8192);
            for (juce::int64 pos = from; pos < to; pos += 8192)
            {
                const int n = (int) std::min<juce::int64> (8192, to - pos);
                for (int i = 0; i < n; ++i) { l2[(size_t) i] = cap.get (0, pos + i); r2[(size_t) i] = cap.get (1, pos + i); }
                const float* ch[] = { l2.data(), r2.data() };
                w->writeFromFloatArrays (ch, 2, n);
            }
            w.reset();
            file.getSiblingFile (p->getUid() + ".pos").replaceWithText (juce::String (from));
        }
    });
}

void DrumGroup::launchRebuild()
{
    if (busy.exchange (true)) return;
    pool.addJob ([this]
    {
        std::vector<DrumEngine::Onset> o;
        DrumEngine::ManualTargets hand;
        DrumEngine::Grid g;
        juce::int64 r0, r1;
        double sr;
        int version;
        {
            const std::lock_guard<std::mutex> l (resultLock);
            o = onsets; hand = manual; g = grid; r0 = regionStart; r1 = regionEnd; sr = regionRate;
            version = manualVersion.load();
        }
        g.division = division.load();
        g.feel = feel.load();
        auto built = DrumEngine::buildMap (o, g, amount.load() / 100.0f, r0, r1, sr, &hand);
        built.manualVersion = version;
        auto m = std::make_shared<const DrumEngine::EditMap> (std::move (built));
        {
            const std::lock_guard<std::mutex> l (resultLock);
            grid = g;
        }
        publish (m);
        busy = false;
    });
}

void DrumGroup::tick()
{
    if (busy.load() || stage.load() != Stage::ready) return;
    if (forceRebuild.exchange (false)) { launchRebuild(); return; }
    auto m = getMap();
    if (m == nullptr) return;
    if (! juce::approximatelyEqual (m->amount, amount.load() / 100.0f) || m->grid.division != division.load() || m->grid.feel != feel.load()
        || m->manualVersion != manualVersion.load())
        launchRebuild();
}

void DrumGroup::setManualTarget (juce::int64 key, juce::int64 target)
{
    pushUndo();
    {
        const std::lock_guard<std::mutex> l (resultLock);
        manual[key] = target;
    }
    ++manualVersion;
    tick();
}

void DrumGroup::clearManualTarget (juce::int64 key)
{
    {
        const std::lock_guard<std::mutex> l (resultLock);
        if (manual.find (key) == manual.end()) return;
    }
    pushUndo();
    {
        const std::lock_guard<std::mutex> l (resultLock);
        manual.erase (key);
    }
    ++manualVersion;
    tick();
}

void DrumGroup::exportWavs()
{
    if (exporting.exchange (true)) return;
    pool.addJob ([this]
    {
        auto m = getMap();
        juce::int64 end = 0;
        {
            const std::lock_guard<std::mutex> l (resultLock);
            end = regionEnd;
        }
        const auto folder = DrumsProcessor::dataFolder().getChildFile (
            "Exportado " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S"));
        folder.createDirectory();

        const std::lock_guard<std::mutex> l (lock);
        int index = 0;
        for (auto* p : members)
        {
            ++index;
            const auto trackEnd = std::max (end, p->getCapture().endSample());
            if (trackEnd <= 0) continue;
            const auto name = juce::String (index).paddedLeft ('0', 2) + " " + safeFileName (p->getTrackName()) + ".wav";
            const auto file = folder.getChildFile (name);
            std::unique_ptr<juce::OutputStream> os (file.createOutputStream().release());
            if (os == nullptr) continue;
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), p->getRate(), 2, 24, {}, 0));
            if (w == nullptr) continue;
            os.release();
            std::vector<float> lb (16384), rb (16384);
            for (juce::int64 pos = 0; pos < trackEnd; pos += 16384)
            {
                const int n = (int) std::min<juce::int64> (16384, trackEnd - pos);
                p->renderOffline (pos, n, lb.data(), rb.data());
                const float* ch[] = { lb.data(), rb.data() };
                w->writeFromFloatArrays (ch, 2, n);
            }
        }
        {
            const std::lock_guard<std::mutex> rl (resultLock);
            lastExport = folder;
        }
        exporting = false;
       #if ! JUCE_LINUX
        juce::MessageManager::callAsync ([folder] { folder.startAsProcess(); });
       #endif
    });
}

//==============================================================================
void DrumGroup::writeState (juce::XmlElement& xml) const
{
    const std::lock_guard<std::mutex> l (resultLock);
    xml.setAttribute ("amount", (double) amount.load());
    xml.setAttribute ("division", division.load());
    xml.setAttribute ("feel", feel.load());
    if (map == nullptr || sessionId.isEmpty()) return;
    xml.setAttribute ("session", sessionId);
    xml.setAttribute ("regionStart", juce::String (regionStart));
    xml.setAttribute ("regionEnd", juce::String (regionEnd));
    xml.setAttribute ("regionRate", regionRate);
    xml.setAttribute ("gridBpm", grid.bpm);
    xml.setAttribute ("gridPpq", grid.anchorPpq);
    xml.setAttribute ("gridSample", juce::String (grid.anchorSample));
    xml.setAttribute ("onsets", onsetsToString (onsets));
    {
        juce::StringArray parts;
        for (auto& [k, t] : manual) parts.add (juce::String (k) + ":" + juce::String (t));
        xml.setAttribute ("manual", parts.joinIntoString (","));
    }
}

void DrumGroup::restoreState (const juce::XmlElement& xml)
{
    const auto session = xml.getStringAttribute ("session");
    if (session.isEmpty()) return;
    if (getSessionId() == session) return;          // another copy already restored it
    if (stage.load() == Stage::ready && getMap() != nullptr) return; // a newer edit exists

    amount.store ((float) xml.getDoubleAttribute ("amount", 100.0));
    { const int d = xml.getIntAttribute ("division", 16); if (d == 4 || d == 8 || d == 16 || d == 32) division.store (d); }
    feel.store (juce::jlimit (0, 2, xml.getIntAttribute ("feel", 0)));

    DrumEngine::Grid g;
    g.bpm = xml.getDoubleAttribute ("gridBpm", 120.0);
    g.anchorPpq = xml.getDoubleAttribute ("gridPpq", 0.0);
    g.anchorSample = xml.getStringAttribute ("gridSample").getLargeIntValue();
    g.sampleRate = xml.getDoubleAttribute ("regionRate", 44100.0);
    g.division = division.load();
    g.feel = feel.load();
    const auto r0 = xml.getStringAttribute ("regionStart").getLargeIntValue();
    const auto r1 = xml.getStringAttribute ("regionEnd").getLargeIntValue();
    auto o = onsetsFromString (xml.getStringAttribute ("onsets"));
    if (r1 <= r0 || o.empty() || g.sampleRate <= 0.0) return;
    DrumEngine::ManualTargets hand;
    for (auto& part : juce::StringArray::fromTokens (xml.getStringAttribute ("manual"), ",", ""))
        if (part.containsChar (':'))
            hand[part.upToFirstOccurrenceOf (":", false, false).getLargeIntValue()] = part.fromFirstOccurrenceOf (":", false, false).getLargeIntValue();

    const int version = ++manualVersion;
    auto built = DrumEngine::buildMap (o, g, amount.load() / 100.0f, r0, r1, g.sampleRate, &hand);
    built.manualVersion = version;
    auto m = std::make_shared<const DrumEngine::EditMap> (std::move (built));
    {
        const std::lock_guard<std::mutex> l (resultLock);
        onsets = std::move (o);
        manual = std::move (hand);
        grid = g;
        regionStart = r0;
        regionEnd = r1;
        regionRate = g.sampleRate;
        sessionId = session;
        map = m;
    }
    stage = Stage::ready;
    ++generation;
}

void DrumGroup::loadCaptureInBackground (DrumsProcessor* p, juce::String session)
{
    const auto file = captureFileFor (session, p->getUid());
    if (! file.existsAsFile()) return;
    const auto from = file.getSiblingFile (p->getUid() + ".pos").loadFileAsString().getLargeIntValue();
    pool.addJob ([this, p, file, from]
    {
        {
            // The copy might have been removed meanwhile.
            const std::lock_guard<std::mutex> l (lock);
            if (std::find (members.begin(), members.end(), p) == members.end()) return;

            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
            if (r == nullptr) return;
            juce::AudioBuffer<float> buf (2, 32768);
            auto& cap = p->getCapture();
            for (juce::int64 pos = 0; pos < r->lengthInSamples; pos += 32768)
            {
                const int n = (int) std::min<juce::int64> (32768, r->lengthInSamples - pos);
                r->read (&buf, 0, n, pos, true, true);
                cap.writeOffline (from + pos, buf.getReadPointer (0), buf.getReadPointer (r->numChannels > 1 ? 1 : 0), n);
            }
        }
        trackLoaded (p);
    });
}

void DrumGroup::trackLoaded (DrumsProcessor* p)
{
    auto m = getMap();
    const std::lock_guard<std::mutex> l (lock);
    if (std::find (members.begin(), members.end(), p) != members.end())
        installOn (p, m);
    ++generation;
}

//==============================================================================
DrumsProcessor* DrumGroup::referenceTrack()
{
    const std::lock_guard<std::mutex> l (lock);
    for (auto* p : members)
        if (p->isGuide()) return p;
    return members.empty() ? nullptr : members.front();
}

DrumGroup::PhaseReading DrumGroup::measurePhase (DrumsProcessor& track, DrumsProcessor& reference)
{
    PhaseReading r;
    const auto end = std::min (track.getPhaseWritePos(), reference.getPhaseWritePos());
    if (end < 0) return r;
    const int window = juce::jlimit (256, DrumsProcessor::phaseRingSize / 2,
                                     (int) (0.35 * track.getRate() / DrumsProcessor::phaseDecimation));
    double xyO = 0, xxO = 0, yyO = 0, xyI = 0, xxI = 0, yyI = 0;
    for (juce::int64 i = end - window; i < end; ++i)
    {
        float ti, to, ri, ro;
        if (! track.readPhase (i, ti, to) || ! reference.readPhase (i, ri, ro)) continue;
        xyO += (double) to * ro; xxO += (double) to * to; yyO += (double) ro * ro;
        xyI += (double) ti * ri; xxI += (double) ti * ti; yyI += (double) ri * ri;
    }
    constexpr double silent = 1.0e-7;
    if (xxO < silent || yyO < silent || xxI < silent || yyI < silent) return r;
    r.valid = true;
    r.out = (float) (xyO / std::sqrt (xxO * yyO));
    r.orig = (float) (xyI / std::sqrt (xxI * yyI));
    return r;
}

//==============================================================================
bool DrumGroup::waitUntilIdle (int timeoutMs)
{
    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
    while (juce::Time::getMillisecondCounter() < end)
    {
        tick();
        if (! busy.load() && ! exporting.load() && pool.getNumJobs() == 0) return true;
        juce::Thread::sleep (10);
    }
    return false;
}

void DrumGroup::resetForTests()
{
    pool.removeAllJobs (true, 20000);
    const std::lock_guard<std::mutex> l (resultLock);
    onsets.clear();
    manual.clear();
    map.reset();
    sessionId = {};
    {
        const std::lock_guard<std::mutex> ul (undoLock);
        undoStack.clear();
        redoStack.clear();
    }
    stage = Stage::idle;
    fail = Fail::none;
    busy = false;
    exporting = false;
    haveTempo = false;
}
