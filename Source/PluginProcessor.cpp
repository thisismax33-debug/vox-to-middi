#include "PluginProcessor.h"
#include "PluginEditor.h"

ShivakVoxProcessor::ShivakVoxProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

void ShivakVoxProcessor::prepareToPlay (double s, int)
{
    sr = s;
    recBuf.assign ((size_t) (s * 180.0), 0.0f);   // up to 3 minutes per recording
    recLen = 0;
}

bool ShivakVoxProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto& o = l.getMainOutputChannelSet();
    if (o != juce::AudioChannelSet::mono() && o != juce::AudioChannelSet::stereo()) return false;
    return o == l.getMainInputChannelSet();
}

void ShivakVoxProcessor::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = b.getNumSamples(), nin = getTotalNumInputChannels(), nout = getTotalNumOutputChannels();

    if (auto* ph = getPlayHead())
        if (auto pi = ph->getPosition())
            if (auto bpm = pi->getBpm())
                hostBpm = *bpm;

    if (recording.load())
    {
        int len = recLen.load();
        const int cap = (int) recBuf.size();
        for (int i = 0; i < n && len < cap; ++i)
        {
            float s = 0;
            for (int c = 0; c < nin; ++c) s += b.getReadPointer (c)[i];
            recBuf[(size_t) len++] = nin > 0 ? s / (float) nin : 0.0f;
        }
        recLen = len;
    }

    b.clear();   // this plugin is a converter: it does not pass the input through

    const int mode = playMode.load();
    if (mode == 0) return;
    const juce::ScopedTryLock tl (lock);
    if (! tl.isLocked()) return;

    float* out[2] = { nullptr, nullptr };
    for (int c = 0; c < std::min (2, nout); ++c) out[c] = b.getWritePointer (c);
    const juce::int64 pos = playPos.load();
    bool any = false;
    for (int i = 0; i < n; ++i)
    {
        const juce::int64 k = pos + i;
        float s = 0;
        if ((mode & 1) && k < (juce::int64) take.size())       { s += take[(size_t) k]; any = true; }
        if ((mode & 2) && k < (juce::int64) previewBuf.size()) { s += previewBuf[(size_t) k]; any = true; }
        for (auto* o : out) if (o != nullptr) o[i] += s;
    }
    playPos = pos + n;
    if (! any) playMode = 0;
}

void ShivakVoxProcessor::startRecording()
{
    stopPlay();
    recLen = 0;
    recording = true;
}

void ShivakVoxProcessor::stopRecording()
{
    recording = false;
    const int len = std::min (recLen.load(), (int) recBuf.size());
    if (len > (int) (sr * 0.3))
        setTake (std::vector<float> (recBuf.begin(), recBuf.begin() + len));
}

bool ShivakVoxProcessor::loadFile (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr || r->lengthInSamples < 100) return false;

    const int len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (180.0 * r->sampleRate));
    juce::AudioBuffer<float> t ((int) r->numChannels, len);
    r->read (&t, 0, len, 0, true, true);
    std::vector<float> mono ((size_t) len, 0.0f);
    for (int c = 0; c < t.getNumChannels(); ++c)
        for (int i = 0; i < len; ++i)
            mono[(size_t) i] += t.getSample (c, i) / (float) t.getNumChannels();

    if (std::abs (r->sampleRate - sr) > 1.0)   // resample to the host rate (linear)
    {
        const double ratio = r->sampleRate / sr;
        const int nl = (int) ((double) len / ratio);
        std::vector<float> rs ((size_t) std::max (1, nl));
        for (int i = 0; i < nl; ++i)
        {
            const double x = i * ratio; const int k = (int) x; const float fr = (float) (x - k);
            const float a = mono[(size_t) std::min (k, len - 1)], b = mono[(size_t) std::min (k + 1, len - 1)];
            rs[(size_t) i] = a + (b - a) * fr;
        }
        mono = std::move (rs);
    }
    setTake (std::move (mono));
    return true;
}

void ShivakVoxProcessor::setTake (std::vector<float>&& s)
{
    stopPlay();
    { const juce::ScopedLock l (lock); take = std::move (s); }
    analyse();
}

void ShivakVoxProcessor::analyse()
{
    F = vm::analyzeFrames (take.data(), (int) take.size(), sr, S.voice);
    rebuild();
}

void ShivakVoxProcessor::rebuild()
{
    raw = vm::segment (F, S);
    R = vm::buildNotes (raw, S);
}

void ShivakVoxProcessor::play (int mode, int soundIndex)
{
    stopPlay();
    sound = soundIndex;
    std::vector<float> pv;
    if ((mode & 2) && ! R.notes.empty())
    {
        auto buf = vm::renderPreview (R.notes, soundIndex, sr, (double) take.size() / sr);
        pv.assign (buf.getReadPointer (0), buf.getReadPointer (0) + buf.getNumSamples());
    }
    { const juce::ScopedLock l (lock); previewBuf = std::move (pv); }
    playPos = 0;
    playMode = mode;
}

juce::AudioProcessorEditor* ShivakVoxProcessor::createEditor() { return new ShivakVoxEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ShivakVoxProcessor(); }
