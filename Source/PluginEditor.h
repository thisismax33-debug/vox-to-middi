#pragma once
#include "PluginProcessor.h"

namespace ui
{
const juce::Colour bg (0xff10151f), panel (0xff1a2130), line (0xff2d374b), acc (0xff7b8dff), hot (0xffff875f),
                   text (0xffe8ecf5), mute (0xff98a3b8);
}

class WaveView : public juce::Component
{
public:
    explicit WaveView (ShivakVoxProcessor& p) : proc (p) {}
    void paint (juce::Graphics& g) override;
private:
    ShivakVoxProcessor& proc;
};

class RollView : public juce::Component
{
public:
    explicit RollView (ShivakVoxProcessor& p) : proc (p) {}
    void paint (juce::Graphics& g) override;
private:
    ShivakVoxProcessor& proc;
};

class DragBox : public juce::Component
{
public:
    std::function<void()> onDragOut;
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent&) override { started = false; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! started && e.getDistanceFromDragStart() > 6) { started = true; if (onDragOut) onDragOut(); }
    }
private:
    bool started = false;
};

class ShivakVoxEditor : public juce::AudioProcessorEditor,
                        public juce::FileDragAndDropTarget,
                        private juce::Timer
{
public:
    explicit ShivakVoxEditor (ShivakVoxProcessor&);
    ~ShivakVoxEditor() override { stopTimer(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    struct Field { juce::Label label; juce::ComboBox box; };

    void timerCallback() override;
    void addField (Field& f, const juce::String& name, const juce::StringArray& items, int selectedId);
    void changed (bool reanalyse);
    void updateStatus();
    bool writeMidi (const juce::File& f);
    void importDialog();
    void saveDialog();
    void dragOut();
    void startPlay (int mode, int snd);

    ShivakVoxProcessor& proc;
    WaveView wave { proc };
    RollView roll { proc };
    DragBox dragBox;

    Field fSrc, fKey, fSnap, fMany, fGrid, fChord, fOct, fTune, fFeel;
    juce::Slider bpmSlider, fineSlider;
    juce::Label bpmLabel, fineLabel, status, title;
    juce::ToggleButton hostSync { "Use host tempo" };
    juce::TextButton recBtn { "REC" }, importBtn { "Import audio" }, vocalBtn { "Play vocal" }, notesBtn { "Play notes" },
                     guitarBtn { "Guitars" }, drumsBtn { "Drums" }, bothBtn { "Play both" }, stopBtn { "Stop" }, saveBtn { "Save .mid" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String message;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ShivakVoxEditor)
};
