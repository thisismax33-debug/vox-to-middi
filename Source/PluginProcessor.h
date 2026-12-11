#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Analysis.h"

class ShivakVoxProcessor : public juce::AudioProcessor
{
public:
    ShivakVoxProcessor();
    ~ShivakVoxProcessor() override = default;

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SHIVAKVOX"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    // recording / loading (message thread)
    void startRecording();
    void stopRecording();
    bool isRecording() const { return recording.load(); }
    bool loadFile (const juce::File&);
    void setTake (std::vector<float>&& samples);

    // analysis (message thread)
    void analyse();
    void rebuild();

    // preview playback: mode bit 1 = your take, bit 2 = detected notes
    void play (int mode, int soundIndex);
    void stopPlay() { playMode = 0; }
    bool isPlaying() const { return playMode.load() != 0; }
    double playSeconds() const { return (double) playPos.load() / sr; }

    vm::Settings S;
    vm::Frames F;
    std::vector<vm::RawNote> raw;
    vm::Result R;
    std::vector<float> take;
    double sr = 44100.0;
    int sound = 0;
    std::atomic<double> hostBpm { 0.0 };

private:
    juce::CriticalSection lock;
    std::vector<float> recBuf, previewBuf;
    std::atomic<bool> recording { false };
    std::atomic<int> recLen { 0 };
    std::atomic<int> playMode { 0 };
    std::atomic<juce::int64> playPos { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShivakVoxProcessor)
};
