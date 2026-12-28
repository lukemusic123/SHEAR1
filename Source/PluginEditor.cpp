#include "PluginEditor.h"

#include "UI/Visuals.h"
#include "UI/Widgets.h"

using namespace shear;
using namespace shear::ui;

namespace
{
float textWidth (const juce::Font& f, const juce::String& s)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, s, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}

juce::String formatSkew (double v)       { return formatPercent (v, true); }
juce::String formatDbValue (double v)    { return formatDb (v, 1); }
juce::String formatDriveDb (double v)    { return (v > 0.04 ? "+" : "") + formatDb (v, 1); }
juce::String formatMix (double v)        { return formatPercent (v); }
}

// ---------------------------------------------------------------------------------------------
// The preset name box in the header
// ---------------------------------------------------------------------------------------------
class PresetBox : public juce::Component
{
public:
    explicit PresetBox (ShearProcessor& p) : proc (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (col::panel.brighter (hover ? 0.1f : 0.0f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (col::btnLine);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        const int idx = proc.getCurrentProgram();
        const auto& list = factoryPresets();
        const auto& pr = list[(size_t) juce::jlimit (0, (int) list.size() - 1, idx)];

        drawText (g, pr.name, r.reduced (16.0f, 0.0f), mono (15.0f, true, 0.04f), col::text);
        drawText (g, pr.tag, r.reduced (16.0f, 0.0f), mono (11.0f, false, 0.12f), col::muted, juce::Justification::centredRight);
    }

    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }

    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu menu;
        const auto& list = factoryPresets();

        for (int i = 0; i < (int) list.size(); ++i)
            menu.addItem (i + 1, juce::String (list[(size_t) i].name) + "    " + list[(size_t) i].tag,
                          true, i == proc.getCurrentProgram());

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                            [this, safe = juce::Component::SafePointer<PresetBox> (this)] (int result)
                            {
                                if (safe != nullptr && result > 0)
                                {
                                    proc.setCurrentProgram (result - 1);
                                    repaint();
                                }
                            });
    }

private:
    ShearProcessor& proc;
    bool hover = false;
};

// ---------------------------------------------------------------------------------------------
// Everything inside the window, laid out on a fixed 1120 x 720 canvas (the editor scales it)
// ---------------------------------------------------------------------------------------------
struct ShearEditor::Content : public juce::Component,
                              private juce::Timer
{
    explicit Content (ShearProcessor& p)
        : proc (p),
          scope (p), curve (p), harmonics (p), meters (p),
          presetBox (p),
          prevBtn ("prev"), nextBtn ("next"),
          slotA ("A", "A", 14.0f, 0.0f), slotB ("B", "B", 14.0f, 0.0f),
          bypassBtn ("bypass", "BYPASS"),
          windowBtn ("window", "20 MS", 11.0f, 0.06f),
          deltaBtn ("delta", "DELTA LISTEN"), autoGainBtn ("autogain", "AUTO GAIN"), dcBtn ("dc", "DC FILTER"),
          loudBtn (p.apvts, id::loudTarget, id::targetLufs),
          osSegment (p.apvts, id::oversampling, { "2" + timesSign(), "4" + timesSign(), "8" + timesSign(), "16" + timesSign() }),
          phaseBtn ("phase", "LINEAR PHASE", 11.0f, 0.06f),
          posKnobs {{ { p.apvts, id::posCeil,  "CEILING",  col::pos, [] (double v) { return formatDbValue (v); }, false, false, "Positive peaks: the highest level the top half of the wave can reach" },
                     { p.apvts, id::posHard,  "HARDNESS", col::pos, [] (double v) { return formatPercent (v); }, false, false, "How sharp the corner is where positive peaks meet the ceiling" },
                     { p.apvts, id::posShape, "SHAPE",    col::pos, [] (double v) { return formatPercent (v); }, false, false, "Left: soft, tanh-like.  Middle: plain clip.  Right: foldback above the ceiling" } }},
          negKnobs {{ { p.apvts, id::negCeil,  "CEILING",  col::neg, [] (double v) { return formatDbValue (v); }, false, false, "Negative peaks: the lowest level the bottom half of the wave can reach" },
                     { p.apvts, id::negHard,  "HARDNESS", col::neg, [] (double v) { return formatPercent (v); }, false, false, "How sharp the corner is where negative peaks meet the ceiling" },
                     { p.apvts, id::negShape, "SHAPE",    col::neg, [] (double v) { return formatPercent (v); }, false, false, "Left: soft, tanh-like.  Middle: plain clip.  Right: foldback above the ceiling" } }},
          skewKnob (p.apvts, id::skew, {}, col::skewCol, [] (double v) { return formatSkew (v); }, true, true,
                    "Skew: pushes the wave up or down before clipping, so one half clips earlier. Adds even harmonics (warmth)"),
          driveRow (p.apvts, id::drive, "DRIVE", [] (double v) { return formatDriveDb (v); }, "Drive: how hard the signal hits the clipper"),
          outputRow (p.apvts, id::output, "OUTPUT", [] (double v) { return formatDbValue (v); }, "Output level after clipping"),
          mixRow (p.apvts, id::mix, "MIX", [] (double v) { return formatMix (v); }, "Dry/wet mix")
    {
        for (auto* c : std::initializer_list<juce::Component*> { &scope, &curve, &harmonics, &meters, &presetBox, &prevBtn, &nextBtn,
                                                                  &slotA, &slotB, &bypassBtn, &windowBtn, &deltaBtn, &autoGainBtn, &dcBtn,
                                                                  &loudBtn, &osSegment, &phaseBtn, &skewKnob, &driveRow, &outputRow, &mixRow })
            addAndMakeVisible (c);

        for (auto& k : posKnobs) addAndMakeVisible (k);
        for (auto& k : negKnobs) addAndMakeVisible (k);

        prevBtn.setIcon (ChipButton::Icon::prev);   prevBtn.setClickingTogglesState (false);   prevBtn.setTooltip ("Previous preset");
        nextBtn.setIcon (ChipButton::Icon::next);   nextBtn.setClickingTogglesState (false);   nextBtn.setTooltip ("Next preset");
        prevBtn.onClick = [this] { stepPreset (-1); };
        nextBtn.onClick = [this] { stepPreset (+1); };

        slotA.setConnectedEdges (juce::Button::ConnectedOnRight);
        slotB.setConnectedEdges (juce::Button::ConnectedOnLeft);
        slotA.setClickingTogglesState (false);  slotB.setClickingTogglesState (false);
        slotA.setTooltip ("Setting A: switch between A and B to compare two sets of settings");
        slotB.setTooltip ("Setting B: the first time you switch here it starts as a copy of A");
        slotA.onClick = [this] { proc.selectSlot (0); syncSlots(); };
        slotB.onClick = [this] { proc.selectSlot (1); syncSlots(); };
        syncSlots();

        bypassBtn.setIcon (ChipButton::Icon::power);
        bypassBtn.setLitColour (col::neg);
        bypassBtn.setTooltip ("Bypass (the plugin's delay is kept, so nothing shifts in time)");
        bypassAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (id::bypass), bypassBtn);

        windowBtn.setClickingTogglesState (false);
        windowBtn.setLitWhenOn (false);
        windowBtn.setTooltip ("Time shown on the scope.  Click to change.");
        windowBtn.onClick = [this]
        {
            windowIndex = (windowIndex + 1) % (int) windowChoices.size();
            applyWindow();
        };
        applyWindow();

        deltaBtn.setTooltip ("Delta Listen: hear only what the clipper is removing");
        autoGainBtn.setTooltip ("Auto Gain: keeps the output as loud as the input, so you can compare fairly");
        dcBtn.setTooltip ("DC Filter: removes the DC offset that Skew creates");
        osSegment.setTooltipAll ("Oversampling: higher values reduce aliasing (fizzy noise) but use more CPU");
        phaseBtn.setTooltip ("Linear phase: cleanest but adds delay.  Off: low-latency filters.");
        phaseBtn.setLitWhenOn (false);

        deltaAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (id::delta), deltaBtn);
        autoAtt  = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (id::autoGain), autoGainBtn);
        dcAtt    = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (id::dcFilter), dcBtn);
        phaseAtt = std::make_unique<juce::ButtonParameterAttachment> (*proc.apvts.getParameter (id::linearPhase), phaseBtn);

        phaseParamAtt = std::make_unique<juce::ParameterAttachment> (*proc.apvts.getParameter (id::linearPhase), [this] (float v)
        {
            phaseBtn.setLabel (v > 0.5f ? "LINEAR PHASE" : "LOW LATENCY");
        });
        phaseParamAtt->sendInitialUpdate();

        setSize (ShearEditor::kWidth, ShearEditor::kHeight);
        startTimerHz (30);
    }

    ~Content() override { stopTimer(); }

    // ---- layout ---------------------------------------------------------------------------------
    inline static const juce::Rectangle<int> scopePanel   { 24, 76, 608, 280 };
    inline static const juce::Rectangle<int> curvePanel   { 648, 76, 300, 280 };
    inline static const juce::Rectangle<int> levelsPanel  { 964, 76, 132, 280 };
    inline static const juce::Rectangle<int> posPanel     { 24, 372, 252, 250 };
    inline static const juce::Rectangle<int> skewPanel    { 292, 372, 236, 250 };
    inline static const juce::Rectangle<int> negPanel     { 544, 372, 252, 250 };
    inline static const juce::Rectangle<int> harmPanel    { 812, 372, 284, 250 };

    void resized() override
    {
        presetBox.setBounds (430, 10, 260, 40);
        prevBtn.setBounds (382, 10, 40, 40);
        nextBtn.setBounds (698, 10, 40, 40);
        slotA.setBounds (906, 10, 40, 40);
        slotB.setBounds (946, 10, 40, 40);
        bypassBtn.setBounds (996, 10, 100, 40);

        scope.setBounds (scopePanel.getX() + 16, scopePanel.getY() + 50, 576, 214);
        windowBtn.setBounds (scopePanel.getX() + 16 + 92, scopePanel.getY() + 17, 58, 22);
        curve.setBounds (curvePanel.getX() + 43, curvePanel.getY() + 50, 214, 214);
        meters.setBounds (levelsPanel.getX() + 16, levelsPanel.getY() + 50, 100, 190);

        for (int i = 0; i < 3; ++i)
        {
            posKnobs[(size_t) i].setBounds (posPanel.getX() + 16 + i * 75, posPanel.getY() + 62, 70, 98);
            negKnobs[(size_t) i].setBounds (negPanel.getX() + 16 + i * 75, negPanel.getY() + 62, 70, 98);
        }

        skewKnob.setBounds (skewPanel.getCentreX() - 50, skewPanel.getY() + 40, 100, 106);
        const int rowX = skewPanel.getX() + 16, rowW = skewPanel.getWidth() - 32;
        for (auto* row : { &driveRow, &outputRow, &mixRow })
        {
            row->labelWidth = 52;
            row->valueWidth = 58;
        }
        driveRow.setBounds (rowX, skewPanel.getY() + 152, rowW, 22);
        outputRow.setBounds (rowX, skewPanel.getY() + 178, rowW, 22);
        mixRow.setBounds (rowX, skewPanel.getY() + 204, rowW, 22);

        harmonics.setBounds (harmPanel.getX() + 16, harmPanel.getY() + 46, 252, 164);

        // footer
        const int fy = 662, fh = 40;
        deltaBtn.setBounds (24, fy, 126, fh);
        autoGainBtn.setBounds (158, fy, 104, fh);
        dcBtn.setBounds (270, fy, 104, fh);
        loudBtn.setBounds (382, fy, 232, fh);
        phaseBtn.setBounds (1096 - 124, fy, 124, fh);
        osSegment.setBounds (1096 - 124 - 12 - 184, fy + 1, 184, fh - 2);
    }

    // ---- painting ---------------------------------------------------------------------------------
    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::bg);

        // header
        g.setColour (col::headerBg);
        g.fillRect (0, 0, getWidth(), 60);
        g.setColour (col::headerLine);
        g.drawHorizontalLine (59, 0.0f, (float) getWidth());

        drawLogo (g, { 24.0f, 14.0f });
        drawText (g, "SHEAR", { 68.0f, 10.0f, 200.0f, 28.0f }, mono (22.0f, true, 0.16f), col::text);
        drawText (g, "ASYMMETRIC CLIPPER", { 68.0f, 35.0f, 220.0f, 16.0f }, mono (11.0f, false, 0.14f), col::muted);

        for (auto r : { scopePanel, curvePanel, levelsPanel, posPanel, skewPanel, negPanel, harmPanel })
            fillPanel (g, r.toFloat());

        const auto title = mono (12.0f, true, 0.14f);
        const auto small = mono (11.0f, false, 0.08f);

        // scope header: title, legend
        drawText (g, "WAVEFORM", { 40.0f, 92.0f, 90.0f, 24.0f }, title, col::text2);
        {
            struct Item { const char* label; juce::Colour c; bool line; };
            const Item items[] = { { "INPUT", col::inLine, true }, { "OUTPUT", col::outLine, true },
                                   { "REMOVED +", col::pos, false }, { "REMOVED ", col::neg, false } };

            float x = (float) scopePanel.getRight() - 16.0f;
            for (int i = 3; i >= 0; --i)
            {
                juce::String t = items[i].label;
                if (i == 3) t += minusSign();
                const float w = textWidth (small, t);
                x -= w;
                drawText (g, t, { x, 92.0f, w + 2.0f, 24.0f }, small, col::muted);
                x -= items[i].line ? 20.0f : 16.0f;
                g.setColour (items[i].c);
                if (items[i].line) g.fillRect (x, 103.0f, 14.0f, 3.0f); else g.fillRect (x, 99.0f, 10.0f, 10.0f);
                x -= 16.0f;
            }
        }

        drawText (g, "TRANSFER CURVE", { (float) curvePanel.getX() + 16.0f, 92.0f, 160.0f, 24.0f }, title, col::text2);
        drawText (g, "DRAG DOTS", { (float) curvePanel.getRight() - 16.0f - 90.0f, 92.0f, 90.0f, 24.0f }, small, col::muted, juce::Justification::centredRight);
        drawText (g, "LEVELS", { (float) levelsPanel.getX() + 16.0f, 92.0f, 90.0f, 24.0f }, title, col::text2);

        drawHalfPanel (g, posPanel, "POSITIVE PEAKS", col::pos, col::posText, posPct);
        drawHalfPanel (g, negPanel, "NEGATIVE PEAKS", col::neg, col::negText, negPct);

        drawText (g, "BIAS / SKEW", { (float) skewPanel.getX(), (float) skewPanel.getY() + 16.0f, (float) skewPanel.getWidth(), 22.0f },
                  title, col::text, juce::Justification::centred);

        drawText (g, "HARMONICS ADDED", { (float) harmPanel.getX() + 16.0f, (float) harmPanel.getY() + 16.0f, 160.0f, 22.0f }, title, col::text);
        {
            float x = (float) harmPanel.getRight() - 16.0f;
            const auto f = mono (11.0f, false, 0.08f);
            for (auto item : { std::pair<const char*, juce::Colour> { "ODD", col::odd }, { "EVEN", col::pos } })
            {
                const float w = textWidth (f, item.first);
                x -= w;
                drawText (g, item.first, { x, (float) harmPanel.getY() + 16.0f, w + 2.0f, 22.0f }, f, col::muted);
                x -= 12.0f;
                g.setColour (item.second);
                g.fillRect (x, (float) harmPanel.getY() + 23.0f, 8.0f, 8.0f);
                x -= 10.0f;
            }
        }

        drawText (g, "OVERSAMPLING", { (float) osSegment.getX() - 112.0f, 662.0f, 100.0f, 40.0f }, mono (11.0f, false, 0.1f), col::muted,
                  juce::Justification::centredRight);
    }

    // ---- live updates -----------------------------------------------------------------------------
    void timerCallback() override
    {
        scope.refresh();
        curve.refresh();
        meters.refresh();

        if ((++tick & 1) == 0)
            harmonics.refresh();

        auto& an = proc.getAnalysis();
        const float pp = juce::jlimit (0.0f, 1.0f, an.posShaped.load()), np = juce::jlimit (0.0f, 1.0f, an.negShaped.load());

        if (std::abs (pp - posPct) > 0.004f || std::abs (np - negPct) > 0.004f)
        {
            posPct = pp;
            negPct = np;
            repaint (posPanel.withTop (posPanel.getBottom() - 44));
            repaint (negPanel.withTop (negPanel.getBottom() - 44));
        }

        // in Loudness Target mode the plugin chooses the drive, so the Drive slider shows that instead
        const bool loud = proc.apvts.getRawParameterValue (id::loudTarget)->load() > 0.5f;
        driveRow.setDimmed (loud);
        driveRow.setOverrideText (loud ? formatDriveDb (an.autoDriveDb.load()) : juce::String());

        if (shownProgram != proc.getCurrentProgram())
        {
            shownProgram = proc.getCurrentProgram();
            presetBox.repaint();
        }

        if (proc.getActiveSlot() != shownSlot)
            syncSlots();
    }

private:
    static void drawLogo (juce::Graphics& g, juce::Point<float> o)
    {
        auto P = [&] (float x, float y) { return juce::Point<float> (o.x + x, o.y + y); };

        juce::Path body;
        body.startNewSubPath (P (2, 16));
        body.cubicTo (P (6, 16), P (7, 8), P (11, 8));
        body.lineTo (P (15, 8));
        body.cubicTo (P (19, 8), P (19.5f, 25), P (23.5f, 25));
        body.lineTo (P (30, 25));

        strokeGlow (g, body, col::text, 2.4f, 0.5f);

        juce::Path top, bottom;
        top.startNewSubPath (P (11, 8));    top.lineTo (P (15, 8));
        bottom.startNewSubPath (P (23.5f, 25)); bottom.lineTo (P (30, 25));
        strokeGlow (g, top, col::pos, 3.4f, 0.9f);
        strokeGlow (g, bottom, col::neg, 3.4f, 0.9f);
    }

    void drawHalfPanel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& name, juce::Colour c, juce::Colour textCol, float pct)
    {
        g.setColour (c);
        g.fillRect ((float) r.getX() + 16.0f, (float) r.getY() + 22.0f, 10.0f, 10.0f);
        drawText (g, name, { (float) r.getX() + 34.0f, (float) r.getY() + 16.0f, 190.0f, 22.0f }, mono (12.0f, true, 0.14f), col::text);

        const float x = (float) r.getX() + 16.0f, w = (float) r.getWidth() - 32.0f, bottom = (float) r.getBottom() - 16.0f;
        drawText (g, "SAMPLES SHAPED", { x, bottom - 26.0f, 150.0f, 14.0f }, mono (11.0f, false, 0.1f), col::muted);
        drawText (g, juce::String (juce::roundToInt (pct * 100.0f)) + "%", { x + w - 60.0f, bottom - 26.0f, 60.0f, 14.0f },
                  mono (11.0f, true), textCol, juce::Justification::centredRight);

        g.setColour (col::inset);
        g.fillRoundedRectangle (x, bottom - 6.0f, w, 6.0f, 3.0f);
        g.setColour (c);
        g.fillRoundedRectangle (x, bottom - 6.0f, juce::jmax (0.0f, w * pct), 6.0f, 3.0f);
    }

    void stepPreset (int dir)
    {
        const int n = (int) factoryPresets().size();
        proc.setCurrentProgram ((proc.getCurrentProgram() + dir + n) % n);
        presetBox.repaint();
    }

    void syncSlots()
    {
        shownSlot = proc.getActiveSlot();
        slotA.setToggleState (shownSlot == 0, juce::dontSendNotification);
        slotB.setToggleState (shownSlot == 1, juce::dontSendNotification);
    }

    void applyWindow()
    {
        const float ms = windowChoices[(size_t) windowIndex];
        windowBtn.setLabel (juce::String (juce::roundToInt (ms)) + " MS");
        scope.setWindowMs (ms);
    }

    ShearProcessor& proc;

    ScopeComponent scope;
    CurveComponent curve;
    HarmonicsComponent harmonics;
    MetersComponent meters;
    PresetBox presetBox;

    ChipButton prevBtn, nextBtn, slotA, slotB, bypassBtn, windowBtn, deltaBtn, autoGainBtn, dcBtn;
    LoudnessChip loudBtn;
    ChoiceSegment osSegment;
    ChipButton phaseBtn;

    std::array<ParamKnob, 3> posKnobs, negKnobs;
    ParamKnob skewKnob;
    LinearParam driveRow, outputRow, mixRow;

    std::unique_ptr<juce::ButtonParameterAttachment> bypassAtt, deltaAtt, autoAtt, dcAtt, phaseAtt;
    std::unique_ptr<juce::ParameterAttachment> phaseParamAtt;

    const std::array<float, 5> windowChoices { 5.0f, 10.0f, 20.0f, 50.0f, 100.0f };
    int windowIndex = 2;
    int tick = 0, shownProgram = -1, shownSlot = -1;
    float posPct = 0.0f, negPct = 0.0f;
};

// ---------------------------------------------------------------------------------------------
// The editor: a fixed-size canvas that is scaled to fit the window
// ---------------------------------------------------------------------------------------------
ShearEditor::ShearEditor (ShearProcessor& p)
    : juce::AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);

    setResizable (true, true);
    setResizeLimits (kWidth / 2, kHeight / 2, kWidth * 3 / 2, kHeight * 3 / 2);
    getConstrainer()->setFixedAspectRatio ((double) kWidth / (double) kHeight);

    const int w = juce::jlimit (kWidth / 2, kWidth * 3 / 2, (int) p.apvts.state.getProperty ("uiWidth", kWidth));
    setSize (w, juce::roundToInt ((double) w * kHeight / kWidth));
}

ShearEditor::~ShearEditor()
{
    setLookAndFeel (nullptr);
}

void ShearEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg);
}

void ShearEditor::resized()
{
    const float s = (float) getWidth() / (float) kWidth;
    content->setTransform (juce::AffineTransform::scale (s));
    content->setBounds (0, 0, kWidth, kHeight);
    proc.apvts.state.setProperty ("uiWidth", getWidth(), nullptr);
}
