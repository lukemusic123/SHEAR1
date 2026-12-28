#pragma once

#include "../PluginProcessor.h"
#include "Theme.h"

namespace shear::ui
{
// Reads one of the clipper's parameters without going through the host
inline float rawParam (juce::AudioProcessorValueTreeState& s, const char* pid)
{
    return s.getRawParameterValue (pid)->load();
}

// ---------------------------------------------------------------------------------------------
// Scope: the signal going into the clipper, the signal coming out, and what was cut off.
// The two ceiling lines can be dragged.
// ---------------------------------------------------------------------------------------------
class ScopeComponent : public juce::Component
{
public:
    explicit ScopeComponent (ShearProcessor& p)
        : proc (p),
          posAtt (*p.apvts.getParameter (id::posCeil), [this] (float v) { posCeilDb = v; repaint(); }),
          negAtt (*p.apvts.getParameter (id::negCeil), [this] (float v) { negCeilDb = v; repaint(); })
    {
        inTmp.resize ((size_t) ScopeRing::maxReadable);
        outTmp.resize ((size_t) ScopeRing::maxReadable);
        posAtt.sendInitialUpdate();
        negAtt.sendInitialUpdate();
        setMouseCursor (juce::MouseCursor::NormalCursor);
    }

    void setWindowMs (float ms) { windowMs = ms; }

    // called by the editor's timer
    void refresh()
    {
        auto& an = proc.getAnalysis();
        const double sr = an.sampleRate.load();
        const int win = juce::jlimit (64, ScopeRing::maxReadable / 3, (int) (sr * (double) windowMs * 0.001));
        const int M = juce::jmin (win * 3, ScopeRing::maxReadable);

        an.ring.copyLatest (inTmp.data(), outTmp.data(), M);

        double mean = 0.0;
        for (int i = 0; i < M; ++i)
            mean += inTmp[(size_t) i];
        mean /= (double) M;

        // trigger on the most recent rising crossing of the average level, so the picture holds still
        int start = M - win;
        for (int i = M - win; i >= 1; --i)
        {
            if (inTmp[(size_t) i - 1] < (float) mean && inTmp[(size_t) i] >= (float) mean)
            {
                start = i;
                break;
            }
        }

        const float W = (float) getWidth(), H = (float) getHeight();
        const float cy = H * 0.5f, S = H * 0.5f * 0.86f;
        const int nPts = juce::jmin (win, 288);

        std::vector<float> xs ((size_t) nPts), vi ((size_t) nPts), vo ((size_t) nPts);

        for (int k = 0; k < nPts; ++k)
        {
            const int b0 = start + (int) ((int64_t) k * win / nPts);
            const int b1 = juce::jmax (b0 + 1, start + (int) ((int64_t) (k + 1) * win / nPts));

            int best = b0;
            float bestDev = -1.0f;

            for (int j = b0; j < b1 && j < M; ++j)
            {
                const float dev = std::abs (inTmp[(size_t) j] - (float) mean);
                if (dev > bestDev) { bestDev = dev; best = j; }
            }

            xs[(size_t) k] = nPts > 1 ? (float) k * W / (float) (nPts - 1) : 0.0f;
            vi[(size_t) k] = inTmp[(size_t) best];
            vo[(size_t) k] = outTmp[(size_t) best];
        }

        // keep the last few frames as a fading afterimage, like a phosphor screen
        trail[2] = trail[1];
        trail[1] = trail[0];
        trail[0] = outPath;

        inPath.clear();
        outPath.clear();
        fillPos.clear();
        fillNeg.clear();

        auto Y = [cy, S] (float v) { return cy - v * S; };

        for (int k = 0; k < nPts; ++k)
        {
            const auto x = xs[(size_t) k];
            if (k == 0) { inPath.startNewSubPath (x, Y (vi[0])); outPath.startNewSubPath (x, Y (vo[0])); }
            else        { inPath.lineTo (x, Y (vi[(size_t) k])); outPath.lineTo (x, Y (vo[(size_t) k])); }
        }

        constexpr float eps = 0.012f;
        auto isCut = [&] (int k) { return std::abs (vi[(size_t) k]) - std::abs (vo[(size_t) k]) > eps; };

        int k = 0;
        while (k < nPts)
        {
            if (! isCut (k)) { ++k; continue; }

            const int s = k;
            while (k < nPts && isCut (k) && (vi[(size_t) k] > 0.0f) == (vi[(size_t) s] > 0.0f))
                ++k;

            const int a = juce::jmax (0, s - 1), b = juce::jmin (nPts - 1, k);
            juce::Path poly;

            for (int j = a; j <= b; ++j)
            {
                if (j == a) poly.startNewSubPath (xs[(size_t) j], Y (vi[(size_t) j]));
                else        poly.lineTo (xs[(size_t) j], Y (vi[(size_t) j]));
            }

            for (int j = b; j >= a; --j)
                poly.lineTo (xs[(size_t) j], Y (vo[(size_t) j]));

            poly.closeSubPath();
            (vi[(size_t) s] > 0.0f ? fillPos : fillNeg).addPath (poly);
        }

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat();
        const float W = r.getWidth(), H = r.getHeight();
        const float cy = H * 0.5f;

        g.setColour (col::inset);
        g.fillRoundedRectangle (r, 6.0f);

        g.saveState();
        g.reduceClipRegion (getLocalBounds());

        // grid
        g.setColour (col::grid);
        for (int i = 1; i < 8; ++i)
            g.drawVerticalLine (juce::roundToInt ((float) i * W / 8.0f), 0.0f, H);
        g.drawHorizontalLine (juce::roundToInt (H * 0.285f), 0.0f, W);
        g.drawHorizontalLine (juce::roundToInt (H * 0.715f), 0.0f, W);
        g.setColour (col::mid);
        g.drawHorizontalLine (juce::roundToInt (cy), 0.0f, W);

        using J = juce::PathStrokeType;

        // afterimages
        const float trailAlpha[3] = { 0.14f, 0.08f, 0.04f };
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (col::outLine.withAlpha (trailAlpha[i]));
            g.strokePath (trail[(size_t) i], J (2.0f, J::curved, J::rounded));
        }

        g.setColour (col::inLine);
        g.strokePath (inPath, J (1.5f, J::curved, J::rounded));

        // what was removed
        g.setColour (col::pos.withAlpha (0.28f));
        g.strokePath (fillPos, J (4.0f, J::curved, J::rounded));
        g.setColour (col::pos.withAlpha (0.92f));
        g.fillPath (fillPos);
        g.setColour (col::neg.withAlpha (0.28f));
        g.strokePath (fillNeg, J (4.0f, J::curved, J::rounded));
        g.setColour (col::neg.withAlpha (0.92f));
        g.fillPath (fillNeg);

        strokeGlow (g, outPath, col::outLine, 2.0f, 0.8f);

        // ceilings
        const float yPos = ceilY (true), yNeg = ceilY (false);
        const float dash[] = { 5.0f, 4.0f };

        g.setColour (col::pos);
        g.drawDashedLine (juce::Line<float> (0.0f, yPos, W, yPos), dash, 2, 1.2f);
        g.setColour (col::neg);
        g.drawDashedLine (juce::Line<float> (0.0f, yNeg, W, yNeg), dash, 2, 1.2f);

        drawHandle (g, 14.0f, yPos, col::pos, dragging == 1);
        drawHandle (g, 14.0f, yNeg, col::neg, dragging == 2);

        drawPill (g, W - 130.0f, yPos, "POS " + formatDb (posCeilDb), col::pos, col::posText);
        drawPill (g, W - 130.0f, yNeg, "NEG " + formatDb (negCeilDb), col::neg, col::negText);

        g.restoreState();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        setMouseCursor (pick (e.y) != 0 ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = pick (e.y);

        if (dragging == 1) posAtt.beginGesture();
        if (dragging == 2) negAtt.beginGesture();

        mouseDrag (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging == 0)
            return;

        const float H = (float) getHeight();
        const float cy = H * 0.5f, S = H * 0.5f * 0.86f;
        const float lin = dragging == 1 ? (cy - (float) e.y) / S : ((float) e.y - cy) / S;
        const float db = juce::Decibels::gainToDecibels (juce::jlimit (0.0631f, 1.0f, lin));

        (dragging == 1 ? posAtt : negAtt).setValueAsPartOfGesture (db);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging == 1) posAtt.endGesture();
        if (dragging == 2) negAtt.endGesture();
        dragging = 0;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        const int which = pick (e.y);
        if (which == 1) posAtt.setValueAsCompleteGesture (defaults::posCeil);
        if (which == 2) negAtt.setValueAsCompleteGesture (defaults::negCeil);
    }

private:
    float ceilY (bool positive) const
    {
        const float H = (float) getHeight();
        const float cy = H * 0.5f, S = H * 0.5f * 0.86f;
        const float lin = juce::Decibels::decibelsToGain (positive ? posCeilDb : negCeilDb);
        return positive ? cy - lin * S : cy + lin * S;
    }

    int pick (int y) const
    {
        const float dp = std::abs ((float) y - ceilY (true)), dn = std::abs ((float) y - ceilY (false));
        if (juce::jmin (dp, dn) > 10.0f) return 0;
        return dp <= dn ? 1 : 2;
    }

    static void drawHandle (juce::Graphics& g, float x, float y, juce::Colour c, bool active)
    {
        g.setColour (c.withAlpha (active ? 0.35f : 0.18f));
        g.fillEllipse (x - 10.0f, y - 10.0f, 20.0f, 20.0f);
        g.setColour (col::inset);
        g.fillEllipse (x - 7.0f, y - 7.0f, 14.0f, 14.0f);
        g.setColour (c);
        g.fillEllipse (x - 5.0f, y - 5.0f, 10.0f, 10.0f);
    }

    static void drawPill (juce::Graphics& g, float x, float y, const juce::String& t, juce::Colour edge, juce::Colour text)
    {
        const juce::Rectangle<float> r (x, y - 11.0f, 118.0f, 22.0f);
        g.setColour (col::panel);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (edge);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
        drawText (g, t, r, mono (11.0f, true), text, juce::Justification::centred);
    }

    ShearProcessor& proc;
    juce::ParameterAttachment posAtt, negAtt;
    float posCeilDb = defaults::posCeil, negCeilDb = defaults::negCeil;
    float windowMs = 20.0f;
    int dragging = 0;

    std::vector<float> inTmp, outTmp;
    juce::Path inPath, outPath, fillPos, fillNeg;
    std::array<juce::Path, 3> trail;
};

// ---------------------------------------------------------------------------------------------
// Transfer curve: output level against input level, one curve per half.
// Each curve has a handle at its knee that you can drag to change the ceiling.
// ---------------------------------------------------------------------------------------------
class CurveComponent : public juce::Component
{
public:
    explicit CurveComponent (ShearProcessor& p)
        : proc (p),
          posAtt (*p.apvts.getParameter (id::posCeil), [this] (float) { repaint(); }),
          negAtt (*p.apvts.getParameter (id::negCeil), [this] (float) { repaint(); })
    {
        posAtt.sendInitialUpdate();
        negAtt.sendInitialUpdate();
    }

    void refresh()
    {
        auto& an = proc.getAnalysis();
        const float li = an.liveIn.load (std::memory_order_relaxed);
        const float lo = an.liveOut.load (std::memory_order_relaxed);

        if (std::abs (li - liveIn) > 1.0e-4f || std::abs (lo - liveOut) > 1.0e-4f)
        {
            liveIn = li;
            liveOut = lo;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto sq = square();
        const float T = sq.getWidth() * 0.5f;
        const auto c = sq.getCentre();
        auto& s = proc.apvts;

        const auto hp = makeHalf (rawParam (s, id::posCeil), rawParam (s, id::posHard), rawParam (s, id::posShape));
        const auto hn = makeHalf (rawParam (s, id::negCeil), rawParam (s, id::negHard), rawParam (s, id::negShape));

        g.setColour (col::inset);
        g.fillRect (sq);
        g.setColour (col::panelLine);
        g.drawRect (sq, 1.0f);

        g.setColour (col::mid);
        g.drawVerticalLine (juce::roundToInt (c.x), sq.getY(), sq.getBottom());
        g.drawHorizontalLine (juce::roundToInt (c.y), sq.getX(), sq.getRight());

        const float dash[] = { 3.0f, 4.0f };
        g.setColour (col::diag);
        g.drawDashedLine (juce::Line<float> (sq.getX(), sq.getBottom(), sq.getRight(), sq.getY()), dash, 2, 1.0f);

        auto X = [&] (float x) { return c.x + x * T; };
        auto Y = [&] (float y) { return c.y - y * T; };

        juce::Path cp, cn;
        for (int j = 0; j <= 120; ++j)
        {
            const float x = (float) j / 120.0f;
            const float y = shapeMagnitude (x, hp);
            if (j == 0) cp.startNewSubPath (X (x), Y (y)); else cp.lineTo (X (x), Y (y));
        }
        for (int j = 0; j <= 120; ++j)
        {
            const float x = (float) j / 120.0f;
            const float y = shapeMagnitude (x, hn);
            if (j == 0) cn.startNewSubPath (X (-x), Y (-y)); else cn.lineTo (X (-x), Y (-y));
        }

        strokeGlow (g, cp, col::pos, 2.5f, 0.9f);
        strokeGlow (g, cn, col::neg, 2.5f, 0.9f);

        // the live signal: where the sound is on the curve right now
        const float dx = juce::jlimit (-1.0f, 1.0f, liveIn), dy = juce::jlimit (-1.0f, 1.0f, liveOut);
        g.setColour (col::muted);
        g.drawDashedLine (juce::Line<float> (X (dx), c.y, X (dx), Y (dy)), dash, 2, 1.0f);
        g.drawDashedLine (juce::Line<float> (c.x, Y (dy), X (dx), Y (dy)), dash, 2, 1.0f);
        g.setColour (col::outLine);
        g.fillEllipse (X (dx) - 5.5f, Y (dy) - 5.5f, 11.0f, 11.0f);
        g.setColour (dx >= 0.0f ? col::pos : col::neg);
        g.drawEllipse (X (dx) - 5.5f, Y (dy) - 5.5f, 11.0f, 11.0f, 2.0f);

        // knee handles
        const auto hpos = juce::Point<float> (X (hp.c), Y (shapeMagnitude (hp.c, hp)));
        const auto hneg = juce::Point<float> (X (-hn.c), Y (-shapeMagnitude (hn.c, hn)));
        drawHandle (g, hpos, col::pos, dragging == 1);
        drawHandle (g, hneg, col::neg, dragging == 2);

        drawText (g, "IN", juce::Rectangle<float> (sq.getRight() - 34.0f, c.y + 2.0f, 32.0f, 14.0f), mono (11.0f), col::muted, juce::Justification::centredRight);
        drawText (g, "OUT", juce::Rectangle<float> (c.x + 5.0f, sq.getY() + 2.0f, 34.0f, 14.0f), mono (11.0f), col::muted);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragging = 0;
        const auto sq = square();
        const float T = sq.getWidth() * 0.5f;
        const auto c = sq.getCentre();
        auto& s = proc.apvts;

        const auto hp = makeHalf (rawParam (s, id::posCeil), 100.0f, 50.0f);
        const auto hn = makeHalf (rawParam (s, id::negCeil), 100.0f, 50.0f);
        const auto p1 = juce::Point<float> (c.x + hp.c * T, c.y - hp.c * T);
        const auto p2 = juce::Point<float> (c.x - hn.c * T, c.y + hn.c * T);

        const auto m = e.position;
        const float d1 = m.getDistanceFrom (p1), d2 = m.getDistanceFrom (p2);

        if (juce::jmin (d1, d2) < 14.0f)
        {
            dragging = d1 <= d2 ? 1 : 2;
            (dragging == 1 ? posAtt : negAtt).beginGesture();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging == 0)
            return;

        const auto sq = square();
        const float T = sq.getWidth() * 0.5f;
        const auto c = sq.getCentre();

        // distance along the diagonal: right or up for the positive handle, left or down for the negative one
        const float x = (e.position.x - c.x) / T, y = (c.y - e.position.y) / T;
        const float lin = dragging == 1 ? (x + y) * 0.5f : (-x - y) * 0.5f;

        (dragging == 1 ? posAtt : negAtt).setValueAsPartOfGesture (juce::Decibels::gainToDecibels (juce::jlimit (0.0631f, 1.0f, lin)));
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging == 1) posAtt.endGesture();
        if (dragging == 2) negAtt.endGesture();
        dragging = 0;
        repaint();
    }

private:
    juce::Rectangle<float> square() const
    {
        const float s = (float) juce::jmin (getWidth(), getHeight()) - 26.0f;
        return juce::Rectangle<float> (s, s).withCentre (getLocalBounds().toFloat().getCentre());
    }

    static void drawHandle (juce::Graphics& g, juce::Point<float> p, juce::Colour c, bool active)
    {
        g.setColour (c.withAlpha (active ? 0.35f : 0.18f));
        g.fillEllipse (p.x - 9.0f, p.y - 9.0f, 18.0f, 18.0f);
        g.setColour (col::inset);
        g.fillEllipse (p.x - 6.5f, p.y - 6.5f, 13.0f, 13.0f);
        g.setColour (c);
        g.fillEllipse (p.x - 5.0f, p.y - 5.0f, 10.0f, 10.0f);
    }

    ShearProcessor& proc;
    juce::ParameterAttachment posAtt, negAtt;
    float liveIn = 0.0f, liveOut = 0.0f;
    int dragging = 0;
};

// ---------------------------------------------------------------------------------------------
// Harmonics: finds the main pitch of the signal and shows harmonics 2 to 11 of the output
// relative to it.  Needs a reasonably pitched sound to be meaningful.
// ---------------------------------------------------------------------------------------------
class HarmonicsComponent : public juce::Component
{
public:
    explicit HarmonicsComponent (ShearProcessor& p) : proc (p)
    {
        shown.fill (floorDb);
        inRaw.resize ((size_t) N);
        outRaw.resize ((size_t) N);
        fftIn.assign ((size_t) N * 2, 0.0f);
        fftOut.assign ((size_t) N * 2, 0.0f);
    }

    void refresh()
    {
        auto& an = proc.getAnalysis();
        const double sr = an.sampleRate.load();
        an.ring.copyLatest (inRaw.data(), outRaw.data(), N);

        analyse (inRaw, fftIn);
        analyse (outRaw, fftOut);

        const float binHz = (float) (sr / (double) N);
        const int lo = juce::jmax (2, (int) std::ceil (30.0f / binHz));
        const int hi = juce::jmin (N / 2 - 3, (int) (4000.0f / binHz));

        int best = lo;
        for (int i = lo; i <= hi; ++i)
            if (fftIn[(size_t) i] > fftIn[(size_t) best]) best = i;

        const float amp = 4.0f * fftIn[(size_t) best] / (float) N;
        std::array<float, 10> target;
        target.fill (floorDb);

        if (amp > 0.002f)
        {
            // refine the pitch between FFT bins
            auto L = [this] (int i) { return std::log (std::max (fftIn[(size_t) i], 1.0e-9f)); };
            const float a = L (best - 1), b = L (best), c = L (best + 1);
            const float denom = a - 2.0f * b + c;
            const float f0Bin = (float) best + (std::abs (denom) > 1.0e-9f ? 0.5f * (a - c) / denom : 0.0f);

            auto peakAround = [this] (float bin)
            {
                const int centre = juce::roundToInt (bin);
                float m = 0.0f;
                for (int i = juce::jmax (1, centre - 2); i <= centre + 2 && i < N / 2; ++i)
                    m = std::max (m, fftOut[(size_t) i]);
                return m;
            };

            const float fundamental = peakAround (f0Bin);

            if (fundamental > 1.0e-6f)
            {
                for (int k = 2; k <= 11; ++k)
                {
                    const float bin = f0Bin * (float) k;
                    if (juce::roundToInt (bin) + 2 >= N / 2)
                        continue;

                    const float db = 20.0f * std::log10 (std::max (peakAround (bin) / fundamental, 1.0e-6f));
                    target[(size_t) k - 2] = juce::jlimit (floorDb, 0.0f, db);
                }

                pitchHz = f0Bin * binHz;
            }
        }
        else
        {
            pitchHz = 0.0f;
        }

        for (size_t i = 0; i < shown.size(); ++i)
            shown[i] += (target[i] - shown[i]) * (target[i] > shown[i] ? 0.45f : 0.10f);

        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const float W = (float) getWidth();
        const float baseY = 118.0f, chartH = 110.0f, left = 30.0f;

        g.setColour (col::panelLine);
        for (float db : { -12.0f, -24.0f, -36.0f })
        {
            const float y = baseY - (db + 48.0f) / 48.0f * chartH;
            g.drawHorizontalLine (juce::roundToInt (y), left, W);
            drawText (g, minusSign() + juce::String ((int) -db), juce::Rectangle<float> (0.0f, y - 7.0f, 26.0f, 14.0f),
                      mono (11.0f), col::muted, juce::Justification::centredLeft);
        }

        g.setColour (col::mid);
        g.drawHorizontalLine (juce::roundToInt (baseY), left, W);

        double ev = 0.0, od = 0.0;
        const float step = (W - left - 4.0f) / 10.0f;
        const float barW = step * 0.7f;

        for (int i = 0; i < 10; ++i)
        {
            const float h = (shown[(size_t) i] + 48.0f) / 48.0f * chartH;
            const juce::Rectangle<float> bar (left + 4.0f + (float) i * step, baseY - h, barW, h);
            const bool even = (i % 2) == 0;
            const double pw = std::pow (10.0, (double) shown[(size_t) i] / 10.0);
            (even ? ev : od) += pw;

            if (h > 0.5f)
            {
                if (even)
                {
                    g.setColour (col::pos.withAlpha (0.20f));
                    g.fillRect (bar.expanded (2.0f, 2.0f));
                }

                g.setColour (even ? col::pos : col::odd);
                g.fillRect (bar);
            }

            drawText (g, juce::String (i + 2), juce::Rectangle<float> (bar.getX() - 4.0f, baseY + 3.0f, barW + 8.0f, 14.0f),
                      mono (11.0f), col::muted, juce::Justification::centred);
        }

        const float diff = (float) (10.0 * std::log10 ((ev + 1.0e-12) / (od + 1.0e-12)));
        const bool valid = shown[0] > floorDb + 1.0f;
        const bool evenLeads = diff >= 0.0f;

        auto line = juce::Rectangle<float> (0.0f, (float) getHeight() - 18.0f, W, 16.0f);
        drawText (g, evenLeads ? "EVEN LEADS ODD BY" : "ODD LEADS EVEN BY", line, mono (11.0f, false, 0.1f), col::muted);
        drawText (g, valid ? juce::String (evenLeads ? "+" : "") + formatDb (diff) : juce::String ("--"), line,
                  mono (13.0f, true), col::posText, juce::Justification::centredRight);
    }

private:
    static constexpr int order = 13, N = 1 << order;
    static constexpr float floorDb = -48.0f;

    void analyse (const std::vector<float>& src, std::vector<float>& dst)
    {
        std::copy (src.begin(), src.begin() + N, dst.begin());
        std::fill (dst.begin() + N, dst.end(), 0.0f);
        window.multiplyWithWindowingTable (dst.data(), (size_t) N);
        fft.performFrequencyOnlyForwardTransform (dst.data(), true);
    }

    ShearProcessor& proc;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) N, juce::dsp::WindowingFunction<float>::hann };
    std::vector<float> inRaw, outRaw, fftIn, fftOut;
    std::array<float, 10> shown {};
    float pitchHz = 0.0f;
};

// ---------------------------------------------------------------------------------------------
// Level meters: input, gain reduction, output.  Click to reset the peak readouts.
// ---------------------------------------------------------------------------------------------
class MetersComponent : public juce::Component
{
public:
    explicit MetersComponent (ShearProcessor& p) : proc (p) {}

    void refresh()
    {
        auto& an = proc.getAnalysis();

        auto level = [] (float lin) { return juce::Decibels::gainToDecibels (lin, -90.0f); };
        updatePeak (inLevel, inHold, inTimer, level (an.inPeak.exchange (0.0f)));
        updatePeak (outLevel, outHold, outTimer, level (an.outPeak.exchange (0.0f)));

        const float gr = an.grDb.exchange (0.0f);
        grLevel = std::min (gr, std::min (0.0f, grLevel + 0.5f));

        if (gr < grHold)                 { grHold = gr; grTimer = holdTicks; }
        else if (--grTimer <= 0)         { grHold = std::min (0.0f, grHold + 0.8f); }

        repaint();
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        inHold = outHold = -90.0f;
        grHold = 0.0f;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const float colW = 30.0f, gap = ((float) getWidth() - 3.0f * colW) / 2.0f;
        const float barH = 156.0f;

        auto bar = [&] (int idx, const char* name, juce::Colour fill, float fraction, float holdFraction, const juce::String& readout,
                        juce::Colour readoutCol, bool fromTop)
        {
            const float x0 = (float) idx * (colW + gap);
            const juce::Rectangle<float> r (x0 + 6.0f, 0.0f, 18.0f, barH);

            g.setColour (col::inset);
            g.fillRect (r);
            g.setColour (col::panelLine);
            g.drawRect (r, 1.0f);

            auto inner = r.reduced (1.0f);
            const float h = inner.getHeight() * juce::jlimit (0.0f, 1.0f, fraction);

            g.setColour (fill);
            g.fillRect (fromTop ? inner.withHeight (h) : inner.withTop (inner.getBottom() - h));

            if (holdFraction >= 0.0f)
            {
                g.setColour (col::outLine);
                g.fillRect (inner.getX(), inner.getBottom() - inner.getHeight() * juce::jlimit (0.0f, 1.0f, holdFraction) - 1.0f,
                            inner.getWidth(), 2.0f);
            }

            drawText (g, readout, juce::Rectangle<float> (x0 - 6.0f, barH + 4.0f, colW + 12.0f, 14.0f), mono (11.0f, true), readoutCol,
                      juce::Justification::centred);
            drawText (g, name, juce::Rectangle<float> (x0 - 6.0f, barH + 19.0f, colW + 12.0f, 14.0f), mono (11.0f, false, 0.1f), col::muted,
                      juce::Justification::centred);
        };

        auto frac = [] (float db) { return (db + 48.0f) / 48.0f; };
        auto fmt = [] (float db) { return db <= -89.0f ? juce::String ("--") : formatDb (db, 1, false); };

        bar (0, "IN", col::meterIn, frac (inLevel), frac (inHold), fmt (inHold), col::text, false);
        bar (1, "GR", col::pos, -grLevel / 18.0f, -1.0f, grHold < -0.05f ? formatDb (grHold, 1, false) : juce::String ("0.0"), col::posText, true);
        bar (2, "OUT", col::meterOut, frac (outLevel), frac (outHold), fmt (outHold), col::text, false);
    }

private:
    static constexpr int holdTicks = 40;

    void updatePeak (float& level, float& hold, int& timer, float db)
    {
        level = std::max (db, level - 1.2f);

        if (db >= hold) { hold = db; timer = holdTicks; }
        else if (--timer <= 0) hold = std::max (db, hold - 0.8f);
    }

    ShearProcessor& proc;
    float inLevel = -90.0f, inHold = -90.0f, outLevel = -90.0f, outHold = -90.0f, grLevel = 0.0f, grHold = 0.0f;
    int inTimer = 0, outTimer = 0, grTimer = 0;
};

} // namespace shear::ui
