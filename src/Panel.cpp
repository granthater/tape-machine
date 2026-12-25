#include "Panel.h"
#include "Rules.h"
using namespace juce;

namespace col
{
    const Colour panel (0xff2b2723), face (0xff3a342e), line (0xff171411), cream (0xfff1e6cb),
                 ink (0xffe9dfc9), dim (0xffa89c86), red (0xffd8392b), amber (0xffe9a23b), green (0xff6fae5a);
}
static Font type (float h, bool bold = false) { return Font (FontOptions (h, bold ? Font::bold : Font::plain)); }

//==============================================================================
DeckLook::DeckLook()
{
    setColour (TextButton::buttonColourId, Colour (0xff4a423a));
    setColour (TextButton::buttonOnColourId, col::amber);
    setColour (TextButton::textColourOffId, col::ink);
    setColour (TextButton::textColourOnId, Colours::black);
    setColour (Label::textColourId, col::ink);
    setColour (ComboBox::backgroundColourId, col::line);
    setColour (ComboBox::textColourId, col::ink);
    setColour (ComboBox::outlineColourId, Colour (0xff5a5148));
    setColour (ComboBox::arrowColourId, col::dim);
    setColour (PopupMenu::backgroundColourId, col::face);
    setColour (PopupMenu::textColourId, col::ink);
    setColour (PopupMenu::highlightedBackgroundColourId, col::amber);
    setColour (PopupMenu::highlightedTextColourId, Colours::black);
    setColour (ToggleButton::textColourId, col::ink);
    setColour (ToggleButton::tickColourId, col::amber);
    setColour (ToggleButton::tickDisabledColourId, col::dim);
    setColour (ResizableWindow::backgroundColourId, col::panel);
    setColour (AlertWindow::backgroundColourId, col::face);
    setColour (AlertWindow::textColourId, col::ink);
}

void DeckLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float p, float a0, float a1, Slider&)
{
    auto r = Rectangle<int> (x, y, w, h).toFloat().reduced (3);
    r = r.withSizeKeepingCentre (jmin (r.getWidth(), r.getHeight()), jmin (r.getWidth(), r.getHeight()));
    g.setColour (col::line); g.fillEllipse (r);
    g.setGradientFill ({ Colour (0xff5d544a), r.getX(), r.getY(), Colour (0xff332e29), r.getX(), r.getBottom(), false });
    g.fillEllipse (r.reduced (2));
    Path tick; tick.addRoundedRectangle (-1.25f, -r.getHeight() / 2 + 3, 2.5f, r.getHeight() * 0.32f, 1.0f);
    g.setColour (col::cream);
    g.fillPath (tick, AffineTransform::rotation (a0 + p * (a1 - a0)).translated (r.getCentre()));
}

void DeckLook::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle, Slider&)
{
    const float cx = x + w / 2.0f;
    g.setColour (col::line);
    g.fillRoundedRectangle (cx - 2.5f, (float) y - 4, 5, (float) h + 8, 2.5f);
    g.setColour (col::dim.withAlpha (0.45f));
    for (int i = 0; i <= 10; ++i) g.fillRect (cx - 15, y + h * i / 10.0f, i % 5 ? 5.0f : 8.0f, 1.0f);
    Rectangle<float> cap (cx - 12, pos - 14, 24, 28);
    g.setColour (Colours::black.withAlpha (0.5f)); g.fillRoundedRectangle (cap.translated (0, 2), 3);
    g.setGradientFill ({ Colour (0xffd9ceb6), 0, cap.getY(), Colour (0xff9b907c), 0, cap.getBottom(), false });
    g.fillRoundedRectangle (cap, 3);
    g.setColour (Colours::black.withAlpha (0.8f)); g.fillRect (cap.getX(), pos - 1, 24.0f, 2.0f);
}

void DeckLook::drawButtonBackground (Graphics& g, Button& b, const Colour& c, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1);
    g.setColour (col::line); g.fillRoundedRectangle (r, 4);
    auto k = over && b.isEnabled() ? c.brighter (0.1f) : c;
    if (! b.isEnabled()) k = k.withMultipliedAlpha (0.5f);
    r = r.reduced (1).withTrimmedTop (down ? 2.0f : 0.0f).withTrimmedBottom (down ? 0.0f : 2.0f);
    g.setGradientFill ({ k.brighter (0.15f), 0, r.getY(), k.darker (0.2f), 0, r.getBottom(), false });
    g.fillRoundedRectangle (r, 3);
}

//==============================================================================
// 0 VU = -18 dBFS, for a sine wave.
static float vuPosition (float average)
{
    const float vu = Decibels::gainToDecibels (average * 1.5708f * 0.70711f, -80.0f) + 18.0f;
    // roughly how the scale is laid out on a real meter face
    static const float db[] = { -40, -20, -10, -7, -5, -3, 0, 3 }, at[] = { 0, .06f, .24f, .35f, .45f, .56f, .78f, 1 };
    if (vu <= db[0]) return 0;
    for (int i = 1; i < 8; ++i) if (vu < db[i]) return jmap (vu, db[i - 1], db[i], at[i - 1], at[i]);
    return 1.05f;
}
void VuMeter::set (float average, float peak)
{
    const float p = vuPosition (average);
    const bool o = over || peak >= 0.99f;
    if (std::abs (p - needle) > 0.002f || o != over) { needle = p; over = o; repaint(); }
}
void VuMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::line); g.fillRoundedRectangle (r, 4);
    r = r.reduced (2);
    g.setGradientFill ({ Colour (0xfffbf0d2), r.getCentreX(), r.getBottom(), Colour (0xffe3cf9c), r.getX(), r.getY(), true });
    g.fillRoundedRectangle (r, 3);
    const Point<float> hub (r.getCentreX(), r.getBottom() + 14);
    const float len = r.getHeight() + 3, a0 = -0.72f, a1 = 0.72f;
    auto arc = [&] (float from, float to, Colour c, float w)
    {
        Path p; p.addCentredArc (hub.x, hub.y, len, len, 0, a0 + from * (a1 - a0), a0 + to * (a1 - a0), true);
        g.setColour (c); g.strokePath (p, PathStrokeType (w));
    };
    arc (0, 0.78f, Colours::black.withAlpha (0.75f), 1.2f);
    arc (0.78f, 1, col::red, 3.0f);
    for (float t : { 0.06f, 0.24f, 0.35f, 0.45f, 0.56f, 0.78f, 1.0f })
    {
        const float a = a0 + t * (a1 - a0);
        g.setColour (t >= 0.78f ? col::red : Colours::black.withAlpha (0.7f));
        g.drawLine ({ hub.getPointOnCircumference (len, a), hub.getPointOnCircumference (len + 4, a) }, 1.0f);
    }
    g.setColour (Colours::black.withAlpha (0.6f)); g.setFont (type (9, true));
    g.drawText ("VU", r.removeFromBottom (16), Justification::centred);
    Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (getLocalBounds().reduced (3));
    g.setColour (Colour (0xff20150f));
    g.drawLine ({ hub, hub.getPointOnCircumference (len + 2, a0 + needle * (a1 - a0)) }, 1.4f);
    if (over) { g.setColour (col::red); g.fillEllipse (getWidth() - 13.0f, getHeight() - 13.0f, 7, 7); }
}

//==============================================================================
static void setupKnob (Slider& s, double lo, double hi, double def)
{
    s.setSliderStyle (Slider::RotaryVerticalDrag);
    s.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    s.setRange (lo, hi, 0.01);
    s.setDoubleClickReturnValue (true, def);
    s.setValue (def, dontSendNotification);
    s.setPopupDisplayEnabled (true, true, nullptr);
    s.setWantsKeyboardFocus (false);
}
static void panText (Slider& s)
{
    s.textFromValueFunction = [] (double v)
    { const int p = roundToInt (v * 100); return p == 0 ? String ("Centre") : String (std::abs (p)) + (p < 0 ? " L" : " R"); };
}
static void levelRange (Slider& s)              // decibels, bottom = off
{
    s.setRange (-60, 10, 0.1);
    s.setSkewFactorFromMidPoint (-10);
    s.setDoubleClickReturnValue (true, 0);
    s.setValue (0, dontSendNotification);
    s.textFromValueFunction = [] (double v) { return v <= -60 ? String ("Off") : String (v, 1) + " dB"; };
}
static float gainOf (const Slider& s) { return Decibels::decibelsToGain ((float) s.getValue(), -60.0f); }

Strip::Strip (tape::TapeMachine::Track& t, int n) : track (t), number (n)
{
    for (auto* c : std::initializer_list<Component*> { &vu, &name, &arm, &mute, &solo, &pan, &fader }) addAndMakeVisible (c);
    name.setEditable (true);
    name.setText ("Track " + String (n), dontSendNotification);
    name.setJustificationType (Justification::centred);
    name.setFont (type (12.5f, true));
    name.setColour (Label::backgroundColourId, col::cream);
    name.setColour (Label::textColourId, Colour (0xff2a211a));
    name.setColour (Label::textWhenEditingColourId, Colours::black);
    name.setColour (TextEditor::highlightColourId, col::amber);
    name.setTooltip ("Click to rename this track");
    for (auto* b : { &arm, &mute, &solo }) { b->setClickingTogglesState (true); b->setWantsKeyboardFocus (false); }
    arm.setColour (TextButton::buttonOnColourId, col::red);
    arm.setTooltip ("Arm track " + String (n) + " for recording");
    solo.setColour (TextButton::buttonOnColourId, col::green);
    arm.onClick  = [this] { track.armed = arm.getToggleState(); };
    mute.onClick = [this] { track.mute = mute.getToggleState(); };
    solo.onClick = [this] { track.solo = solo.getToggleState(); };
    setupKnob (pan, -1, 1, 0); panText (pan);
    pan.onValueChange = [this] { track.pan = (float) pan.getValue(); };
    fader.setSliderStyle (Slider::LinearVertical);
    fader.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    fader.setPopupDisplayEnabled (true, true, nullptr);
    fader.setWantsKeyboardFocus (false);
    levelRange (fader);
    fader.onValueChange = [this] { track.level = gainOf (fader); };
}
void Strip::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.5f);
    g.setColour (col::face); g.fillRoundedRectangle (r, 4);
    g.setColour (col::dim); g.setFont (type (13, true));
    g.drawText (String (number), getLocalBounds().removeFromBottom (22), Justification::centred);
}
void Strip::resized()
{
    auto r = getLocalBounds().reduced (6);
    vu.setBounds (r.removeFromTop (58)); r.removeFromTop (6);
    name.setBounds (r.removeFromTop (22)); r.removeFromTop (6);
    arm.setBounds (r.removeFromTop (28)); r.removeFromTop (4);
    auto ms = r.removeFromTop (24);
    mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2)); solo.setBounds (ms);
    r.removeFromTop (4);
    pan.setBounds (r.removeFromTop (38));
    r.removeFromBottom (20);
    fader.setBounds (r.reduced (0, 4));
}
void Strip::refresh (bool recording)
{
    vu.set (track.vu, track.peak.exchange (0));
    // armed = blinking, actually recording = solid
    const bool lit = ! track.armed || recording || (Time::getMillisecondCounter() / 400) % 2;
    arm.setColour (TextButton::buttonOnColourId, lit ? col::red : col::red.darker (0.7f));
}

//==============================================================================
InputStrip::InputStrip (tape::TapeMachine::Input& i, int n) : input (i), number (n)
{
    addAndMakeVisible (level); addAndMakeVisible (pan); addAndMakeVisible (dest);
    setupKnob (level, 0, 1, 0); levelRange (level);
    setupKnob (pan, -1, 1, 0); panText (pan);
    dest.addItem ("Off", 1);
    dest.addSectionHeading ("One track");
    for (int t = 1; t <= tape::kTracks; ++t) dest.addItem ("Track " + String (t), 1 + t);
    dest.addSectionHeading ("Stereo pair");
    for (int t = 1; t < tape::kTracks; t += 2) dest.addItem ("Tracks " + String (t) + "+" + String (t + 1), 100 + t);
    dest.setWantsKeyboardFocus (false);
    dest.setSelectedId (1 + n, dontSendNotification);
    level.onValueChange = [this] { input.level = gainOf (level); };
    pan.onValueChange = [this] { input.pan = (float) pan.getValue(); };
    dest.onChange = [this] { route(); };
    route();
}
void InputStrip::route()
{
    const int id = dest.getSelectedId();
    input.destL = id >= 100 ? id - 101 : id - 2;
    input.destR = id >= 100 ? id - 100 : -1;
    pan.setEnabled (id >= 100);
    pan.setAlpha (id >= 100 ? 1.0f : 0.3f);
}
void InputStrip::refresh()
{
    const float p = jmax (input.peak.exchange (0), shown * 0.85f);
    if (std::abs (p - shown) > 0.0005f) { shown = p; repaint(); }
}
void InputStrip::paint (Graphics& g)
{
    g.setColour (col::face); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (1.5f), 4);
    g.setColour (col::ink); g.setFont (type (12.5f, true));
    g.drawText ("IN " + String (number), 8, 5, 40, 16, Justification::left);
    Rectangle<float> bar (44, 10, getWidth() - 54.0f, 6);
    g.setColour (col::line); g.fillRoundedRectangle (bar, 3);
    const float x = jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (shown, -60.0f) + 60) / 60);
    g.setColour (shown >= 0.99f ? col::red : shown > 0.5f ? col::amber : col::green);
    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * x), 3);
    g.setColour (col::dim); g.setFont (type (11));
    g.drawText ("LEVEL", 0, 68, getWidth() / 2, 14, Justification::centred);
    g.drawText ("PAN", getWidth() / 2, 68, getWidth() / 2, 14, Justification::centred);
}
void InputStrip::resized()
{
    const int w = getWidth();
    level.setBounds (0, 26, w / 2, 42);
    pan.setBounds (w / 2, 26, w / 2, 42);
    dest.setBounds (7, 88, w - 14, 24);
}

//==============================================================================
void Reels::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Colour (0xff221e1a)); g.fillRoundedRectangle (r, 6);
    const float R = r.getHeight() / 2 - 7, hub = R * 0.36f;
    const Point<float> a (r.getX() + R + 14, r.getCentreY()), b (r.getRight() - R - 14, r.getCentreY());
    auto packR = [&] (double part) { return (float) std::sqrt (hub * hub + part * (R * R * 0.88f - hub * hub)); };
    const float ra = packR (1 - wound), rb = packR (wound);
    const Point<float> head (r.getCentreX(), r.getBottom() - 10);
    g.setColour (Colour (0xff7a4b2c));
    g.drawLine ({ a.translated (ra * 0.5f, ra * 0.87f), head.translated (-20, 0) }, 1.5f);
    g.drawLine ({ head.translated (20, 0), b.translated (-rb * 0.5f, rb * 0.87f) }, 1.5f);
    g.setColour (Colour (0xff9a9186)); g.fillRoundedRectangle (head.x - 22, head.y - 13, 44, 13, 3);
    int side = 0;
    for (auto c : { a, b })
    {
        const float pack = side++ == 0 ? ra : rb;
        auto disc = [&] (float q) { return Rectangle<float> (q * 2, q * 2).withCentre (c); };
        g.setColour (Colour (0xffb9b2a6).withAlpha (0.25f)); g.fillEllipse (disc (R));
        g.setColour (Colour (0xff5b3620)); g.fillEllipse (disc (pack));
        g.setColour (Colour (0xffc9c2b5)); g.drawEllipse (disc (R), 2);
        for (int i = 0; i < 3; ++i)
        {
            Path p; p.addRoundedRectangle (-5, -R, 10, R - hub * 0.5f, 2);
            g.fillPath (p, AffineTransform::rotation ((float) (angle * hub / pack * 2 + i * MathConstants<double>::twoPi / 3)).translated (c));
        }
        g.fillEllipse (disc (hub * 0.8f));
        g.setColour (Colour (0xff221e1a)); g.fillEllipse (disc (5));
    }
}

//==============================================================================
Panel::Panel (bool isLive) : live (isLive)
{
    setLookAndFeel (&look);
    LookAndFeel::setDefaultLookAndFeel (&look);
    setWantsKeyboardFocus (true);
    for (auto* c : std::initializer_list<Component*> { &reels, &title, &reelName, &counter, &status, &newBtn, &openBtn, &setupBtn,
             &rew, &ff, &stopBtn, &playBtn, &recBtn, &rtz, &mark, &toMark, &monitor, &master }) addAndMakeVisible (c);
    addChildComponent (undo);
    undo.setVisible (rules::allowUndo);
    for (auto* b : std::initializer_list<Button*> { &newBtn, &openBtn, &setupBtn, &rew, &ff, &stopBtn, &playBtn, &recBtn, &rtz, &mark, &toMark, &undo, &monitor })
        b->setWantsKeyboardFocus (false);

    title.setText ("TAPE MACHINE  16", dontSendNotification); title.setFont (type (20, true));
    reelName.setFont (type (16)); reelName.setColour (Label::textColourId, col::amber);
    counter.setFont (Font (FontOptions (Font::getDefaultMonospacedFontName(), 38, Font::bold)));
    counter.setJustificationType (Justification::centred);
    counter.setColour (Label::backgroundColourId, col::line);
    counter.setColour (Label::textColourId, col::amber);
    status.setFont (type (14)); status.setJustificationType (Justification::centredRight);
    status.setColour (Label::textColourId, col::dim);
    recBtn.setColour (TextButton::textColourOffId, Colour (0xffff8a7d));
    recBtn.setColour (TextButton::buttonOnColourId, col::red);
    playBtn.setColour (TextButton::buttonOnColourId, col::green);

    rew.onClick     = [this] { if (machine) machine->rewind(); };
    ff.onClick      = [this] { if (machine) machine->fastForward(); };
    stopBtn.onClick = [this] { if (machine) machine->stop(); };
    playBtn.onClick = [this] { if (machine) machine->play(); };
    recBtn.onClick  = [this] { if (machine) machine->record(); };
    rtz.onClick     = [this] { if (machine) machine->locate (0); };
    mark.onClick    = [this] { if (machine) markPos = machine->position(); };
    toMark.onClick  = [this] { if (machine) machine->locate (markPos); };
    undo.onClick    = [this] { if (machine && machine->state() == tape::State::stopped) store->restoreLastPass(); };
    newBtn.onClick  = [this] { newReel(); };
    openBtn.onClick = [this] { openReel(); };
    setupBtn.onClick = [this] { audioSetup(); };
    monitor.onClick = [this] { if (machine) machine->monitorInputs = monitor.getToggleState(); };
    master.setSliderStyle (Slider::RotaryVerticalDrag);
    setupKnob (master, 0, 1, 0); levelRange (master);
    master.onValueChange = [this] { if (machine) machine->master = gainOf (master); };

    setSize (W, H);
    if (selfTestFolder != File())
    {
        loadReel (selfTestFolder.getChildFile ("reel"));
        for (auto* i : inputs) i->dest.setSelectedId (1, sendNotificationSync);
        MessageManager::callAsync ([safe = SafePointer<Panel> (this)] { if (safe) { safe->openDevice(); safe->selfTest(); } });
    }
    else if (live)
    {
        home().createDirectory();
        PropertiesFile::Options o;
        PropertiesFile p (home().getChildFile ("settings.xml"), o);
        trim = p.getIntValue ("trim");
        File last (home().getChildFile (p.getValue ("reel", "Reel 1")));
        loadReel (last);
        MessageManager::callAsync ([safe = SafePointer<Panel> (this)] { if (safe) safe->openDevice(); });
    }
    else loadReel (File::getSpecialLocation (File::tempDirectory).getChildFile ("tapetest_snapshot"));
    startTimerHz (30);
}

Panel::~Panel()
{
    stopTimer();
    if (live && selfTestFolder == File())
    {
        PropertiesFile p (home().getChildFile ("settings.xml"), {});
        if (auto x = devices.createStateXml()) p.setValue ("audio", x.get());
        p.setValue ("trim", trim);
        if (reel != File()) p.setValue ("reel", reel.getFileName());
        p.save();
    }
    unloadReel();
    devices.closeAudioDevice();
    LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void Panel::openDevice()
{
    PropertiesFile p (home().getChildFile ("settings.xml"), {});
    auto saved = p.getXmlValue ("audio");
    // First run: go straight to the Focusrite's ASIO driver if it is there.
    if (! saved)
        for (auto* t : devices.getAvailableDeviceTypes())
            if (t->getTypeName() == "ASIO")
            {
                t->scanForDevices();
                for (auto& n : t->getDeviceNames())
                    if (n.containsIgnoreCase ("focusrite")) { devices.setCurrentAudioDeviceType ("ASIO", true); break; }
            }
    auto error = devices.initialise (tape::kInputs, 2, saved.get(), true);
    auto s = devices.getAudioDeviceSetup();
    if (error.isEmpty() && s.sampleRate != tape::kRate)
    {
        s.sampleRate = tape::kRate;
        error = devices.setAudioDeviceSetup (s, true);
    }
    if (error.isNotEmpty())
        AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Audio device", error);
}

//==============================================================================
void Panel::unloadReel()
{
    devices.removeAudioCallback (this);         // no more process() after this
    if (! machine) return;
    machine->halt();
    saveReel();
    inputs.clear(); strips.clear();
    machine.reset();
    store.reset();                              // writes out anything left
}

void Panel::loadReel (const File& folder)
{
    std::unique_ptr<tape::TapeStore> fresh;
    if (folder != reel || ! store)
        try { fresh = std::make_unique<tape::TapeStore> (std::filesystem::path (folder.getFullPathName().toWideCharPointer()), kReelSeconds); }
        catch (const std::exception& e)
        {
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Reel", e.what());
            return;
        }
    else return;
    unloadReel();
    reel = folder;
    store = std::move (fresh);
    machine = std::make_unique<tape::TapeMachine> (*store);
    machine->monitorInputs = monitor.getToggleState();
    machine->master = gainOf (master);
    for (int i = 0; i < tape::kInputs; ++i) addAndMakeVisible (inputs.add (new InputStrip (machine->inputs[(size_t) i], i + 1)));
    for (int t = 0; t < tape::kTracks; ++t) addAndMakeVisible (strips.add (new Strip (machine->tracks[(size_t) t], t + 1)));

    const auto j = JSON::parse (reel.getChildFile ("reel.json"));
    markPos = (int64_t) (int64) j.getProperty ("mark", 0);
    if (auto* a = j["tracks"].getArray())
        for (int t = 0; t < jmin (a->size(), strips.size()); ++t)
        {
            const auto& v = a->getReference (t);
            strips[t]->name.setText (v["name"].toString(), dontSendNotification);
            strips[t]->fader.setValue (v["level"], sendNotificationSync);
            strips[t]->pan.setValue (v["pan"], sendNotificationSync);
            strips[t]->mute.setToggleState (v["mute"], dontSendNotification);
            strips[t]->track.mute = (bool) v["mute"];
        }
    if (auto* a = j["inputs"].getArray())
        for (int i = 0; i < jmin (a->size(), inputs.size()); ++i)
        {
            const auto& v = a->getReference (i);
            inputs[i]->level.setValue (v["level"], sendNotificationSync);
            inputs[i]->pan.setValue (v["pan"], sendNotificationSync);
            inputs[i]->dest.setSelectedId (v["dest"], sendNotificationSync);
        }
    reelName.setText (reel.getFileName(), dontSendNotification);
    resized();
    if (live) devices.addAudioCallback (this);
}

void Panel::saveReel()
{
    Array<var> t, i;
    for (auto* s : strips)
    {
        auto* o = new DynamicObject();
        o->setProperty ("name", s->name.getText()); o->setProperty ("level", s->fader.getValue());
        o->setProperty ("pan", s->pan.getValue());  o->setProperty ("mute", s->mute.getToggleState());
        t.add (var (o));
    }
    for (auto* s : inputs)
    {
        auto* o = new DynamicObject();
        o->setProperty ("level", s->level.getValue()); o->setProperty ("pan", s->pan.getValue());
        o->setProperty ("dest", s->dest.getSelectedId());
        i.add (var (o));
    }
    auto* o = new DynamicObject();
    o->setProperty ("sampleRate", tape::kRate); o->setProperty ("seconds", kReelSeconds);
    o->setProperty ("mark", (int64) markPos); o->setProperty ("tracks", t); o->setProperty ("inputs", i);
    const auto text = JSON::toString (var (o));
    auto f = reel.getChildFile ("reel.json");
    if (f.loadFileAsString() != text) f.replaceWithText (text);
}

void Panel::newReel()
{
    ask = std::make_unique<AlertWindow> ("New reel", "Name this reel. You get 30 minutes of blank 16-track tape.", MessageBoxIconType::NoIcon);
    int n = 1;
    while (home().getChildFile ("Reel " + String (n)).exists()) ++n;
    ask->addTextEditor ("name", "Reel " + String (n));
    ask->addButton ("Load it up", 1, KeyPress (KeyPress::returnKey));
    ask->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ask->enterModalState (true, ModalCallbackFunction::create ([this] (int ok)
    {
        const auto name = File::createLegalFileName (ask->getTextEditorContents ("name").trim());
        ask->setVisible (false);
        if (! ok || name.isEmpty()) return;
        if (home().getChildFile (name).exists())
            AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "New reel", "There's already a reel called \"" + name + "\".");
        else loadReel (home().getChildFile (name));
    }));
}

void Panel::openReel()
{
    chooser = std::make_unique<FileChooser> ("Pick a reel's folder", home());
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& c)
    {
        const auto f = c.getResult();
        if (f == File()) return;
        if (f.getChildFile ("tape.raw").existsAsFile() && f.getParentDirectory() == home()) loadReel (f);
        else AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Load reel", "That folder isn't a reel. Reels live in " + home().getFullPathName());
    });
}

void Panel::audioSetup()
{
    struct Setup : Component
    {
        Setup (AudioDeviceManager& d, int& t) : pick (d, 1, 32, 2, 2, false, false, false, false), trim (t)
        {
            addAndMakeVisible (pick); addAndMakeVisible (offset); addAndMakeVisible (label);
            label.setText ("Overdub timing nudge (samples). Raise it if overdubs land late.", dontSendNotification);
            offset.setSliderStyle (Slider::IncDecButtons);
            offset.setRange (-2000, 2000, 1); offset.setValue (t, dontSendNotification);
            offset.onValueChange = [this, &d] { trim = (int) offset.getValue(); d.closeAudioDevice(); d.restartLastAudioDevice(); };
            setSize (560, 520);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (12); auto b = r.removeFromBottom (30);
            offset.setBounds (b.removeFromRight (130)); label.setBounds (b); pick.setBounds (r);
        }
        AudioDeviceSelectorComponent pick; Slider offset; Label label; int& trim;
    };
    if (machine && machine->state() != tape::State::stopped) machine->stop();
    DialogWindow::LaunchOptions o;
    o.content.setOwned (new Setup (devices, trim));
    o.dialogTitle = "Audio setup"; o.dialogBackgroundColour = col::panel;
    o.useNativeTitleBar = true; o.resizable = false;
    o.launchAsync();
}

//==============================================================================
void Panel::audioDeviceAboutToStart (AudioIODevice* d)
{
    rateOk = std::abs (d->getCurrentSampleRate() - tape::kRate) < 1;
    reportedLatency = d->getInputLatencyInSamples() + d->getOutputLatencyInSamples();
    machine->halt();
    machine->setLatency (reportedLatency + trim);
}
void Panel::audioDeviceStopped() { rateOk = false; if (machine) machine->halt(); }
void Panel::audioDeviceIOCallbackWithContext (const float* const* in, int ni, float* const* out, int no, int n, const AudioIODeviceCallbackContext&)
{
    ScopedNoDenormals nd;
    if (rateOk) machine->process (in, ni, out, no, n);
    else for (int c = 0; c < no; ++c) if (out[c]) FloatVectorOperations::clear (out[c], n);
}

void Panel::timerCallback()
{
    if (! machine) return;
    const auto st = machine->state();
    const bool rec = machine->isRecording(), moving = st == tape::State::playing;
    for (auto* s : strips) s->refresh (rec);
    for (auto* s : inputs) s->refresh();
    playBtn.setToggleState (moving || st == tape::State::cueing, dontSendNotification);
    recBtn.setToggleState (rec, dontSendNotification);
    rew.setToggleState (st == tape::State::winding && machine->tapeSpeed() < 0, dontSendNotification);
    ff.setToggleState (st == tape::State::winding && machine->tapeSpeed() > 0, dontSendNotification);

    const auto tenths = machine->position() / (tape::kRate / 10);
    counter.setText (String::formatted ("%02d:%02d.%d", (int) (tenths / 600), (int) (tenths / 10 % 60), (int) (tenths % 10)), dontSendNotification);
    reels.wound = (double) machine->position() / (double) store->length();
    if (machine->tapeSpeed() != 0) { reels.angle += machine->tapeSpeed() * (std::abs (machine->tapeSpeed()) > 1 ? 0.03 : 0.12); reels.repaint(); }

    String msg; bool bad = true;
    auto* d = devices.getCurrentAudioDevice();
    const int left = (int) ((store->length() - machine->position()) / tape::kRate);
    if (store->hasError())              msg = "DISK ERROR: some audio may not be saved. Check free space.";
    else if (! d)                       msg = "No audio device. Open Audio Setup.";
    else if (! rateOk)                  msg = "Set the device to 48000 Hz in Audio Setup.";
    else if (machine->dropouts() > 0)   msg = "Disk fell behind " + String (machine->dropouts()) + " times on this reel";
    else
    {
        bad = false;
        msg = d->getName() + "   " + String (d->getActiveInputChannels().countNumberOfSetBits()) + " in   round trip "
            + String (1000.0 * reportedLatency / tape::kRate, 1) + " ms   tape left " + String (left / 60) + ":" + String (left % 60).paddedLeft ('0', 2);
    }
    status.setColour (Label::textColourId, bad ? col::red.brighter (0.3f) : col::dim);
    status.setText (msg, dontSendNotification);
    if (++ticks % 150 == 0) saveReel();
}

bool Panel::keyPressed (const KeyPress& k)
{
    if (! machine) return false;
    if (k == KeyPress::spaceKey) { if (machine->state() == tape::State::stopped) machine->play(); else machine->stop(); return true; }
    if (k.getTextCharacter() == 'r' || k.getTextCharacter() == 'R') { machine->record(); return true; }
    return false;
}

void Panel::selfTest()
{
    auto log = std::make_shared<String>();
    auto note = [this, log] (const String& what)
    {
        static const char* names[] = { "stopped", "cueing", "playing", "stopping", "winding" };
        *log << what << ": " << names[(int) machine->state()] << (machine->isRecording() ? " RECORDING" : "")
             << " at " << counter.getText() << ", dropouts " << machine->dropouts() << newLine;
    };
    auto at = [this] (int ms, std::function<void()> f)
    { Timer::callAfterDelay (ms, [safe = SafePointer<Panel> (this), f] { if (safe) f(); }); };

    *log << "status: " << status.getText() << newLine;
    at (500,  [=, this] { *log << "status: " << status.getText() << newLine; recBtn.triggerClick(); });
    at (1000, [=, this] { note ("record with nothing armed"); strips[0]->arm.triggerClick(); strips[1]->arm.triggerClick(); });
    at (1500, [=, this] { recBtn.triggerClick(); });
    at (3500, [=, this]
    {
        note ("recording 2 tracks");
        auto f = selfTestFolder.getChildFile ("recording.png"); f.deleteFile();
        FileOutputStream out (f); PNGImageFormat().writeImageToStream (createComponentSnapshot (getLocalBounds()), out);
        recBtn.triggerClick();
    });
    at (4500, [=, this] { note ("punched out"); stopBtn.triggerClick(); });
    at (5000, [=, this] { note ("stop"); ff.triggerClick(); });
    at (7000, [=, this] { note ("fast forward"); rtz.triggerClick(); });
    at (12000, [=, this] { note ("return to zero"); playBtn.triggerClick(); });
    at (14000, [=, this] { note ("play"); stopBtn.triggerClick(); });
    at (14500, [=, this]
    {
        note ("stop");
        selfTestFolder.getChildFile ("selftest.txt").replaceWithText (*log);
        JUCEApplication::getInstance()->systemRequestedQuit();
    });
}

void Panel::paint (Graphics& g)
{
    g.fillAll (col::panel);
    g.setColour (col::dim); g.setFont (type (11));
    g.drawText ("MASTER", 1270, 758, 76, 14, Justification::centred);
}

void Panel::resized()
{
    auto r = getLocalBounds().reduced (12, 8);
    auto top = r.removeFromTop (34);
    title.setBounds (top.removeFromLeft (190)); reelName.setBounds (top.removeFromLeft (190));
    for (auto* b : { &newBtn, &openBtn, &setupBtn }) { b->setBounds (top.removeFromLeft (112).reduced (2)); }
    status.setBounds (top);
    r.removeFromTop (6);

    auto upper = r.removeFromTop (122);
    reels.setBounds (upper.removeFromRight (290));
    upper.removeFromRight (8);
    for (int i = 0; i < inputs.size(); ++i)
        inputs[i]->setBounds (upper.getX() + upper.getWidth() * i / 8, upper.getY(), upper.getWidth() / 8, upper.getHeight());
    r.removeFromTop (8);

    auto bottom = r.removeFromBottom (84);
    r.removeFromBottom (8);
    for (int t = 0; t < strips.size(); ++t)
        strips[t]->setBounds (r.getX() + r.getWidth() * t / 16, r.getY(), r.getWidth() / 16, r.getHeight());

    counter.setBounds (bottom.removeFromLeft (200).reduced (0, 10)); bottom.removeFromLeft (12);
    auto loc = bottom.removeFromLeft (140);
    rtz.setBounds (loc.removeFromTop (28)); mark.setBounds (loc.removeFromTop (28)); toMark.setBounds (loc.removeFromTop (28));
    bottom.removeFromLeft (12);
    for (auto* b : { &rew, &ff, &stopBtn, &playBtn, &recBtn }) { b->setBounds (bottom.removeFromLeft (118).reduced (3, 8)); }
    master.setBounds (bottom.removeFromRight (76).withTrimmedBottom (16));
    bottom.removeFromRight (8);
    auto side = bottom;
    monitor.setBounds (side.removeFromTop (42).withTrimmedLeft (12));
    undo.setBounds (side.removeFromTop (32).withTrimmedLeft (12));
}
