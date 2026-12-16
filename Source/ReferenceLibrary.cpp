#include "ReferenceLibrary.h"
#include "dsp/LoudnessMeter.h"
#include "dsp/TruePeak.h"

namespace lupp
{

namespace
{
    constexpr double kMaxLengthSeconds = 30.0 * 60.0;
    constexpr int kPadSamples = 64;   // headroom for the interpolator at the end of the file

    // Decodes a whole file into a stereo buffer (+ zero padding at the end).
    bool decodeStereo (juce::AudioFormatReader& reader, juce::AudioBuffer<float>& out, juce::int64& lengthOut)
    {
        const auto maxLen = (juce::int64) (kMaxLengthSeconds * reader.sampleRate);
        const auto len = std::min (reader.lengthInSamples, maxLen);
        if (len <= 0 || len > std::numeric_limits<int>::max() - kPadSamples)
            return false;

        out.setSize (2, (int) len + kPadSamples, false, true, false);
        out.clear();

        if (reader.numChannels == 1)
        {
            reader.read (&out, 0, (int) len, 0, true, false);
            out.copyFrom (1, 0, out, 0, 0, (int) len);
        }
        else
        {
            reader.read (&out, 0, (int) len, 0, true, true);
        }

        lengthOut = len;
        return true;
    }

    // --- compact serialisation helpers --------------------------------------
    juce::String floatsToBase64 (const float* data, size_t count)
    {
        return juce::MemoryBlock (data, count * sizeof (float)).toBase64Encoding();
    }

    juce::String historyToBase64 (const std::vector<float>& v)
    {
        std::vector<juce::int16> q (v.size());
        for (size_t i = 0; i < v.size(); ++i)
            q[i] = std::isnan (v[i]) ? std::numeric_limits<juce::int16>::min()
                                     : (juce::int16) juce::jlimit (-32000, 32000, (int) std::lround (v[i] * 100.0f));
        return juce::MemoryBlock (q.data(), q.size() * sizeof (juce::int16)).toBase64Encoding();
    }

    std::shared_ptr<const std::vector<float>> historyFromBase64 (const juce::String& s)
    {
        juce::MemoryBlock mb;
        if (s.isEmpty() || ! mb.fromBase64Encoding (s) || mb.getSize() % sizeof (juce::int16) != 0)
            return nullptr;
        const auto n = mb.getSize() / sizeof (juce::int16);
        auto v = std::make_shared<std::vector<float>> (n);
        const auto* q = static_cast<const juce::int16*> (mb.getData());
        for (size_t i = 0; i < n; ++i)
            (*v)[i] = q[i] == std::numeric_limits<juce::int16>::min() ? std::numeric_limits<float>::quiet_NaN() : (float) q[i] / 100.0f;
        return v;
    }
}

// ---------------------------------------------------------------------------
// ReferenceEntry state
// ---------------------------------------------------------------------------

juce::String profileToString (const Profile& profile)
{
    std::vector<float> all;
    all.reserve ((size_t) (Profile::kNumGrids * kSpectrumGridSize + 4));
    for (int g = 0; g < Profile::kNumGrids; ++g)
        all.insert (all.end(), profile.grid (g).begin(), profile.grid (g).end());
    all.push_back (profile.corrTotal);
    all.push_back (profile.panTotal);
    all.push_back (profile.widthTotal);
    all.push_back (profile.monoLossDb);
    return floatsToBase64 (all.data(), all.size());
}

std::shared_ptr<Profile> profileFromString (const juce::String& text, bool hasDynamics)
{
    juce::MemoryBlock mb;
    const size_t expected = sizeof (float) * (size_t) (Profile::kNumGrids * kSpectrumGridSize + 4);
    if (! mb.fromBase64Encoding (text) || mb.getSize() != expected)
        return nullptr;
    auto p = std::make_shared<Profile>();
    const auto* f = static_cast<const float*> (mb.getData());
    for (int g = 0; g < Profile::kNumGrids; ++g, f += kSpectrumGridSize)
        std::copy (f, f + kSpectrumGridSize, p->grid (g).begin());
    p->corrTotal = f[0]; p->panTotal = f[1]; p->widthTotal = f[2]; p->monoLossDb = f[3];
    p->hasDynamics = hasDynamics;
    return p;
}

juce::ValueTree ReferenceEntry::toValueTree() const
{
    juce::ValueTree t ("Reference");
    t.setProperty ("path", file.getFullPathName(), nullptr);
    t.setProperty ("lufs", hasLoudness() ? (double) integratedLufs : -1000.0, nullptr);
    t.setProperty ("lra", (double) loudnessRange, nullptr);
    t.setProperty ("peak", (double) samplePeakDb, nullptr);
    t.setProperty ("truePeak", (double) truePeakDb, nullptr);
    t.setProperty ("maxShort", (double) maxShortTerm, nullptr);
    t.setProperty ("length", lengthSeconds, nullptr);
    t.setProperty ("modTime", fileModTime, nullptr);
    t.setProperty ("visible", visible, nullptr);
    t.setProperty ("corridor", inCorridor, nullptr);
    t.setProperty ("loopStart", loopStart, nullptr);
    t.setProperty ("loopEnd", loopEnd, nullptr);
    for (int i = 0; i < kNumCues; ++i)
        t.setProperty ("cue" + juce::String (i), cues[(size_t) i], nullptr);

    if (profile != nullptr)
    {
        t.setProperty ("profile", profileToString (*profile), nullptr);
        t.setProperty ("profileHasDyn", profile->hasDynamics, nullptr);
    }
    if (shortTermHistory != nullptr) t.setProperty ("historyS", historyToBase64 (*shortTermHistory), nullptr);
    if (psrHistory != nullptr)       t.setProperty ("historyPsr", historyToBase64 (*psrHistory), nullptr);
    return t;
}

ReferenceEntry ReferenceEntry::fromValueTree (const juce::ValueTree& t)
{
    ReferenceEntry e;
    e.file = juce::File (t.getProperty ("path").toString());
    const double lufs = t.getProperty ("lufs", -1000.0);
    e.integratedLufs = lufs > -999.0 ? (float) lufs : std::numeric_limits<float>::quiet_NaN();
    e.loudnessRange = (float) (double) t.getProperty ("lra", 0.0);
    e.samplePeakDb = (float) (double) t.getProperty ("peak", -100.0);
    e.truePeakDb = (float) (double) t.getProperty ("truePeak", -100.0);
    e.maxShortTerm = (float) (double) t.getProperty ("maxShort", -100.0);
    e.lengthSeconds = t.getProperty ("length", 0.0);
    e.fileModTime = (juce::int64) t.getProperty ("modTime", 0);
    e.visible = t.getProperty ("visible", false);
    e.inCorridor = t.getProperty ("corridor", true);
    e.loopStart = t.getProperty ("loopStart", 0.0);
    e.loopEnd = t.getProperty ("loopEnd", 0.0);
    for (int i = 0; i < kNumCues; ++i)
        e.cues[(size_t) i] = t.getProperty ("cue" + juce::String (i), -1.0);

    e.profile = profileFromString (t.getProperty ("profile").toString(), t.getProperty ("profileHasDyn", false));
    e.shortTermHistory = historyFromBase64 (t.getProperty ("historyS").toString());
    e.psrHistory = historyFromBase64 (t.getProperty ("historyPsr").toString());
    return e;
}

// ---------------------------------------------------------------------------
// Analysis
// ---------------------------------------------------------------------------

void ReferenceLibrary::analyse (const juce::AudioBuffer<float>& audio, int total, double rate, ReferenceEntry& into)
{
    LoudnessMeter meter;
    meter.prepare (rate, 2);
    TruePeakMeter tp;
    tp.prepare (rate);
    SpectrumCore spectrum;
    spectrum.prepare (rate);
    SpectrumAverage average;

    auto shortTerm = std::make_shared<std::vector<float>>();
    auto psr = std::make_shared<std::vector<float>>();
    std::array<float, 30> peakWindow {};   // true peak per 100 ms, last 3 s
    int peakPos = 0;

    const int chunk = (int) std::lround (rate * 0.1);   // one loudness sub-block
    int64_t lastCount = 0;
    float maxShort = LoudnessMeter::kSilence;

    for (int pos = 0; pos < total; pos += chunk)
    {
        const int n = std::min (chunk, total - pos);
        const float* ch[] = { audio.getReadPointer (0, pos), audio.getReadPointer (1, pos) };
        meter.process (ch, 2, n);
        tp.process (ch, 2, n);
        spectrum.process (ch[0], ch[1], n, [&] (const BandSums& s, float mean) { average.add (s, mean); });

        while (lastCount < meter.subBlockCount())
        {
            ++lastCount;
            peakWindow[(size_t) peakPos] = tp.takeWindowPeak();
            peakPos = (peakPos + 1) % (int) peakWindow.size();

            const float s = meter.shortTerm();
            const bool valid = s > -69.9f;
            shortTerm->push_back (valid ? s : std::numeric_limits<float>::quiet_NaN());
            const float pk = *std::max_element (peakWindow.begin(), peakWindow.end());
            psr->push_back (valid && pk > 0.0f ? TruePeakMeter::toDb (pk) - s : std::numeric_limits<float>::quiet_NaN());
            if (valid) maxShort = std::max (maxShort, s);
        }
    }

    const float lufs = meter.integrated();
    into.integratedLufs = lufs <= LoudnessMeter::kSilence ? std::numeric_limits<float>::quiet_NaN() : lufs;
    into.loudnessRange = meter.loudnessRange();
    into.samplePeakDb = meter.samplePeakDb();
    into.truePeakDb = tp.maxDb();
    into.maxShortTerm = maxShort;
    into.lengthSeconds = (double) total / rate;
    into.shortTermHistory = shortTerm;
    into.psrHistory = psr;
    into.profile = average.isEmpty() ? nullptr : std::make_shared<Profile> (average.toProfile());
    into.overview = makeOverview (audio, total, rate);
}

std::shared_ptr<const WaveformOverview> ReferenceLibrary::makeOverview (const juce::AudioBuffer<float>& audio, int total, double rate)
{
    auto o = std::make_shared<WaveformOverview>();
    o->bucketSeconds = 0.01;
    const int bucket = juce::jmax (1, (int) std::lround (rate * o->bucketSeconds));
    const int buckets = (total + bucket - 1) / bucket;
    o->minimum.resize ((size_t) buckets);
    o->maximum.resize ((size_t) buckets);
    const float* l = audio.getReadPointer (0);
    const float* r = audio.getReadPointer (1);
    for (int b = 0; b < buckets; ++b)
    {
        float lo = 0.0f, hi = 0.0f;
        const int end = std::min (total, (b + 1) * bucket);
        for (int i = b * bucket; i < end; ++i)
        {
            const float m = 0.5f * (l[i] + r[i]);
            lo = std::min (lo, m);
            hi = std::max (hi, m);
        }
        o->minimum[(size_t) b] = lo;
        o->maximum[(size_t) b] = hi;
    }
    return o;
}

void ReferenceLibrary::copyResults (const ReferenceEntry& from, ReferenceEntry& to)
{
    to.integratedLufs = from.integratedLufs;
    to.loudnessRange = from.loudnessRange;
    to.samplePeakDb = from.samplePeakDb;
    to.truePeakDb = from.truePeakDb;
    to.maxShortTerm = from.maxShortTerm;
    to.lengthSeconds = from.lengthSeconds;
    to.profile = from.profile;
    to.shortTermHistory = from.shortTermHistory;
    to.psrHistory = from.psrHistory;
    to.overview = from.overview;
}

// ---------------------------------------------------------------------------

ReferenceLibrary::ReferenceLibrary (juce::AudioFormatManager& formats)
    : juce::Thread ("L.U.P.P reference loader"),
      formatManager (formats)
{
    startThread (juce::Thread::Priority::low);
}

ReferenceLibrary::~ReferenceLibrary()
{
    signalThreadShouldExit();
    notify();
    stopThread (4000);
}

// ---------------------------------------------------------------------------
// Message thread API
// ---------------------------------------------------------------------------

void ReferenceLibrary::setHostSampleRate (double rate)
{
    if (rate <= 0.0 || juce::approximatelyEqual (rate, hostRate.load()))
        return;

    hostRate.store (rate);
    {
        const juce::ScopedLock sl (entriesLock);
        updateDerived();
    }
    reloadRequested.store (true);
    notify();
}

int ReferenceLibrary::addFiles (const juce::StringArray& paths)
{
    int added = 0;
    int firstNewId = 0;
    {
        const juce::ScopedLock sl (entriesLock);
        for (auto& p : paths)
        {
            if ((int) entries.size() >= kMaxReferences)
                break;

            juce::File f (p);
            if (! f.existsAsFile())
                continue;

            const bool duplicate = std::any_of (entries.begin(), entries.end(),
                                                [&] (const ReferenceEntry& e) { return e.file == f; });
            if (duplicate)
                continue;

            ReferenceEntry e;
            e.id = nextId++;
            e.file = f;
            e.name = f.getFileNameWithoutExtension();
            e.fileModTime = f.getLastModificationTime().toMilliseconds();
            entries.push_back (e);

            if (firstNewId == 0) firstNewId = e.id;
            ++added;
        }
    }

    if (added > 0)
    {
        if (activeId.load() == 0)
            setActive (firstNewId);
        notify();
        sendChangeMessage();
    }
    return added;
}

void ReferenceLibrary::restoreEntry (const ReferenceEntry& cached)
{
    {
        const juce::ScopedLock sl (entriesLock);
        if ((int) entries.size() >= kMaxReferences)
            return;

        ReferenceEntry e = cached;
        e.id = nextId++;
        e.name = e.file.getFileNameWithoutExtension();

        if (! e.file.existsAsFile())
        {
            e.status = ReferenceEntry::Status::Error;
            e.error = "File not found";
        }
        else if (e.fileModTime != 0
                 && e.fileModTime == e.file.getLastModificationTime().toMilliseconds()
                 && ! std::isnan (e.integratedLufs)
                 && e.profile != nullptr && e.shortTermHistory != nullptr && e.psrHistory != nullptr)
        {
            e.status = ReferenceEntry::Status::Ready;   // cached analysis is still valid
        }
        else
        {
            e.status = ReferenceEntry::Status::Pending;
            e.fileModTime = e.file.getLastModificationTime().toMilliseconds();
        }

        entries.push_back (e);
        updateDerived();
    }
    notify();
    sendChangeMessage();
}

void ReferenceLibrary::removeEntry (int id)
{
    {
        const juce::ScopedLock sl (entriesLock);
        const auto it = std::find_if (entries.begin(), entries.end(), [id] (const ReferenceEntry& e) { return e.id == id; });
        if (it == entries.end())
            return;

        const auto index = (size_t) std::distance (entries.begin(), it);
        entries.erase (it);

        if (activeId.load() == id)
        {
            const int newActive = entries.empty() ? 0 : entries[std::min (index, entries.size() - 1)].id;
            setActive (newActive);   // entriesLock is re-entrant
        }
        updateDerived();
    }
    sendChangeMessage();
}

void ReferenceLibrary::moveEntry (int id, int newIndex)
{
    {
        const juce::ScopedLock sl (entriesLock);
        const auto it = std::find_if (entries.begin(), entries.end(), [id] (const ReferenceEntry& e) { return e.id == id; });
        if (it == entries.end())
            return;

        auto e = *it;
        entries.erase (it);
        newIndex = juce::jlimit (0, (int) entries.size(), newIndex);
        entries.insert (entries.begin() + newIndex, e);
    }
    sendChangeMessage();
}

void ReferenceLibrary::clear()
{
    {
        const juce::ScopedLock sl (entriesLock);
        entries.clear();
        updateDerived();
    }
    setActive (0);
    sendChangeMessage();
}

void ReferenceLibrary::setActive (int id)
{
    if (id != 0 && id == activeId.load())
        return;   // already selected

    activeId.store (id);

    // The old reference keeps playing until the new one is decoded; the loader then
    // swaps them and the audio thread crossfades. With nothing selected, fade out now.
    if (id == 0)
    {
        std::shared_ptr<ReferenceAudio> toFree;
        {
            const juce::SpinLock::ScopedLockType sl (audioLock);
            toFree = std::move (previousAudio);
            previousAudio = std::move (activeAudio);
            activeAudio = nullptr;
            switchFadePos = 0;
            previousFinished.store (false);
        }
        activeLength.store (0);
        toFree.reset();   // freed on the message thread, never on the audio thread
    }

    {
        const juce::ScopedLock sl (entriesLock);
        updateDerived();
    }

    reloadRequested.store (true);
    notify();
    sendChangeMessage();
}

bool ReferenceLibrary::setVisible (int id, bool shouldBeVisible)
{
    {
        const juce::ScopedLock sl (entriesLock);
        if (shouldBeVisible)
        {
            const int active = activeId.load();
            const auto shown = std::count_if (entries.begin(), entries.end(),
                                              [&] (const ReferenceEntry& e) { return e.visible && e.id != active && e.id != id; });
            if (id != active && shown >= kMaxExtraVisible)
                return false;
        }
        for (auto& e : entries)
            if (e.id == id) e.visible = shouldBeVisible;
    }
    sendChangeMessage();
    return true;
}

void ReferenceLibrary::setInCorridor (int id, bool inCorridor)
{
    {
        const juce::ScopedLock sl (entriesLock);
        for (auto& e : entries)
            if (e.id == id) e.inCorridor = inCorridor;
    }
    sendChangeMessage();
}

void ReferenceLibrary::setCue (int id, int cueIndex, double seconds)
{
    if (! juce::isPositiveAndBelow (cueIndex, ReferenceEntry::kNumCues))
        return;
    {
        const juce::ScopedLock sl (entriesLock);
        for (auto& e : entries)
            if (e.id == id)
                e.cues[(size_t) cueIndex] = seconds < 0.0 ? -1.0 : juce::jmin (seconds, e.lengthSeconds > 0.0 ? e.lengthSeconds : seconds);
    }
    sendChangeMessage();
}

void ReferenceLibrary::setLoop (int id, double startSeconds, double endSeconds)
{
    {
        const juce::ScopedLock sl (entriesLock);
        for (auto& e : entries)
            if (e.id == id)
            {
                if (endSeconds < startSeconds) std::swap (startSeconds, endSeconds);
                const double maxLen = e.lengthSeconds > 0.0 ? e.lengthSeconds : endSeconds;
                e.loopStart = juce::jlimit (0.0, maxLen, startSeconds);
                e.loopEnd = juce::jlimit (0.0, maxLen, endSeconds);
            }
        updateDerived();
    }
    sendChangeMessage();
}

void ReferenceLibrary::relink (int id, const juce::File& newFile)
{
    if (! newFile.existsAsFile())
        return;
    bool wasActive = false;
    {
        const juce::ScopedLock sl (entriesLock);
        for (auto& e : entries)
            if (e.id == id)
            {
                e.file = newFile;
                e.name = newFile.getFileNameWithoutExtension();
                e.status = ReferenceEntry::Status::Pending;
                e.error.clear();
                e.fileModTime = newFile.getLastModificationTime().toMilliseconds();
                e.profile = nullptr;
                e.shortTermHistory = nullptr;
                e.psrHistory = nullptr;
                e.overview = nullptr;
                e.integratedLufs = std::numeric_limits<float>::quiet_NaN();
                wasActive = e.id == activeId.load();
            }
        updateDerived();
    }
    if (wasActive)
        reloadRequested.store (true);
    notify();
    sendChangeMessage();
}

std::vector<ReferenceEntry> ReferenceLibrary::getEntries() const
{
    const juce::ScopedLock sl (entriesLock);
    return entries;
}

std::optional<ReferenceEntry> ReferenceLibrary::getActiveEntry() const
{
    const juce::ScopedLock sl (entriesLock);
    for (auto& e : entries)
        if (e.id == activeId.load())
            return e;
    return std::nullopt;
}

bool ReferenceLibrary::isActiveLoaded() const
{
    const juce::SpinLock::ScopedLockType sl (audioLock);
    return activeAudio != nullptr && activeAudio->entryId == activeId.load();
}

// ---------------------------------------------------------------------------
// Audio thread
// ---------------------------------------------------------------------------

void ReferenceLibrary::prepareAudio (double sampleRate, int maxBlockSize)
{
    const juce::SpinLock::ScopedLockType sl (audioLock);
    switchScratch.setSize (2, juce::jmax (1, maxBlockSize), false, true, false);
    switchFadeLength = juce::jmax (32, (int) std::lround (sampleRate * 0.01));   // 10 ms
}

namespace
{
    // Copies [start, start + n) of a reference into dest at destOffset (silence outside the file)
    void copyRange (const ReferenceAudio& audio, juce::AudioBuffer<float>& dest, juce::int64 start, int n, int destOffset)
    {
        const int chans = juce::jmin (2, dest.getNumChannels());
        for (int ch = 0; ch < chans; ++ch)
            dest.clear (ch, destOffset, n);

        const auto from = std::max<juce::int64> (start, 0);
        const auto to   = std::min<juce::int64> (start + n, audio.length);
        if (to <= from)
            return;

        for (int ch = 0; ch < chans; ++ch)
            dest.copyFrom (ch, destOffset + (int) (from - start), audio.buffer, ch, (int) from, (int) (to - from));
    }
}

int ReferenceLibrary::readActive (juce::AudioBuffer<float>& dest, juce::int64 startSample, int numSamples, int destOffset)
{
    const juce::SpinLock::ScopedTryLockType tl (audioLock);
    if (! tl.isLocked())
    {
        for (int ch = 0; ch < juce::jmin (2, dest.getNumChannels()); ++ch)
            dest.clear (ch, destOffset, numSamples);
        return -1;
    }

    if (activeAudio != nullptr)
        copyRange (*activeAudio, dest, startSample, numSamples, destOffset);
    else
        for (int ch = 0; ch < juce::jmin (2, dest.getNumChannels()); ++ch)
            dest.clear (ch, destOffset, numSamples);

    // Crossfade out the reference we just switched away from
    if (previousAudio != nullptr && ! previousFinished.load())
    {
        if (switchFadePos < switchFadeLength && switchScratch.getNumSamples() >= numSamples)
        {
            copyRange (*previousAudio, switchScratch, startSample, numSamples, 0);
            for (int ch = 0; ch < juce::jmin (2, dest.getNumChannels()); ++ch)
            {
                auto* d = dest.getWritePointer (ch, destOffset);
                const auto* p = switchScratch.getReadPointer (ch);
                for (int i = 0; i < numSamples; ++i)
                {
                    const float w = juce::jlimit (0.0f, 1.0f, (float) (switchFadePos + i) / (float) switchFadeLength);
                    d[i] = d[i] * w + p[i] * (1.0f - w);
                }
            }
            switchFadePos += numSamples;
        }
        if (switchFadePos >= switchFadeLength || switchScratch.getNumSamples() < numSamples)
            previousFinished.store (true);   // the loader thread frees it
    }

    return activeAudio != nullptr ? activeAudio->entryId : 0;
}

bool ReferenceLibrary::readAt (juce::AudioBuffer<float>& dest, juce::int64 startSample, int numSamples, int destOffset) const
{
    const juce::SpinLock::ScopedTryLockType tl (audioLock);
    if (! tl.isLocked() || activeAudio == nullptr)
        return false;
    copyRange (*activeAudio, dest, startSample, numSamples, destOffset);
    return true;
}

void ReferenceLibrary::releaseFinishedPrevious()
{
    if (! previousFinished.load())
        return;

    std::shared_ptr<ReferenceAudio> toFree;
    {
        const juce::SpinLock::ScopedLockType sl (audioLock);
        if (! previousFinished.load())
            return;
        toFree = std::move (previousAudio);
        previousAudio = nullptr;
        previousFinished.store (false);
    }
    toFree.reset();
}

// ---------------------------------------------------------------------------
// Background thread
// ---------------------------------------------------------------------------

void ReferenceLibrary::run()
{
    while (! threadShouldExit())
    {
        releaseFinishedPrevious();

        if (reloadRequested.exchange (false))
        {
            loadActive();
            continue;
        }

        bool hasPending = false;
        {
            const juce::ScopedLock sl (entriesLock);
            hasPending = std::any_of (entries.begin(), entries.end(),
                                      [] (const ReferenceEntry& e) { return e.status == ReferenceEntry::Status::Pending; });
        }

        if (hasPending)
            analysePending();
        else
            wait (100);
    }
}

std::unique_ptr<juce::AudioFormatReader> ReferenceLibrary::openReader (const juce::File& f)
{
    return std::unique_ptr<juce::AudioFormatReader> (formatManager.createReaderFor (f));
}

void ReferenceLibrary::loadActive()
{
    const int id = activeId.load();
    const double rate = hostRate.load();
    if (id == 0 || rate <= 0.0)
        return;

    juce::File file;
    bool needsAnalysis = false, needsOverview = false;
    {
        const juce::ScopedLock sl (entriesLock);
        const auto it = std::find_if (entries.begin(), entries.end(), [id] (const ReferenceEntry& e) { return e.id == id; });
        if (it == entries.end())
            return;
        file = it->file;
        needsAnalysis = it->status == ReferenceEntry::Status::Pending;
        needsOverview = it->overview == nullptr;
        if (needsAnalysis)
            it->status = ReferenceEntry::Status::Analysing;
    }
    sendChangeMessage();

    auto fail = [&] (const juce::String& msg)
    {
        const juce::ScopedLock sl (entriesLock);
        for (auto& e : entries)
            if (e.id == id) { e.status = ReferenceEntry::Status::Error; e.error = msg; }
        sendChangeMessage();
    };

    auto reader = openReader (file);
    if (reader == nullptr) { fail ("Can't read file"); return; }

    juce::AudioBuffer<float> decoded;
    juce::int64 length = 0;
    if (! decodeStereo (*reader, decoded, length)) { fail ("Empty or over 30 min"); return; }

    // Analyse at the file's own rate (more accurate than after resampling)
    if (needsAnalysis || needsOverview)
    {
        ReferenceEntry result;
        if (needsAnalysis)
            analyse (decoded, (int) length, reader->sampleRate, result);
        else
            result.overview = makeOverview (decoded, (int) length, reader->sampleRate);

        const juce::ScopedLock sl (entriesLock);
        for (auto& e : entries)
            if (e.id == id)
            {
                if (needsAnalysis)
                {
                    copyResults (result, e);
                    e.status = ReferenceEntry::Status::Ready;
                }
                else
                {
                    e.overview = result.overview;
                }
            }
        updateDerived();
    }
    sendChangeMessage();

    if (threadShouldExit() || activeId.load() != id)
        return;

    auto audio = std::make_shared<ReferenceAudio>();
    audio->entryId = id;
    audio->sampleRate = rate;

    juce::int64 outLength = length;
    if (juce::approximatelyEqual (reader->sampleRate, rate))
    {
        audio->buffer = std::move (decoded);
    }
    else
    {
        const double ratio = reader->sampleRate / rate;   // input samples per output sample
        outLength = (juce::int64) std::llround ((double) length / ratio);
        audio->buffer.setSize (2, (int) outLength + kPadSamples, false, true, false);
        audio->buffer.clear();

        for (int ch = 0; ch < 2; ++ch)
        {
            juce::WindowedSincInterpolator interp;
            interp.process (ratio, decoded.getReadPointer (ch), audio->buffer.getWritePointer (ch), (int) outLength);
            if (threadShouldExit() || activeId.load() != id) return;
        }
    }

    if (activeId.load() != id || ! juce::approximatelyEqual (hostRate.load(), rate))
        return;   // something changed while we were working; the reload flag is already set

    audio->length = outLength;
    std::shared_ptr<ReferenceAudio> toFree;
    {
        const juce::SpinLock::ScopedLockType sl (audioLock);
        toFree = std::move (previousAudio);          // an older fade that never finished
        previousAudio = std::move (activeAudio);     // crossfaded out by the audio thread
        activeAudio = std::move (audio);
        switchFadePos = 0;
        previousFinished.store (previousAudio == nullptr);
        activeLength.store (outLength);
    }
    toFree.reset();   // freed on this thread, never on the audio thread

    {
        const juce::ScopedLock sl (entriesLock);
        updateDerived();
    }
    sendChangeMessage();
}

void ReferenceLibrary::analysePending()
{
    int id = 0;
    juce::File file;
    {
        const juce::ScopedLock sl (entriesLock);
        for (auto& e : entries)
            if (e.status == ReferenceEntry::Status::Pending)
            {
                id = e.id;
                file = e.file;
                e.status = ReferenceEntry::Status::Analysing;
                break;
            }
    }
    if (id == 0)
        return;
    sendChangeMessage();

    ReferenceEntry result;
    result.status = ReferenceEntry::Status::Error;

    if (auto reader = openReader (file))
    {
        juce::AudioBuffer<float> decoded;
        juce::int64 length = 0;
        if (decodeStereo (*reader, decoded, length))
        {
            analyse (decoded, (int) length, reader->sampleRate, result);
            result.status = ReferenceEntry::Status::Ready;
        }
        else result.error = "Empty or over 30 min";
    }
    else result.error = "Can't read file";

    {
        const juce::ScopedLock sl (entriesLock);
        for (auto& e : entries)
            if (e.id == id)
            {
                e.status = result.status;
                e.error = result.error;
                copyResults (result, e);
            }
        updateDerived();
    }
    sendChangeMessage();
}

void ReferenceLibrary::updateDerived()
{
    const int id = activeId.load();
    const double rate = hostRate.load();
    float active = std::numeric_limits<float>::quiet_NaN();
    float activeTp = -100.0f;
    float quietest = std::numeric_limits<float>::quiet_NaN();
    juce::int64 ls = 0, le = 0;

    for (auto& e : entries)
    {
        if (e.id == id)
        {
            if (e.hasLoop() && rate > 0.0)
            {
                ls = (juce::int64) std::llround (e.loopStart * rate);
                le = (juce::int64) std::llround (e.loopEnd * rate);
            }
            if (e.hasLoudness())
            {
                active = e.integratedLufs;
                activeTp = e.truePeakDb;
            }
        }
        if (e.hasLoudness() && (std::isnan (quietest) || e.integratedLufs < quietest))
            quietest = e.integratedLufs;
    }

    activeLufs.store (active);
    activeTruePeak.store (activeTp);
    quietestLufs.store (quietest);
    loopStartSamples.store (ls);
    loopEndSamples.store (le);
}

} // namespace lupp
