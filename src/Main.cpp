#include "Panel.h"

class TapeApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Tape Machine"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override          { return false; }

    void initialise (const juce::String& cmd) override
    {
        // --snapshot <file>: draw the panel to a PNG with no sound card, then quit.
        auto args = juce::StringArray::fromTokens (cmd, true);
        const int i = args.indexOf ("--snapshot");
        if (const int s = args.indexOf ("--selftest"); s >= 0) Panel::selfTestFolder = juce::File (args[s + 1].unquoted());
        window = std::make_unique<Window> (i < 0);
        if (i >= 0)
            juce::Timer::callAfterDelay (800, [this, path = args[i + 1].unquoted()]
            {
                auto img = window->getContentComponent()->createComponentSnapshot (window->getContentComponent()->getLocalBounds());
                juce::File f (path);
                f.deleteFile();
                juce::FileOutputStream out (f);
                juce::PNGImageFormat().writeImageToStream (img, out);
                quit();
            });
    }
    void shutdown() override             { window.reset(); }
    void systemRequestedQuit() override  { quit(); }

private:
    struct Window : juce::DocumentWindow
    {
        explicit Window (bool live) : DocumentWindow ("Tape Machine", juce::Colour (0xff1d1a17), allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new PanelHolder (live), true);
            setResizable (true, false);
            if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            {
                const auto a = d->userArea;
                const double k = juce::jmin (1.0, (a.getWidth() - 20) / (double) Panel::W, (a.getHeight() - 50) / (double) Panel::H);
                setContentComponentSize ((int) (Panel::W * k), (int) (Panel::H * k));
            }
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
    std::unique_ptr<Window> window;
};
START_JUCE_APPLICATION (TapeApp)
