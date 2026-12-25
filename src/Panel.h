#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "TapeMachine.h"

struct DeckLook : juce::LookAndFeel_V4
{
    DeckLook();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
};

struct VuMeter : juce::Component
{
    void set (float average, float peak);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override { over = false; repaint(); }
    float needle = 0;
    bool over = false;
};

struct Strip : juce::Component
{
    Strip (tape::TapeMachine::Track&, int number);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh (bool recording);
    tape::TapeMachine::Track& track;
    int number;
    VuMeter vu;
    juce::Label name;
    juce::TextButton arm { "REC" }, mute { "M" }, solo { "S" };
    juce::Slider pan, fader;
};

struct InputStrip : juce::Component
{
    InputStrip (tape::TapeMachine::Input&, int number);
    void resized() override;
    void paint (juce::Graphics&) override;
    void route();
    void refresh();
    tape::TapeMachine::Input& input;
    int number;
    juce::Slider level, pan;
    juce::ComboBox dest;
    float shown = 0;
};

struct Reels : juce::Component
{
    void paint (juce::Graphics&) override;
    double angle = 0, wound = 0;                // wound: 0 = start of reel, 1 = end
};

class Panel : public juce::Component, private juce::AudioIODeviceCallback, private juce::Timer
{
public:
    static constexpr int W = 1360, H = 780, kReelSeconds = 1800;
    explicit Panel (bool live);
    ~Panel() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // Presses the real buttons on a scratch reel with the real sound driver, inputs routed
    // nowhere, and writes what happened to <folder>/selftest.txt. Never touches user reels.
    static inline juce::File selfTestFolder;
    void selfTest();

private:
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override;
    void timerCallback() override;

    void loadReel (const juce::File&);
    void unloadReel();
    void saveReel();
    void newReel();
    void openReel();
    void audioSetup();
    void openDevice();
    juce::File home() const { return juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Tape Machine Reels"); }

    DeckLook look;
    bool live;
    juce::AudioDeviceManager devices;
    std::unique_ptr<tape::TapeStore> store;
    std::unique_ptr<tape::TapeMachine> machine;
    juce::File reel;
    int trim = 0;                               // extra latency correction, samples
    std::atomic<bool> rateOk { false };
    std::atomic<int> reportedLatency { 0 };

    juce::OwnedArray<InputStrip> inputs;
    juce::OwnedArray<Strip> strips;
    Reels reels;
    juce::Label title, reelName, counter, status;
    juce::TextButton newBtn { "NEW REEL" }, openBtn { "LOAD REEL" }, setupBtn { "AUDIO SETUP" };
    juce::TextButton rew { "<<  REW" }, ff { "FF  >>" }, stopBtn { "STOP" }, playBtn { "PLAY" }, recBtn { "RECORD" };
    juce::TextButton rtz { "RETURN TO ZERO" }, mark { "SET MARK" }, toMark { "GO TO MARK" }, undo { "RESTORE LAST TAKE" };
    juce::ToggleButton monitor { "Hear inputs through the app" };
    juce::Slider master;
    int64_t markPos = 0;
    int ticks = 0;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> ask;
};

// Keeps the panel's proportions at any window size.
struct PanelHolder : juce::Component
{
    explicit PanelHolder (bool live) : panel (live) { addAndMakeVisible (panel); setSize (Panel::W, Panel::H); }
    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1d1a17)); }
    void resized() override
    {
        const float k = juce::jmin (getWidth() / (float) Panel::W, getHeight() / (float) Panel::H);
        panel.setBounds (0, 0, Panel::W, Panel::H);
        panel.setTransform (juce::AffineTransform::scale (k).translated ((getWidth() - Panel::W * k) / 2, (getHeight() - Panel::H * k) / 2));
    }
    Panel panel;
};
