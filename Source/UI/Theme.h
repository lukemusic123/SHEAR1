#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#if SHEAR_HAS_FONTS
 #include <BinaryData.h>
#endif

// The "Phosphor scope" look: near-black green, glowing phosphor green for the positive half
// of the wave and hot magenta for the negative half.

namespace shear::ui
{
namespace col
{
    inline const juce::Colour bg         { 0xff030604 };
    inline const juce::Colour headerBg   { 0xff050a07 };
    inline const juce::Colour headerLine { 0xff12361f };
    inline const juce::Colour panel      { 0xff060c08 };
    inline const juce::Colour panelLine  { 0xff12361f };
    inline const juce::Colour btnLine    { 0xff1b4a2c };
    inline const juce::Colour mid        { 0xff17462a };
    inline const juce::Colour text       { 0xffd6ffe6 };
    inline const juce::Colour text2      { 0xff8eddaa };
    inline const juce::Colour muted      { 0xff6fa886 };
    inline const juce::Colour inset      { 0xff020403 };
    inline const juce::Colour grid       { 0xff0d2415 };
    inline const juce::Colour inLine     { 0xff2f7a4b };
    inline const juce::Colour outLine    { 0xffe6ffef };
    inline const juce::Colour pos        { 0xff39ff88 };
    inline const juce::Colour posText    { 0xff7dffb0 };
    inline const juce::Colour neg        { 0xffff3daa };
    inline const juce::Colour negText    { 0xffff7cc6 };
    inline const juce::Colour knobTrack  { 0xff0f2a18 };
    inline const juce::Colour capFill    { 0xff07110b };
    inline const juce::Colour ptr        { 0xffd6ffe6 };
    inline const juce::Colour skewCol    { 0xffbfffd8 };
    inline const juce::Colour odd        { 0xff2f7a4b };
    inline const juce::Colour meterIn    { 0xff3fa66a };
    inline const juce::Colour meterOut   { 0xff8eddaa };
    inline const juce::Colour activeBg   { 0xff39ff88 };
    inline const juce::Colour activeText { 0xff021008 };
    inline const juce::Colour diag       { 0xff1f5a37 };
}

inline juce::Typeface::Ptr getTypeface (bool bold)
{
#if SHEAR_HAS_FONTS
    static const juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (
        BinaryData::JetBrainsMonoMedium_ttf, (size_t) BinaryData::JetBrainsMonoMedium_ttfSize);
    static const juce::Typeface::Ptr heavy = juce::Typeface::createSystemTypefaceFor (
        BinaryData::JetBrainsMonoBold_ttf, (size_t) BinaryData::JetBrainsMonoBold_ttfSize);
    return bold ? heavy : regular;
#else
    juce::ignoreUnused (bold);
    return {};
#endif
}

// `size` is the text size in pixels, `tracking` is extra letter spacing as a fraction of the size.
inline juce::Font mono (float size, bool bold = false, float tracking = 0.0f)
{
    auto o = juce::FontOptions().withPointHeight (size).withKerningFactor (tracking);

    if (auto tf = getTypeface (bold))
        o = o.withTypeface (tf);
    else
        o = o.withName (juce::Font::getDefaultMonospacedFontName()).withStyle (bold ? "Bold" : "Regular");

    return juce::Font (o);
}

inline juce::String minusSign()  { return juce::String::charToString ((juce::juce_wchar) 0x2212); }
inline juce::String timesSign()  { return juce::String::charToString ((juce::juce_wchar) 0x00d7); }

// "-4.7 dB" with a proper minus sign
inline juce::String formatDb (double v, int decimals = 1, bool withUnit = true)
{
    auto s = juce::String (v, decimals);
    if (s.startsWithChar ('-')) s = minusSign() + s.substring (1);
    return withUnit ? s + " dB" : s;
}

inline juce::String formatPercent (double v, bool sign = false)
{
    const int r = juce::roundToInt (v);
    auto s = juce::String (std::abs (r)) + "%";
    if (r < 0) return minusSign() + s;
    return (sign && r > 0 ? "+" : "") + s;
}

inline void drawText (juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r,
                      const juce::Font& f, juce::Colour c,
                      juce::Justification j = juce::Justification::centredLeft)
{
    g.setFont (f);
    g.setColour (c);
    g.drawText (s, r, j, false);
}

// Soft glow: the same stroke drawn a few times, wider and fainter.
inline void strokeGlow (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, float glow = 1.0f)
{
    using J = juce::PathStrokeType;
    g.setColour (c.withAlpha (0.07f * glow));  g.strokePath (p, J (width + 7.0f, J::curved, J::rounded));
    g.setColour (c.withAlpha (0.14f * glow));  g.strokePath (p, J (width + 4.0f, J::curved, J::rounded));
    g.setColour (c.withAlpha (0.30f * glow));  g.strokePath (p, J (width + 1.8f, J::curved, J::rounded));
    g.setColour (c);                           g.strokePath (p, J (width, J::curved, J::rounded));
}

inline void fillPanel (juce::Graphics& g, juce::Rectangle<float> r)
{
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (col::panelLine);
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
}

} // namespace shear::ui
