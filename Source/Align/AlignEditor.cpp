#include "Align/AlignEditor.h"

using namespace sg::ui;

namespace
{
const juce::String kDefaultHelp = "Point at anything to see what it does. Scroll on the picture to zoom, drag to look around, double-click to see it all.";
const juce::Colour kRec { 0xffff4f6a };

juce::Font font (float size, bool bold = false) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }

juce::String clock (double seconds)
{
    const int s = (int) std::floor (std::max (0.0, seconds));
    return juce::String (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2);
}

float ease (float x) { x = juce::jlimit (0.0f, 1.0f, x); return 1.0f - std::pow (1.0f - x, 3.0f); }

void panel (juce::Graphics& g, juce::Rectangle<float> b, juce::Colour accent, float glow = 0)
{
    g.setColour (juce::Colour (0x22ffffff));
    g.fillRoundedRectangle (b, 10.0f);
    g.setColour (accent.withAlpha (0.45f + 0.4f * glow));
    g.drawRoundedRectangle (b, 10.0f, 1.2f + glow);
}
}

// ------------------------------------------------------------------ step cards

void StepCard::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    panel (g, b, accent, active ? 0.5f + 0.5f * pulse : 0.0f);

    auto row = b.reduced (12, 10);
    auto circle = row.removeFromLeft (30).removeFromTop (30);
    if (done)
    {
        g.setColour (accent);
        g.fillEllipse (circle);
        g.setColour (colours::bgTop);
        juce::Path tick;
        tick.startNewSubPath (circle.getX() + 8, circle.getCentreY());
        tick.lineTo (circle.getX() + 13, circle.getCentreY() + 5);
        tick.lineTo (circle.getRight() - 7, circle.getY() + 9);
        g.strokePath (tick, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    else
    {
        if (active)
        {
            g.setColour (accent.withAlpha (0.25f * (1.0f - pulse)));
            g.fillEllipse (circle.expanded (6.0f * pulse));
        }
        g.setColour (accent.withAlpha (active ? 1.0f : 0.6f));
        g.drawEllipse (circle.reduced (1), 1.8f);
        g.setFont (font (15, true));
        g.drawText (juce::String (number), circle, juce::Justification::centred);
    }
    row.removeFromLeft (10);
    g.setColour (colours::text);
    g.setFont (font (15, true));
    g.drawText (title, row.removeFromTop (20), juce::Justification::centredLeft);

    if (bigLeft.isNotEmpty())
    {
        auto nums = row.removeFromTop (34);
        g.setFont (font (24, true));
        g.setColour (colours::magenta.withAlpha (0.9f));
        const int wl = juce::GlyphArrangement::getStringWidthInt (font (24, true), bigLeft);
        g.drawText (bigLeft, nums.removeFromLeft ((float) wl + 4), juce::Justification::centredLeft);
        g.setColour (colours::dim);
        g.drawText (juce::CharPointer_UTF8 (" \xe2\x86\x92 "), nums.removeFromLeft (34), juce::Justification::centred);
        g.setColour (accent);
        g.drawText (bigRight, nums, juce::Justification::centredLeft);
    }
    g.setColour (colours::text.withAlpha (0.9f));
    g.setFont (font (12.5f));
    g.drawFittedText (line1, row.removeFromTop (18).toNearestInt(), juce::Justification::centredLeft, 1);
    g.setColour (colours::dim);
    g.setFont (font (12));
    g.drawFittedText (line2, row.removeFromTop (32).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);

    if (showMeter)
    {
        auto m = b.reduced (12, 0).removeFromBottom (14).withTrimmedBottom (6).withTrimmedLeft (40);
        g.setColour (juce::Colour (0x26ffffff));
        g.fillRoundedRectangle (m, 3.0f);
        const float db = meter > 1e-5f ? 20.0f * std::log10 (meter) : -100.0f;
        const float f = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        juce::ColourGradient gr (accent.withAlpha (0.6f), m.getX(), 0, accent, m.getRight(), 0, false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (m.withWidth (m.getWidth() * f), 3.0f);
    }
}

// ------------------------------------------------------------------ drag tile

void DragTile::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    const auto accent = enabledNow ? colours::teal : colours::dim;
    g.setColour (accent.withAlpha (hover && enabledNow ? 0.18f : 0.08f));
    g.fillRoundedRectangle (b, 10.0f);
    juce::Path border;
    border.addRoundedRectangle (b.reduced (1), 10.0f);
    juce::PathStrokeType st (1.4f);
    const float dashes[] = { 6.0f, 4.0f };
    juce::Path dashed;
    st.createDashedStroke (dashed, border, dashes, 2);
    g.setColour (accent.withAlpha (enabledNow ? 0.9f : 0.4f));
    g.fillPath (dashed);

    auto inner = b.reduced (12, 8);
    // a little audio clip icon
    auto icon = inner.removeFromLeft (44).withSizeKeepingCentre (40, 30);
    g.setColour (accent.withAlpha (0.25f));
    g.fillRoundedRectangle (icon, 4.0f);
    g.setColour (accent);
    for (int i = 0; i < 9; ++i)
    {
        const float h = 4.0f + 18.0f * std::abs (std::sin ((float) i * 1.3f));
        g.fillRoundedRectangle (icon.getX() + 4 + i * 3.9f, icon.getCentreY() - h * 0.5f, 2.2f, h, 1.0f);
    }
    inner.removeFromLeft (10);
    g.setColour (enabledNow ? colours::text : colours::dim);
    g.setFont (font (14, true));
    g.drawText (dragging ? "Saving..." : "Drag to a track", inner.removeFromTop (inner.getHeight() * 0.5f), juce::Justification::bottomLeft);
    g.setColour (colours::dim);
    g.setFont (font (12));
    g.drawText (enabledNow ? "the aligned part, as audio" : "after you align a part", inner, juce::Justification::topLeft);
}

void DragTile::mouseDrag (const juce::MouseEvent& e)
{
    if (! enabledNow || dragging || e.getDistanceFromDragStart() < 6) return;
    dragging = true; repaint();
    const auto f = proc.exportForDrag();
    dragging = false; repaint();
    if (f.existsAsFile())
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

// ------------------------------------------------------------------ the picture

void TakeView::tick()
{
    anim += 1.0f / 30.0f;
    if (morph < 1.0f) morph = std::min (1.0f, morph + 1.0f / 40.0f);
}

void TakeView::mouseDown (const juce::MouseEvent& e) { dragA = viewA; dragB = viewB; dragX = (float) e.x; }

void TakeView::mouseDrag (const juce::MouseEvent& e)
{
    const double span = dragB - dragA;
    const double d = -(e.x - dragX) / std::max (1.0, (double) getWidth() - 90) * span;
    viewA = juce::jlimit (0.0, 1.0 - span, dragA + d);
    viewB = viewA + span;
    repaint();
}

void TakeView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const double span = viewB - viewA;
    const double at = viewA + span * juce::jlimit (0.0, 1.0, (e.x - 80.0) / std::max (1.0, getWidth() - 90.0));
    const double factor = std::pow (0.85, (w.deltaY != 0 ? w.deltaY : w.deltaX) * 4.0);
    const double ns = juce::jlimit (0.01, 1.0, span * factor);
    viewA = juce::jlimit (0.0, 1.0 - ns, at - (at - viewA) * ns / span);
    viewB = viewA + ns;
    repaint();
}

void TakeView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (1.0f);
    panel (g, b, colours::ice);
    const auto ph = proc.getPhase();
    auto area = b.reduced (12, 10);

    if (ph == AlignProcessor::Armed || ph == AlignProcessor::Recording) { paintLive (g, area); return; }
    if (! ov.hasAligned) { paintEmpty (g, area); return; }

    // lanes
    auto labels = area.removeFromLeft (70);
    auto ruler = area.removeFromTop (18);
    labels.removeFromTop (18);
    const float laneH = area.getHeight() * 0.38f;
    auto leadLane = area.removeFromTop (laneH);
    area.removeFromTop (6);
    auto partLane = area.removeFromTop (laneH);
    area.removeFromTop (6);
    auto moveLane = area;

    const int C = (int) ov.guideMin.size();
    if (C == 0) return;
    const double c0 = viewA * C, c1 = viewB * C;
    const float W = leadLane.getWidth();
    const double colsPerPx = (c1 - c0) / W;
    const double secPerCol = (double) ov.length / ov.sr / C;

    // ruler: song time
    {
        g.setFont (font (11));
        const double t0 = (ov.start / ov.sr) + c0 * secPerCol, t1 = (ov.start / ov.sr) + c1 * secPerCol;
        const double spanS = t1 - t0;
        double step = 0.5;
        for (double s : { 0.5, 1.0, 2.0, 5.0, 10.0, 15.0, 30.0, 60.0 }) { step = s; if (spanS / s <= 10) break; }
        for (double s = std::ceil (t0 / step) * step; s <= t1; s += step)
        {
            const float x = ruler.getX() + (float) ((s - t0) / spanS) * W;
            g.setColour (juce::Colour (0x18ffffff));
            g.drawVerticalLine ((int) x, ruler.getBottom(), moveLane.getBottom());
            g.setColour (colours::dim);
            g.drawText (step < 1 ? juce::String (s, 1) + "s" : clock (s), juce::Rectangle<float> (x + 3, ruler.getY(), 50, 16), juce::Justification::centredLeft);
        }
    }

    auto lane = [&] (juce::Rectangle<float> r, const std::vector<float>& mn, const std::vector<float>& mx, juce::Colour col,
                     const std::function<float (int)>& pxShift)
    {
        float peak = 1e-3f;
        for (size_t i = 0; i < mx.size(); ++i) peak = std::max ({ peak, mx[i], -mn[i] });
        const float half = r.getHeight() * 0.5f / peak * 0.95f;
        const float cy = r.getCentreY();
        g.setColour (col);
        for (int x = 0; x < (int) W; ++x)
        {
            const int a = (int) (c0 + x * colsPerPx), z = std::max (a + 1, (int) (c0 + (x + 1) * colsPerPx));
            float lo = 0, hi = 0;
            for (int c = a; c < z && c < C; ++c) { lo = std::min (lo, mn[(size_t) c]); hi = std::max (hi, mx[(size_t) c]); }
            if (hi - lo < 1e-5f) continue;
            const float xs = r.getX() + (float) x + (pxShift ? pxShift (a) : 0.0f);
            if (xs < r.getX() || xs > r.getRight()) continue;
            g.drawVerticalLine ((int) xs, cy - hi * half, cy - lo * half + 1.0f);
        }
    };

    g.setColour (colours::amber.withAlpha (0.06f)); g.fillRoundedRectangle (leadLane, 6);
    g.setColour (colours::teal.withAlpha (0.05f)); g.fillRoundedRectangle (partLane, 6);
    lane (leadLane, ov.guideMin, ov.guideMax, colours::amber.withAlpha (0.9f), {});
    // the aligned part glides from where it was to where it is now
    const float m = ease (morph);
    const double pxPerMs = (ov.sr / 1000.0) / ((double) ov.length / C) / colsPerPx;
    lane (partLane, ov.alignedMin, ov.alignedMax, colours::teal.withAlpha (0.9f),
          [&] (int c) { return m >= 1.0f ? 0.0f : (float) (ov.shiftMs[(size_t) juce::jlimit (0, C - 1, c)] * pxPerMs) * (1.0f - m); });
    // where it was: an outline over the top
    {
        float peak = 1e-3f;
        for (size_t i = 0; i < ov.alignedMax.size(); ++i) peak = std::max ({ peak, ov.alignedMax[i], -ov.alignedMin[i] });
        const float half = partLane.getHeight() * 0.5f / peak * 0.95f, cy = partLane.getCentreY();
        juce::Path top, bot;
        bool open = false;
        for (int x = 0; x < (int) W; ++x)
        {
            const int a = (int) (c0 + x * colsPerPx), z = std::max (a + 1, (int) (c0 + (x + 1) * colsPerPx));
            float lo = 0, hi = 0;
            for (int c = a; c < z && c < C; ++c) { lo = std::min (lo, ov.dubMin[(size_t) c]); hi = std::max (hi, ov.dubMax[(size_t) c]); }
            const float px = partLane.getX() + (float) x;
            if (hi - lo < 2e-3f * peak) { open = false; continue; }
            if (! open) { top.startNewSubPath (px, cy - hi * half); bot.startNewSubPath (px, cy - lo * half); open = true; }
            else { top.lineTo (px, cy - hi * half); bot.lineTo (px, cy - lo * half); }
        }
        g.setColour (colours::magenta.withAlpha (0.85f));
        g.strokePath (top, juce::PathStrokeType (1.3f));
        g.strokePath (bot, juce::PathStrokeType (1.3f));
    }

    // how far each moment moved
    {
        g.setColour (colours::violet.withAlpha (0.06f)); g.fillRoundedRectangle (moveLane, 6);
        float lo = 1e9f, hi = -1e9f;
        for (auto v : ov.shiftMs) { lo = std::min (lo, v); hi = std::max (hi, v); }
        const float mid = 0.5f * (lo + hi), range = std::max (5.0f, 0.5f * (hi - lo)) * 1.15f;
        juce::Path p;
        for (int x = 0; x < (int) W; ++x)
        {
            const int c = juce::jlimit (0, C - 1, (int) (c0 + x * colsPerPx));
            const float y = moveLane.getCentreY() - (ov.shiftMs[(size_t) c] - mid) / range * moveLane.getHeight() * 0.45f;
            if (x == 0) p.startNewSubPath (moveLane.getX(), y); else p.lineTo (moveLane.getX() + (float) x, y);
        }
        g.setColour (juce::Colour (0x20ffffff));
        g.drawHorizontalLine ((int) moveLane.getCentreY(), moveLane.getX(), moveLane.getRight());
        g.setColour (colours::violet);
        g.strokePath (p, juce::PathStrokeType (1.6f));
        g.setFont (font (10.5f));
        g.setColour (colours::dim);
        g.drawText ("earlier", moveLane.withHeight (14).translated (-2, 1), juce::Justification::topRight);
        g.drawText ("later", moveLane.withTrimmedTop (moveLane.getHeight() - 14).translated (-2, -1), juce::Justification::bottomRight);
    }

    // labels
    g.setFont (font (12, true));
    g.setColour (colours::amber); g.drawText ("Lead", labels.withY (leadLane.getY()).withHeight (leadLane.getHeight()), juce::Justification::centredLeft);
    g.setColour (colours::teal); g.drawText ("Your part", labels.withY (partLane.getY()).withHeight (partLane.getHeight()), juce::Justification::centredLeft);
    g.setColour (colours::violet); g.drawText ("Moved", labels.withY (moveLane.getY()).withHeight (moveLane.getHeight()), juce::Justification::centredLeft);

    // legend
    {
        g.setFont (font (11));
        auto lg = partLane.reduced (8, 4).removeFromTop (14).withTrimmedLeft (partLane.getWidth() - 290);
        auto dot = [&] (juce::Colour c, const juce::String& t, float w)
        {
            auto r = lg.removeFromLeft (w);
            g.setColour (c); g.fillEllipse (r.getX(), r.getCentreY() - 4, 8, 8);
            g.setColour (colours::dim); g.drawText (t, r.withTrimmedLeft (12), juce::Justification::centredLeft);
        };
        dot (colours::magenta, "where your part was", 150);
        dot (colours::teal, "where it is now", 120);
    }

    // playhead
    const auto t = proc.playheadSample.load();
    if (proc.transportPlaying.load() && t >= ov.start && t < ov.start + ov.length)
    {
        const double c = (double) (t - ov.start) / ov.length * C;
        if (c >= c0 && c <= c1)
        {
            const float x = leadLane.getX() + (float) ((c - c0) / colsPerPx);
            g.setColour (juce::Colours::white.withAlpha (0.15f));
            g.fillRect (x - 3, leadLane.getY(), 6.0f, moveLane.getBottom() - leadLane.getY());
            g.setColour (juce::Colours::white);
            g.drawVerticalLine ((int) x, leadLane.getY(), moveLane.getBottom());
        }
    }

    // re-aligning after a settings change
    if (ph == AlignProcessor::Aligning)
    {
        const float x = leadLane.getX() + std::fmod (anim * 0.6f, 1.0f) * W;
        juce::ColourGradient sh (colours::teal.withAlpha (0.0f), x - 80, 0, colours::teal.withAlpha (0.25f), x, 0, false);
        g.setGradientFill (sh);
        g.fillRect (juce::Rectangle<float> (x - 80, partLane.getY(), 80, partLane.getHeight()));
    }
}

void TakeView::paintEmpty (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto ph = proc.getPhase();
    if (ph == AlignProcessor::Aligning)
    {
        const float p = proc.alignProgress();
        auto bar = area.withSizeKeepingCentre (std::min (520.0f, area.getWidth() - 40), 12);
        g.setColour (juce::Colour (0x26ffffff));
        g.fillRoundedRectangle (bar, 6);
        juce::ColourGradient gr (colours::magenta, bar.getX(), 0, colours::teal, bar.getRight(), 0, false);
        g.setGradientFill (gr);
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * p), 6);
        const float x = bar.getX() + std::fmod (anim * 0.5f, 1.0f) * bar.getWidth() * p;
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillEllipse (x - 6, bar.getY(), 12, 12);
        g.setColour (colours::text);
        g.setFont (font (18, true));
        g.drawText ("Lining your part up with the lead   " + juce::String (juce::roundToInt (p * 100)) + "%",
                    bar.translated (0, -40).withHeight (26), juce::Justification::centred);
        return;
    }

    // how it works, in three steps, with a little flow between them
    const juce::String titles[3] = { "Send the lead here", "Capture your part", "It lines up by itself" };
    const juce::String lines[3] = {
        "In this plugin, turn on Sidechain and pick your lead vocal track under Audio From.",
        "Press Capture, then play the song over the part you want to tighten.",
        "Stop playback. Your part is lined up and plays back in place, right on this track." };
    const juce::Colour cols[3] = { colours::amber, colours::magenta, colours::teal };
    const float w = area.getWidth() / 3.0f;
    const float cy = area.getY() + area.getHeight() * 0.38f;
    for (int i = 0; i < 3; ++i)
    {
        const float cx = area.getX() + w * (i + 0.5f);
        if (i < 2)
        {
            const float x0 = cx + 34, x1 = cx + w - 34;
            g.setColour (juce::Colour (0x30ffffff));
            g.drawLine (x0, cy, x1, cy, 1.5f);
            for (int k = 0; k < 3; ++k)
            {
                const float f = std::fmod (anim * 0.35f + k / 3.0f, 1.0f);
                g.setColour (cols[i + 1].withAlpha (0.8f * std::sin (f * juce::MathConstants<float>::pi)));
                g.fillEllipse (x0 + (x1 - x0) * f - 3, cy - 3, 6, 6);
            }
        }
        const float pulse = 0.5f + 0.5f * std::sin (anim * 2.0f + i);
        g.setColour (cols[i].withAlpha (0.12f + 0.08f * pulse));
        g.fillEllipse (cx - 30, cy - 30, 60, 60);
        g.setColour (cols[i]);
        g.drawEllipse (cx - 26, cy - 26, 52, 52, 2.0f);
        g.setFont (font (22, true));
        g.drawText (juce::String (i + 1), juce::Rectangle<float> (cx - 26, cy - 26, 52, 52), juce::Justification::centred);
        g.setColour (colours::text);
        g.setFont (font (15, true));
        g.drawText (titles[i], juce::Rectangle<float> (cx - w * 0.5f, cy + 40, w, 22), juce::Justification::centred);
        g.setColour (colours::dim);
        g.setFont (font (12.5f));
        g.drawFittedText (lines[i], juce::Rectangle<float> (cx - w * 0.42f, cy + 64, w * 0.84f, 54).toNearestInt(), juce::Justification::centredTop, 3, 1.0f);
    }
}

void TakeView::paintLive (juce::Graphics& g, juce::Rectangle<float> area)
{
    const bool rec = proc.getPhase() == AlignProcessor::Recording;
    auto top = area.removeFromTop (40);
    const float pulse = 0.5f + 0.5f * std::sin (anim * 6.0f);
    g.setColour ((rec ? kRec : colours::magenta).withAlpha (rec ? 0.5f + 0.5f * pulse : 0.9f));
    if (rec) g.fillEllipse (top.getX() + 4, top.getCentreY() - 8, 16, 16);
    else
    {
        g.drawEllipse (top.getX() + 4, top.getCentreY() - 8, 16, 16, 2.0f);
        g.setColour (colours::magenta.withAlpha (0.4f * (1 - pulse)));
        g.drawEllipse (top.getX() + 4 - 8 * pulse, top.getCentreY() - 8 - 8 * pulse, 16 + 16 * pulse, 16 + 16 * pulse, 1.5f);
    }
    g.setColour (colours::text);
    g.setFont (font (20, true));
    g.drawText (rec ? "Capturing   " + clock (proc.recordedSeconds.load()) : juce::String ("Waiting for you to press play in Ableton"),
                top.withTrimmedLeft (30), juce::Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (font (12.5f));
    g.drawText (rec ? "Stop playback (or press Stop and align) when the part is done." : "Play from a little before the part starts.",
                top.withTrimmedLeft (30), juce::Justification::centredRight);

    area.removeFromTop (8);
    auto lead = area.removeFromTop (area.getHeight() * 0.5f - 4);
    area.removeFromTop (8);
    auto part = area;
    auto draw = [&] (juce::Rectangle<float> r, const std::vector<float>& v, juce::Colour c, const juce::String& name)
    {
        g.setColour (c.withAlpha (0.06f)); g.fillRoundedRectangle (r, 6);
        g.setColour (c); g.setFont (font (12, true));
        g.drawText (name, r.reduced (8, 4), juce::Justification::topLeft);
        const int n = (int) v.size();
        const float step = 3.0f;
        for (int i = 0; i < n; ++i)
        {
            const float x = r.getRight() - (n - i) * step;
            if (x < r.getX()) continue;
            const float db = v[(size_t) i] > 1e-5f ? 20.0f * std::log10 (v[(size_t) i]) : -100.0f;
            const float h = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f) * r.getHeight() * 0.85f;
            g.setColour (c.withAlpha (0.35f + 0.6f * (float) i / std::max (1, n)));
            g.fillRoundedRectangle (x, r.getCentreY() - h * 0.5f, step - 1.0f, std::max (1.0f, h), 1.0f);
        }
    };
    draw (lead, liveGuide, colours::amber, "Lead (from the sidechain)");
    draw (part, liveDub, colours::magenta, "Your part (this track)");
}

// ------------------------------------------------------------------ editor

AlignEditor::AlignEditor (AlignProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    auto hover = [this] (const juce::String& n, const juce::String& h) { showHelp (n, h); };

    for (auto* c : { &leadCard, &captureCard, &alignedCard }) addAndMakeVisible (*c);
    leadCard.showMeter = true;

    captureButton.setColour (juce::TextButton::buttonColourId, colours::magenta.withAlpha (0.75f));
    captureButton.onClick = [this] { proc.pressCapture(); timerCallback(); };
    captureButton.setTooltip ("Press, then play the part in Ableton. When you stop playback it lines up by itself.");
    addAndMakeVisible (captureButton);

    settings.hover = hover;
    auto& st = proc.state;
    settings.add (st, "tightness", "Tightness", "How much of the timing difference to remove. 100% lines it up fully; lower keeps some of the natural looseness.");
    settings.add (st, "max_shift", "Max move", "The furthest any word may move, beyond the overall offset. Raise it for very loose takes.");
    settings.add (st, "smoothness", "Smoothness", "How gently notes may be sped up or slowed down. Higher sounds smoother and more natural; lower pulls every word tighter to the lead.");
    settings.add (st, "match_ends", "Match word ends", "Also fade your part out where the lead stops, so endings and breaths cut off together.");
    settings.add (st, "hear", "Hear", "Aligned plays the lined-up part. Original plays the take as it was, to compare.");
    addAndMakeVisible (settings);

    dragTile.setTooltip ("Drag this onto an audio track in Ableton. Drop it at the very start of the song (bar 1) and turn Warp off, and it lands exactly in time.");
    dragTile.onHover = [this] { showHelp ("Drag to a track", "Drop at bar 1 with Warp off and it lands exactly in time. Handy if you want to edit the result or free up the plugin."); };
    addAndMakeVisible (dragTile);

    filesButton.onClick = [this] { auto f = proc.takeFolder(); if (f.isDirectory()) f.revealToUser(); };
    filesButton.setTooltip ("Open the folder with this take's files: the lead, your original part and the aligned audio.");
    clearButton.onClick = [this] { proc.clearTake(); seenVersion = -1; };
    clearButton.setTooltip ("Forget this take. The track plays as it was recorded.");
    addAndMakeVisible (filesButton);
    addAndMakeVisible (clearButton);

    status.setFont (font (13.5f));
    status.setColour (juce::Label::textColourId, colours::text);
    addAndMakeVisible (status);
    helpLine.setFont (font (12.5f));
    helpLine.setColour (juce::Label::textColourId, colours::dim);
    helpLine.setText (kDefaultHelp, juce::dontSendNotification);
    addAndMakeVisible (helpLine);
    addAndMakeVisible (view);

    setResizable (true, true);
    setResizeLimits (860, 560, 1900, 1100);
    setSize (1100, 660);
    timerCallback();
    startTimerHz (30);
}

AlignEditor::~AlignEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AlignEditor::showHelp (const juce::String& name, const juce::String& help)
{
    helpLine.setText (name + ": " + help, juce::dontSendNotification);
}

void AlignEditor::paint (juce::Graphics& g)
{
    paintBackground (g, getLocalBounds(), "Vocal Align", "Lines up doubles, harmonies and ad-libs with the lead");
}

void AlignEditor::resized()
{
    auto b = getLocalBounds().reduced (14, 0);
    b.removeFromTop (58);
    auto cards = b.removeFromTop (104);
    const int gap = 10, cw = (cards.getWidth() - 2 * gap) / 3;
    leadCard.setBounds (cards.removeFromLeft (cw)); cards.removeFromLeft (gap);
    captureCard.setBounds (cards.removeFromLeft (cw)); cards.removeFromLeft (gap);
    alignedCard.setBounds (cards);
    captureButton.setBounds (captureCard.getBounds().removeFromBottom (40).reduced (14, 6).withTrimmedLeft (40));

    b.removeFromTop (6);
    status.setBounds (b.removeFromTop (24));
    helpLine.setBounds (b.removeFromBottom (26));
    auto bottom = b.removeFromBottom (122);
    b.removeFromBottom (8);
    view.setBounds (b);

    auto buttons = bottom.removeFromRight (120);
    bottom.removeFromRight (10);
    auto drag = bottom.removeFromRight (std::min (300, bottom.getWidth() / 3));
    bottom.removeFromRight (10);
    settings.setBounds (bottom);
    dragTile.setBounds (drag.withSizeKeepingCentre (drag.getWidth(), 76));
    buttons = buttons.withSizeKeepingCentre (buttons.getWidth(), 76);
    filesButton.setBounds (buttons.removeFromTop (34));
    buttons.removeFromTop (8);
    clearButton.setBounds (buttons.removeFromTop (34));
}

void AlignEditor::refreshCards()
{
    const auto ph = proc.getPhase();
    const float pulse = 0.5f + 0.5f * std::sin (view.anim * 4.0f);

    // 1: the lead
    const bool connected = proc.guideConnected.load();
    const bool hearing = guideMeter > 0.003f;
    leadCard.meter = guideMeter;
    leadCard.done = connected && (hearing || view.ov.hasAligned);
    leadCard.active = ! leadCard.done && ph != AlignProcessor::Ready;
    leadCard.pulse = pulse;
    if (! connected)
    {
        leadCard.line1 = "Sidechain is off";
        leadCard.line2 = "Turn on Sidechain in this plugin and pick the lead under Audio From.";
    }
    else if (hearing) { leadCard.line1 = "Hearing the lead"; leadCard.line2 = "It's coming in on the sidechain."; }
    else { leadCard.line1 = "Sidechain is on"; leadCard.line2 = "Nothing playing from it right now. Check Audio From points at the lead."; }

    // 2: capture
    captureCard.active = ph == AlignProcessor::Armed || ph == AlignProcessor::Recording || (ph == AlignProcessor::Idle && leadCard.done);
    captureCard.done = view.ov.hasAligned && ph != AlignProcessor::Armed && ph != AlignProcessor::Recording;
    captureCard.pulse = pulse;
    switch (ph)
    {
        case AlignProcessor::Idle:      captureCard.line1 = "Press Capture, then play the song"; captureCard.line2 = {}; break;
        case AlignProcessor::Armed:     captureCard.line1 = "Waiting for playback to start"; captureCard.line2 = {}; break;
        case AlignProcessor::Recording: captureCard.line1 = "Capturing  " + clock (proc.recordedSeconds.load()); captureCard.line2 = {}; break;
        case AlignProcessor::Aligning:  captureCard.line1 = "Captured"; captureCard.line2 = {}; break;
        case AlignProcessor::Ready:     captureCard.line1 = "Captured. Press again to redo it."; captureCard.line2 = {}; break;
    }

    // 3: result
    alignedCard.done = view.ov.hasAligned && ph != AlignProcessor::Aligning;
    alignedCard.active = ph == AlignProcessor::Aligning;
    alignedCard.pulse = pulse;
    if (view.ov.hasAligned)
    {
        auto f = [] (double v) { return (v < 10 ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + " ms"; };
        alignedCard.bigLeft = f (view.ov.avgBeforeMs);
        alignedCard.bigRight = f (view.ov.avgAfterMs);
        alignedCard.line1 = juce::String (view.ov.wordsMoved) + " words moved, average timing gap before and after";
        alignedCard.line2 = {};
    }
    else
    {
        alignedCard.bigLeft = alignedCard.bigRight = {};
        alignedCard.line1 = ph == AlignProcessor::Aligning ? "Lining up... " + juce::String (juce::roundToInt (proc.alignProgress() * 100)) + "%" : "Nothing aligned yet";
        alignedCard.line2 = "Plays back in place on this track.";
    }
    for (auto* c : { &leadCard, &captureCard, &alignedCard }) c->repaint();
}

void AlignEditor::timerCallback()
{
    const auto ph = proc.getPhase();
    const float g = proc.guideLevel.exchange (0.0f), d = proc.dubLevel.exchange (0.0f);
    guideMeter = std::max (g, guideMeter * 0.86f);
    dubMeter = std::max (d, dubMeter * 0.86f);

    if (ph == AlignProcessor::Recording)
    {
        view.liveGuide.push_back (guideMeter); view.liveDub.push_back (dubMeter);
        const size_t keep = 800;
        if (view.liveGuide.size() > keep) { view.liveGuide.erase (view.liveGuide.begin()); view.liveDub.erase (view.liveDub.begin()); }
    }
    else if (ph == AlignProcessor::Armed) { view.liveGuide.clear(); view.liveDub.clear(); }

    if (proc.overviewVersion() != seenVersion)
    {
        seenVersion = proc.overviewVersion();
        const bool had = view.ov.hasAligned && view.ov.length == proc.getOverview().length;
        view.ov = proc.getOverview();
        if (view.ov.hasAligned && ! had) { view.morph = 0.0f; view.viewA = 0; view.viewB = 1; }
    }

    juce::String label;
    switch (ph)
    {
        case AlignProcessor::Idle:      label = "Capture"; break;
        case AlignProcessor::Ready:     label = "Capture again"; break;
        case AlignProcessor::Armed:     label = "Cancel"; break;
        case AlignProcessor::Recording: label = "Stop and align"; break;
        case AlignProcessor::Aligning:  label = "Aligning " + juce::String (juce::roundToInt (proc.alignProgress() * 100)) + "%"; break;
    }
    captureButton.setButtonText (label);
    captureButton.setEnabled (ph != AlignProcessor::Aligning);
    captureButton.setColour (juce::TextButton::buttonColourId,
                             (ph == AlignProcessor::Recording ? kRec : colours::magenta).withAlpha (ph == AlignProcessor::Armed ? 0.45f : 0.75f));

    const bool canDrag = view.ov.hasAligned && ph == AlignProcessor::Ready;
    if (dragTile.enabledNow != canDrag) { dragTile.enabledNow = canDrag; dragTile.repaint(); }
    filesButton.setEnabled (view.ov.hasAligned);
    clearButton.setEnabled (view.ov.hasAligned && ph == AlignProcessor::Ready);

    status.setText (proc.getMessage(), juce::dontSendNotification);
    refreshCards();
    view.tick();
    view.repaint();
}
