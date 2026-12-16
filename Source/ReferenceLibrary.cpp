#include "ReferenceLibrary.h"
#include "dsp/LoudnessMeter.h"
#include "dsp/SpectrumCore.h"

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
}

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
                 && (int) e.spectrumDb.size() == SpectrumCore::kGridSize)
        {
            e.status = ReferenceEntry::Status::Ready;   // cached analysis is still valid
        }
        else
        {
            e.status = ReferenceEntry::Status::Pending;
            e.fileModTime = e.file.getLastModificationTime().toMilliseconds();
        }

        entries.push_back (e);
        updateDerivedLoudness();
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
        updateDerivedLoudness();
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
        updateDerivedLoudness();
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
        updateDerivedLoudness();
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

std::vector<ReferenceEntry> ReferenceLibrary::getEntries() const
{
    const juce::ScopedLock sl (entriesLock);
    return entries;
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
    // Copies [start, start + n) of a reference into dest (silence outside the file)
    void copyRange (const ReferenceAudio& audio, juce::AudioBuffer<float>& dest, juce::int64 start, int n)
    {
        const int chans = juce::jmin (2, dest.getNumChannels());
        for (int ch = 0; ch < chans; ++ch)
            dest.clear (ch, 0, n);

        const auto from = std::max<juce::int64> (start, 0);
        const auto to   = std::min<juce::int64> (start + n, audio.length);
        if (to <= from)
            return;

        for (int ch = 0; ch < chans; ++ch)
            dest.copyFrom (ch, (int) (from - start), audio.buffer, ch, (int) from, (int) (to - from));
    }
}

int ReferenceLibrary::readActive (juce::AudioBuffer<float>& dest, juce::int64 startSample, int numSamples)
{
    const juce::SpinLock::ScopedTryLockType tl (audioLock);
    if (! tl.isLocked())
    {
        dest.clear (0, numSamples);
        return -1;
    }

    if (activeAudio != nullptr)
        copyRange (*activeAudio, dest, startSample, numSamples);
    else
        dest.clear (0, numSamples);

    // Crossfade out the reference we just switched away from
    if (previousAudio != nullptr && ! previousFinished.load())
    {
        if (switchFadePos < switchFadeLength && switchScratch.getNumSamples() >= numSamples)
        {
            copyRange (*previousAudio, switchScratch, startSample, numSamples);
            for (int ch = 0; ch < juce::jmin (2, dest.getNumChannels()); ++ch)
            {
                auto* d = dest.getWritePointer (ch);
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

bool ReferenceLibrary::readAt (juce::AudioBuffer<float>& dest, juce::int64 startSample, int numSamples) const
{
    const juce::SpinLock::ScopedTryLockType tl (audioLock);
    if (! tl.isLocked() || activeAudio == nullptr)
        return false;
    copyRange (*activeAudio, dest, startSample, numSamples);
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
    bool needsAnalysis = false;
    {
        const juce::ScopedLock sl (entriesLock);
        const auto it = std::find_if (entries.begin(), entries.end(), [id] (const ReferenceEntry& e) { return e.id == id; });
        if (it == entries.end())
            return;
        file = it->file;
        needsAnalysis = it->status == ReferenceEntry::Status::Pending;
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
    if (needsAnalysis)
    {
        ReferenceEntry result;
        analyse (decoded, reader->sampleRate, result);
        result.lengthSeconds = (double) length / reader->sampleRate;

        const juce::ScopedLock sl (entriesLock);
        for (auto& e : entries)
            if (e.id == id)
            {
                e.integratedLufs = result.integratedLufs;
                e.loudnessRange = result.loudnessRange;
                e.samplePeakDb = result.samplePeakDb;
                e.lengthSeconds = result.lengthSeconds;
                e.spectrumDb = result.spectrumDb;
                e.status = ReferenceEntry::Status::Ready;
            }
        updateDerivedLoudness();
    }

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
        updateDerivedLoudness();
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
            analyse (decoded, reader->sampleRate, result);
            result.lengthSeconds = (double) length / reader->sampleRate;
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
                e.integratedLufs = result.integratedLufs;
                e.loudnessRange = result.loudnessRange;
                e.samplePeakDb = result.samplePeakDb;
                e.lengthSeconds = result.lengthSeconds;
                e.spectrumDb = result.spectrumDb;
            }
        updateDerivedLoudness();
    }
    sendChangeMessage();
}

void ReferenceLibrary::analyse (const juce::AudioBuffer<float>& audio, double rate, ReferenceEntry& into)
{
    LoudnessMeter meter;
    meter.prepare (rate, 2);

    SpectrumCore spectrum;
    spectrum.prepare (rate);
    SpectrumAverage average;

    const int total = audio.getNumSamples() - kPadSamples;
    constexpr int chunk = 4096;
    for (int pos = 0; pos < total; pos += chunk)
    {
        const int n = std::min (chunk, total - pos);
        const float* ch[] = { audio.getReadPointer (0, pos), audio.getReadPointer (1, pos) };
        meter.process (ch, 2, n);
        spectrum.process (ch[0], ch[1], n, [&] (const SpectrumCore::Grid& p, float mean) { average.add (p, mean); });
    }

    if (! average.isEmpty())
    {
        SpectrumCore::Grid db;
        average.toDb (db);
        into.spectrumDb.assign (db.begin(), db.end());
    }

    const float lufs = meter.integrated();
    into.integratedLufs = lufs <= LoudnessMeter::kSilence ? std::numeric_limits<float>::quiet_NaN() : lufs;
    into.loudnessRange = meter.loudnessRange();
    into.samplePeakDb = meter.samplePeakDb();
}

void ReferenceLibrary::updateDerivedLoudness()
{
    const int id = activeId.load();
    float active = std::numeric_limits<float>::quiet_NaN();
    float quietest = std::numeric_limits<float>::quiet_NaN();

    for (auto& e : entries)
    {
        if (! e.hasLoudness())
            continue;
        if (e.id == id)
            active = e.integratedLufs;
        if (std::isnan (quietest) || e.integratedLufs < quietest)
            quietest = e.integratedLufs;
    }

    activeLufs.store (active);
    quietestLufs.store (quietest);
}

} // namespace lupp
