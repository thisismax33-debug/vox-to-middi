#include "PluginEditor.h"

//==============================================================================
void WaveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (ui::bg); g.fillRoundedRectangle (b, 8.0f);
    auto& x = proc.take;
    if (x.empty()) { g.setColour (ui::mute); g.setFont (14.0f); g.drawText ("Your take: press REC and sing, or import audio.", getLocalBounds().reduced (10, 0), juce::Justification::centredLeft); return; }
    float pk = 1e-6f;
    for (size_t i = 0; i < x.size(); i += 7) pk = std::max (pk, std::fabs (x[i]));
    const int w = getWidth(), h = getHeight();
    const size_t step = std::max<size_t> (1, x.size() / (size_t) w);
    g.setColour (ui::mute);
    for (int i = 0; i < w; ++i)
    {
        float mx = 0;
        for (size_t j = 0; j < step; j += std::max<size_t> (1, step / 24))
            if ((size_t) i * step + j < x.size()) mx = std::max (mx, std::fabs (x[(size_t) i * step + j]));
        const float hh = std::max (1.0f, mx / pk * (h - 10));
        g.fillRect ((float) i, (h - hh) / 2, 1.0f, hh);
    }
    if (proc.isPlaying())
    {
        g.setColour (ui::hot);
        g.fillRect ((float) (proc.playSeconds() / ((double) x.size() / proc.sr) * w), 0.0f, 2.0f, (float) h);
    }
}

void RollView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (ui::bg); g.fillRoundedRectangle (b, 8.0f);
    auto& notes = proc.R.notes;
    if (notes.empty())
    {
        g.setColour (ui::mute); g.setFont (14.0f);
        g.drawText (proc.take.empty() ? "Notes will appear here." : "No notes found. Try 'high' in Catch every note, or switch the source.",
                    getLocalBounds().reduced (10, 8), juce::Justification::topLeft);
        return;
    }
    double lo, hi; vm::pitchRange (notes, lo, hi);
    const double W = getWidth(), H = getHeight();
    double total = (double) proc.take.size() / proc.sr;
    for (auto& n : notes) total = std::max (total, n.t + n.d);
    total = std::max (total, 0.1);
    const double rh = H / (hi - lo + 1);

    g.setColour (ui::line);
    for (int p = (int) std::ceil (lo); p <= (int) hi; ++p) g.drawHorizontalLine ((int) ((hi - p) * rh + rh), 0.0f, (float) W);
    g.setFont (11.0f);
    g.setColour (ui::mute);
    for (int p = (int) std::ceil (lo); p <= (int) hi; ++p)
        if (vm::mod12 (p) == 0 || p == (int) std::ceil (lo))
            g.drawText (juce::String (vm::noteNames[vm::mod12 (p)]) + juce::String (p / 12 - 1), 3, (int) ((hi - p) * rh), 36, (int) rh, juce::Justification::centredLeft);

    for (auto& n : notes)
        for (size_t i = 0; i < n.ps.size(); ++i)
        {
            g.setColour (ui::acc.withAlpha (i ? 0.5f : 1.0f));
            g.fillRoundedRectangle ((float) (n.t / total * W), (float) ((hi - n.ps[i]) * rh + 1), (float) std::max (3.0, n.d / total * W - 1), (float) (rh - 2), 3.0f);
        }

    g.setColour (ui::hot);
    for (size_t i = 0; i < proc.F.m.size(); ++i)
    {
        const double q = proc.F.m[i];
        if (std::isnan (q)) continue;
        const double p = q + 12 * proc.S.octave;
        if (p < lo || p > hi + 1) continue;
        g.fillRect ((float) (((double) i * proc.F.hop + proc.F.off) / total * W), (float) ((hi - p) * rh + rh / 2), 2.0f, 2.0f);
    }
    g.setColour (ui::bg); g.setFont (10.0f);
    for (auto& n : notes)
    {
        const double ww = n.d / total * W;
        if (ww > 20 && rh > 9)
            g.drawText (vm::noteNames[vm::mod12 (n.ps[0])], (int) (n.t / total * W) + 3, (int) ((hi - n.ps[0]) * rh), 30, (int) rh, juce::Justification::centredLeft);
    }
    if (proc.isPlaying())
    {
        g.setColour (ui::hot);
        g.fillRect ((float) (proc.playSeconds() / total * W), 0.0f, 2.0f, (float) H);
    }
}

void DragBox::paint (juce::Graphics& g)
{
    g.setColour (ui::acc); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
    g.setColour (ui::bg); g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    g.drawText ("Drag MIDI to your track", getLocalBounds(), juce::Justification::centred);
}

//==============================================================================
ShivakVoxEditor::ShivakVoxEditor (ShivakVoxProcessor& p) : juce::AudioProcessorEditor (&p), proc (p)
{
    setSize (900, 780);
    proc.S.bpm = 120.0;

    title.setText ("SHIVAKVOX  -  voice to MIDI", juce::dontSendNotification);
    title.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    title.setColour (juce::Label::textColourId, ui::text);
    addAndMakeVisible (title); addAndMakeVisible (wave); addAndMakeVisible (roll); addAndMakeVisible (dragBox);

    juce::StringArray keys { "Auto" };
    for (int r = 0; r < 12; ++r) { keys.add (juce::String (vm::noteNames[r]) + " maj"); keys.add (juce::String (vm::noteNames[r]) + " min"); }
    juce::StringArray chords;
    for (auto* c : vm::chordNames) chords.add (c);

    addField (fSrc,  "Source",           { "voice", "instrument" }, 1);
    addField (fKey,  "Key",              keys, 1);
    addField (fSnap, "Note snap",        { "off", "soft", "perfect" }, 1);
    addField (fMany, "Catch every note", { "low", "mid", "high" }, 2);
    addField (fGrid, "Timing grid",      { "off", "1/8", "1/16", "1/32" }, 1);
    addField (fChord,"Chord",            chords, 1);
    addField (fOct,  "Octave",           { "-1", "0", "+1" }, 2);
    addField (fTune, "Tuning",           { "off", "auto" }, 1);
    addField (fFeel, "Feel",             { "natural", "tight" }, 1);

    for (auto* s : { &bpmSlider, &fineSlider })
    {
        s->setSliderStyle (juce::Slider::LinearHorizontal);
        s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 20);
        addAndMakeVisible (s);
    }
    bpmSlider.setRange (40, 240, 1); bpmSlider.setValue (120, juce::dontSendNotification);
    fineSlider.setRange (-50, 50, 1); fineSlider.setValue (0, juce::dontSendNotification);
    bpmSlider.onValueChange = [this] { proc.S.bpm = bpmSlider.getValue(); changed (false); };
    fineSlider.onValueChange = [this] { proc.S.fineCents = fineSlider.getValue(); changed (false); };
    for (auto* l : { &bpmLabel, &fineLabel }) { l->setColour (juce::Label::textColourId, ui::mute); l->setFont (13.0f); addAndMakeVisible (l); }
    bpmLabel.setText ("Tempo (BPM) - used by the timing grid and the MIDI file", juce::dontSendNotification);
    fineLabel.setText ("Fine tune (cents)", juce::dontSendNotification);
    hostSync.setToggleState (true, juce::dontSendNotification);
    hostSync.setColour (juce::ToggleButton::textColourId, ui::mute);
    addAndMakeVisible (hostSync);

    status.setColour (juce::Label::textColourId, ui::text);
    status.setFont (14.0f);
    addAndMakeVisible (status);

    for (auto* b : { &recBtn, &importBtn, &vocalBtn, &notesBtn, &guitarBtn, &drumsBtn, &bothBtn, &stopBtn, &saveBtn })
    {
        b->setColour (juce::TextButton::buttonColourId, ui::panel);
        b->setColour (juce::TextButton::buttonOnColourId, ui::acc);
        b->setColour (juce::TextButton::textColourOffId, ui::text);
        b->setColour (juce::TextButton::textColourOnId, ui::bg);
        addAndMakeVisible (b);
    }
    recBtn.setColour (juce::TextButton::buttonColourId, ui::hot);
    recBtn.setColour (juce::TextButton::textColourOffId, ui::bg);

    recBtn.onClick = [this]
    {
        if (proc.isRecording()) { proc.stopRecording(); message = "Done. Check the notes, then drag the MIDI onto a track."; }
        else { proc.startRecording(); message = "Recording... press the button again to stop."; }
        changed (false);
    };
    importBtn.onClick = [this] { importDialog(); };
    vocalBtn.onClick = [this] { if (! proc.take.empty()) proc.play (1, proc.sound); };
    notesBtn.onClick = [this] { startPlay (2, 0); };
    guitarBtn.onClick = [this] { startPlay (2, 1); };
    drumsBtn.onClick = [this] { startPlay (2, 2); };
    bothBtn.onClick = [this] { startPlay (3, proc.sound); };
    stopBtn.onClick = [this] { proc.stopPlay(); };
    saveBtn.onClick = [this] { saveDialog(); };
    dragBox.onDragOut = [this] { dragOut(); };

    message = "Press REC and sing, or import audio.";
    startTimerHz (30);
}

void ShivakVoxEditor::addField (Field& f, const juce::String& name, const juce::StringArray& items, int selectedId)
{
    f.label.setText (name, juce::dontSendNotification);
    f.label.setColour (juce::Label::textColourId, ui::mute);
    f.label.setFont (13.0f);
    f.box.addItemList (items, 1);
    f.box.setSelectedId (selectedId, juce::dontSendNotification);
    f.box.onChange = [this, &f]
    {
        auto& S = proc.S;
        const int i = f.box.getSelectedId() - 1;
        if (&f == &fSrc) S.voice = (i == 0);
        else if (&f == &fKey) S.keyIndex = i - 1;
        else if (&f == &fSnap) S.snap = i;
        else if (&f == &fMany) S.many = i;
        else if (&f == &fGrid) S.grid = i;
        else if (&f == &fChord) S.chord = i;
        else if (&f == &fOct) S.octave = i - 1;
        else if (&f == &fTune) S.tuneAuto = (i == 1);
        else if (&f == &fFeel) S.natural = (i == 0);
        changed (&f == &fSrc);
    };
    addAndMakeVisible (f.label);
    addAndMakeVisible (f.box);
}

void ShivakVoxEditor::changed (bool reanalyse)
{
    if (! proc.take.empty() && ! proc.isRecording())
    {
        proc.stopPlay();
        if (reanalyse) proc.analyse(); else proc.rebuild();
    }
    updateStatus();
    wave.repaint(); roll.repaint();
}

void ShivakVoxEditor::updateStatus()
{
    juce::String s = message;
    if (! proc.take.empty() && ! proc.R.notes.empty() && ! proc.isRecording())
    {
        s = "Key: " + juce::String (vm::noteNames[proc.R.key.root]) + (proc.R.key.minor ? " minor" : " major")
            + (proc.S.keyIndex < 0 ? " (auto)" : "") + "  -  " + juce::String ((int) proc.R.notes.size()) + " notes";
        if (std::fabs (proc.R.tuneInfo) > 0.03) s += "  -  tuning corrected by " + juce::String (std::abs ((int) std::lround (proc.R.tuneInfo * 100))) + " cents";
        s += ".  Orange dots = the pitch the plugin heard.";
    }
    status.setText (s, juce::dontSendNotification);
}

void ShivakVoxEditor::startPlay (int mode, int snd)
{
    if (proc.take.empty()) { message = "Record or import a take first."; updateStatus(); return; }
    proc.play (mode, snd);
}

void ShivakVoxEditor::timerCallback()
{
    const double hb = proc.hostBpm.load();
    if (hostSync.getToggleState() && hb > 20 && std::fabs (hb - bpmSlider.getValue()) >= 1.0)
        bpmSlider.setValue (juce::jlimit (40.0, 240.0, std::round (hb)), juce::sendNotificationSync);

    recBtn.setButtonText (proc.isRecording() ? "STOP" : "REC");
    notesBtn.setToggleState (proc.isPlaying() && proc.sound == 0, juce::dontSendNotification);
    guitarBtn.setToggleState (proc.isPlaying() && proc.sound == 1, juce::dontSendNotification);
    drumsBtn.setToggleState (proc.isPlaying() && proc.sound == 2, juce::dontSendNotification);
    if (proc.isPlaying() || proc.isRecording()) { wave.repaint(); roll.repaint(); }
}

bool ShivakVoxEditor::writeMidi (const juce::File& f)
{
    if (proc.R.notes.empty()) return false;
    auto mf = vm::makeMidi (proc.R.notes, proc.S.bpm, proc.sound);
    f.deleteFile();
    if (auto os = f.createOutputStream()) { mf.writeTo (*os); return true; }
    return false;
}

void ShivakVoxEditor::dragOut()
{
    if (proc.R.notes.empty()) { message = "Record or import a take first."; updateStatus(); return; }
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SHIVAKVOX");
    dir.createDirectory();
    auto f = dir.getChildFile ("take-" + juce::String (juce::Time::getCurrentTime().toMilliseconds() % 1000000) + ".mid");
    if (writeMidi (f))
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, &dragBox);
}

void ShivakVoxEditor::saveDialog()
{
    if (proc.R.notes.empty()) { message = "Record or import a take first."; updateStatus(); return; }
    chooser = std::make_unique<juce::FileChooser> ("Save MIDI file", juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("take.mid"), "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f != juce::File()) { message = writeMidi (f) ? "Saved " + f.getFileName() : "Could not save the file."; updateStatus(); }
                          });
}

void ShivakVoxEditor::importDialog()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose an audio file", juce::File(), "*.wav;*.mp3;*.flac;*.aif;*.aiff");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this] (const juce::FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f != juce::File()) filesDropped ({ f.getFullPathName() }, 0, 0);
                          });
}

void ShivakVoxEditor::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.isEmpty()) return;
    message = proc.loadFile (juce::File (files[0])) ? "Done. Check the notes, then drag the MIDI onto a track." : "Could not read that audio file.";
    changed (false);
}

void ShivakVoxEditor::paint (juce::Graphics& g) { g.fillAll (ui::bg); }

void ShivakVoxEditor::resized()
{
    auto r = getLocalBounds().reduced (14);
    title.setBounds (r.removeFromTop (34));
    wave.setBounds (r.removeFromTop (84)); r.removeFromTop (8);
    roll.setBounds (r.removeFromTop (230)); r.removeFromTop (8);

    auto row = r.removeFromTop (34);
    const int bw = row.getWidth() / 6;
    vocalBtn.setBounds (row.removeFromLeft (bw).reduced (3, 0));
    notesBtn.setBounds (row.removeFromLeft (bw).reduced (3, 0));
    guitarBtn.setBounds (row.removeFromLeft (bw).reduced (3, 0));
    drumsBtn.setBounds (row.removeFromLeft (bw).reduced (3, 0));
    bothBtn.setBounds (row.removeFromLeft (bw).reduced (3, 0));
    stopBtn.setBounds (row.reduced (3, 0));
    r.removeFromTop (8);

    Field* fs[9] = { &fSrc, &fKey, &fSnap, &fMany, &fGrid, &fChord, &fOct, &fTune, &fFeel };
    const int cw = r.getWidth() / 3;
    for (int i = 0; i < 9; ++i)
    {
        juce::Rectangle<int> cell (r.getX() + (i % 3) * cw, r.getY() + (i / 3) * 52, cw, 52);
        cell = cell.reduced (4, 0);
        fs[i]->label.setBounds (cell.removeFromTop (18));
        fs[i]->box.setBounds (cell.removeFromTop (28));
    }
    r.removeFromTop (3 * 52 + 4);
    bpmLabel.setBounds (r.removeFromTop (18)); bpmSlider.setBounds (r.removeFromTop (24).withTrimmedRight (cw)); 
    hostSync.setBounds (bpmSlider.getRight() + 10, bpmSlider.getY(), 200, 24);
    fineLabel.setBounds (r.removeFromTop (18)); fineSlider.setBounds (r.removeFromTop (24).withTrimmedRight (cw));
    r.removeFromTop (6);

    auto bar = r.removeFromBottom (46);
    importBtn.setBounds (bar.removeFromLeft (120).reduced (0, 4));
    recBtn.setBounds (bar.removeFromLeft (80).reduced (6, 2));
    saveBtn.setBounds (bar.removeFromRight (100).reduced (0, 4));
    dragBox.setBounds (bar.removeFromRight (220).reduced (4, 4));
    status.setBounds (bar.reduced (6, 0));
}
