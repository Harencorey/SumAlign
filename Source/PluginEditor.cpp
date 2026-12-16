#include "PluginEditor.h"

using namespace juce;

namespace colours
{
    const Colour bg      { 0xff141518 };
    const Colour panel   { 0xff1c1e22 };
    const Colour edge    { 0xff2b2e34 };
    const Colour text    { 0xffd9dadd };
    const Colour dim     { 0xff7d828c };
    const Colour accent  { 0xffe8b04a };   // amber (Norka)
    const Colour good    { 0xff3fbf8f };   // green: summing
    const Colour bad     { 0xffe5604f };   // red: cancelling
    const Colour phase   { 0xff5aa9e6 };   // blue: phase rotation
}

//==============================================================================
SumAlignLook::SumAlignLook()
{
    setColour (Slider::textBoxTextColourId, colours::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, colours::accent.withAlpha (0.4f));
    setColour (Label::textColourId, colours::dim);
    setColour (Label::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    setColour (TextEditor::focusedOutlineColourId, colours::accent);
    setColour (TextEditor::backgroundColourId, colours::bg);
    setColour (TextEditor::textColourId, colours::text);
    setColour (TextButton::textColourOffId, colours::dim);
    setColour (TextButton::textColourOnId, colours::bg);
    setColour (TooltipWindow::backgroundColourId, colours::panel);
    setColour (TooltipWindow::textColourId, colours::text);
    setColour (TooltipWindow::outlineColourId, colours::edge);
}

void SumAlignLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                     float start, float end, Slider& s)
{
    const auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (6.0f);
    const float r = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float ang = start + pos * (end - start);
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength (0.0) * (end - start) : start;
    const auto cv = s.getProperties()["colour"];
    const Colour col = cv.isInt() ? Colour ((uint32) (int) cv) : colours::accent;

    Path track;
    track.addCentredArc (c.x, c.y, r - 3.0f, r - 3.0f, 0.0f, start, end, true);
    g.setColour (colours::edge);
    g.strokePath (track, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));

    if (std::abs (ang - from) > 0.001f)
    {
        Path val;
        val.addCentredArc (c.x, c.y, r - 3.0f, r - 3.0f, 0.0f, jmin (from, ang), jmax (from, ang), true);
        g.setColour (col);
        g.strokePath (val, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const float kr = r - 11.0f;
    g.setColour (colours::panel.brighter (0.08f));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (colours::edge);
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);

    Path ptr;
    ptr.addRoundedRectangle (-1.5f, -kr + 4.0f, 3.0f, kr * 0.45f, 1.5f);
    g.setColour (colours::text);
    g.fillPath (ptr, AffineTransform::rotation (ang).translated (c.x, c.y));
}

void SumAlignLook::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    Colour fill = b.getToggleState() ? colours::accent : (over ? colours::edge.brighter (0.1f) : colours::panel);
    if (down) fill = fill.brighter (0.15f);
    g.setColour (fill);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (colours::edge);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}

//==============================================================================
void PhaseCurve::update()
{
    const auto s = proc.readSettings();
    const double r = proc.currentSampleRate();
    if (s.phaseDeg != last.phaseDeg || s.phaseCenterHz != last.phaseCenterHz || r != lastRate)
    {
        last = s; lastRate = r;
        repaint();
    }
}

void PhaseCurve::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (colours::bg);
    g.fillRoundedRectangle (b, 4.0f);
    const auto plot = b.reduced (6.0f, 6.0f).withTrimmedBottom (10.0f);

    auto xFor = [&] (double hz) { return plot.getX() + (float) (std::log (hz / 20.0) / std::log (1000.0)) * plot.getWidth(); };
    auto yFor = [&] (double deg) { return plot.getY() + (float) (deg / 180.0) * plot.getHeight(); };

    g.setColour (colours::edge);
    for (double hz : { 100.0, 1000.0, 10000.0 })
        g.drawVerticalLine ((int) xFor (hz), plot.getY(), plot.getBottom());
    g.drawHorizontalLine ((int) yFor (90.0), plot.getX(), plot.getRight());

    g.setColour (colours::dim);
    g.setFont (FontOptions (10.0f));
    g.drawText ("100", Rectangle<float> (xFor (100.0) - 15, plot.getBottom() + 1, 30, 10), Justification::centred);
    g.drawText ("1k", Rectangle<float> (xFor (1000.0) - 15, plot.getBottom() + 1, 30, 10), Justification::centred);
    g.drawText ("10k", Rectangle<float> (xFor (10000.0) - 15, plot.getBottom() + 1, 30, 10), Justification::centred);
    g.drawText (CharPointer_UTF8 ("0\xc2\xb0"), plot.withHeight (10).translated (2, 0), Justification::topLeft);
    g.drawText (CharPointer_UTF8 ("180\xc2\xb0"), plot.withTrimmedTop (plot.getHeight() - 10).translated (2, 0), Justification::bottomLeft);

    const double rate = lastRate > 0 ? lastRate : 48000.0;
    Path p;
    const int steps = jmax (2, (int) plot.getWidth());
    for (int i = 0; i <= steps; ++i)
    {
        const double hz = 20.0 * std::pow (1000.0, (double) i / steps);
        const double d = sa::AlignEngine::phaseShiftDegAt (last, jmin (hz, rate * 0.499), rate);
        const float px = plot.getX() + (float) i / steps * plot.getWidth(), py = yFor (jlimit (0.0, 180.0, d));
        if (i == 0) p.startNewSubPath (px, py); else p.lineTo (px, py);
    }
    g.setColour (last.phaseDeg > 0.0 ? colours::phase : colours::dim);
    g.strokePath (p, PathStrokeType (1.6f));

    // the Phase Center: where the knob's angle applies exactly
    const float cx = xFor (last.phaseCenterHz);
    g.setColour (colours::phase.withAlpha (0.5f));
    g.drawVerticalLine ((int) cx, plot.getY(), plot.getBottom());
    if (last.phaseDeg > 0.0)
    {
        g.setColour (colours::phase);
        const float cy = yFor (last.phaseDeg);
        g.fillEllipse (cx - 3.0f, cy - 3.0f, 6.0f, 6.0f);
    }
}

//==============================================================================
void CorrelationMeter::update()
{
    const float c = proc.engine.correlation.load();
    const bool r = proc.engine.refPresent.load(), l = proc.engine.signalPresent.load();
    const float target = l ? c : 0.0f;
    const float before = shown;
    shown += 0.25f * (target - shown);
    if (std::abs (shown - before) > 0.001f || r != ref || l != live)
    {
        ref = r; live = l;
        repaint();
    }
}

void CorrelationMeter::paint (Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    auto bar = b.withHeight (18.0f).withY (b.getY() + 18.0f);
    g.setColour (colours::text);
    g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText ("SUM vs REFERENCE", b.withHeight (14.0f), Justification::centredLeft);

    g.setColour (colours::bg);
    g.fillRoundedRectangle (bar, 3.0f);
    const float mid = bar.getCentreX();
    if (live)
    {
        const float x = mid + shown * bar.getWidth() * 0.5f;
        const auto col = shown >= 0.0f ? colours::good.interpolatedWith (colours::accent, jlimit (0.0f, 1.0f, 1.0f - shown * 1.4f))
                                       : colours::bad;
        g.setColour (col);
        g.fillRoundedRectangle (Rectangle<float>::leftTopRightBottom (jmin (mid, x), bar.getY() + 2, jmax (mid, x), bar.getBottom() - 2), 2.0f);
    }
    g.setColour (colours::edge);
    g.drawVerticalLine ((int) mid, bar.getY(), bar.getBottom());

    g.setColour (colours::dim);
    g.setFont (FontOptions (10.0f));
    const auto scale = bar.translated (0, bar.getHeight() + 1).withHeight (12.0f);
    g.drawText (CharPointer_UTF8 ("\xe2\x88\x92" "1"), scale, Justification::centredLeft);
    g.drawText ("0", scale, Justification::centred);
    g.drawText ("+1", scale, Justification::centredRight);

    const auto note = b.withTrimmedTop (bar.getBottom() - b.getY() + 16.0f);
    g.setFont (FontOptions (11.0f));
    if (! ref || ! live)
    {
        g.setColour (colours::dim);
        g.drawFittedText (! ref ? "Optional: route a reference track (e.g. the close mic) into the sidechain to see how this track sums with it."
                                : "Waiting for signal on both this track and the sidechain.",
                          note.toNearestInt(), Justification::topLeft, 4);
    }
    else
    {
        g.setColour (colours::text);
        g.setFont (FontOptions (20.0f, Font::bold));
        g.drawText ((shown >= 0 ? "+" : "") + String (shown, 2), note.withHeight (24.0f), Justification::centredLeft);
        g.setColour (colours::dim);
        g.setFont (FontOptions (11.0f));
        g.drawFittedText ("Higher = fuller sum. Move Delay, Polarity and Phase for the highest number, then trust your ears.",
                          note.withTrimmedTop (26.0f).toNearestInt(), Justification::topLeft, 3);
    }
}

//==============================================================================
void AlignStatusView::update()
{
    if (proc.sessionMode())
    {
        const auto hs = proc.hubStatus();
        using H = sa::AlignHub::State;
        listening = hs.state == H::listening;
        progress = (float) hs.progress;
        String a, b;
        const double rate = proc.currentSampleRate();
        const sa::AlignHub::MemberView* me = nullptr;
        for (auto& m : hs.members) if (m.id == proc.hubMemberId()) me = &m;
        if (hs.state == H::listening)
        {
            if (! hs.playing) { a = "Listening to all " + String ((int) hs.members.size()) + " SumAlign tracks... press play."; b = "Play the song (the whole song is best). Click FINISH to stop early."; }
            else { a = "Listening... " + String (hs.heardSeconds, 0) + " s, " + String (hs.groups) + (hs.groups == 1 ? " group" : " groups") + " so far";
                   b = "Keep playing; it finishes by itself once the answer stops changing. FINISH stops now."; }
        }
        else if (hs.state == H::done)
        {
            a = (hs.fromSettings ? "Updated from the last ALIGN (a group, set or REF changed): " : "Aligned the session: ")
              + String (hs.groups) + (hs.groups == 1 ? " group." : " groups.");
            if (me != nullptr && me->result.group >= 0)
            {
                const double ms = me->result.delaySamples * 1000.0 / rate;
                b = "This track: Delay " + String (ms, 3) + " ms" + (me->result.polarity < 0 ? ", inverted" : "")
                  + (me->result.anchor ? " (the anchor)" : "") + ", " + String (roundToInt (me->result.sure * 100.0)) + " % sure.";
            }
            else if (me != nullptr) b = "This track: " + SessionList::leftAloneText (*me) + ". The session doesn't move it.";
        }
        else
        {
            a = String ((int) hs.members.size()) + " SumAlign tracks in this session.";
            b = "Press ALIGN on any of them and play the song: they all listen together. Mark one REF to anchor to it.";
        }
        if (a != line1 || b != line2 || listening) { line1 = a; line2 = b; repaint(); }
        return;
    }
    st = proc.alignStatus();
    ref = proc.referenceConnected();
    using S = sa::AlignAnalyzer::State;
    listening = st.state == S::listening;
    progress = (float) st.progress;
    String a, b;
    const double rate = proc.currentSampleRate();
    const auto& r = st.result;
    if (st.state == S::listening)
    {
        if (! ref)                        { a = "Listening... but no reference on the sidechain."; b = "Route the reference track into SumAlign's sidechain."; }
        else if (st.heardSeconds < 0.05)  { a = "Listening... press play."; b = "Play the song (the whole song is best). Click ALIGN again to finish early."; }
        else
        {
            a = "Listening... " + String (r.windows) + " hits, " + String (roundToInt (st.progress * 100.0)) + " %";
            b = r.valid ? "So far: " + String (-r.lagSamples * 1000.0 / rate, 3) + " ms, " + String (roundToInt (r.confidence * 100.0)) + " % sure. Click ALIGN to finish now."
                        : "Waiting for hits that both mics hear.";
        }
    }
    else if (st.state == S::done)
    {
        const double ms = -r.lagSamples * 1000.0 / rate;
        const double cm = std::abs (ms) * 0.1 * sa::kSpeedOfSound;
        a = String ("Aligned: ") + String (roundToInt (r.confidence * 100.0)) + " % sure (" + String (r.windows) + " hits)";
        b = "This track was " + String (std::abs (ms), 3) + " ms (" + String (cm, 1) + " cm) " + (ms <= 0 ? "late" : "early")
          + (r.polarity < 0 ? ", and inverted." : ".") + " Delay and Polarity are set; Phase is yours.";
    }
    else if (st.state == S::notSure)
    {
        if (r.windows == 0) { a = "Nothing changed: no hits heard on both tracks."; b = "Is the reference on the sidechain, and was the song playing?"; }
        else
        {
            a = "Nothing changed: only " + String (roundToInt (r.confidence * 100.0)) + " % sure.";
            b = "These two tracks don't share enough of the same sound. Try a part where both mics clearly hear the same hits.";
        }
    }
    else
    {
        a = ref ? "Press ALIGN, then play the song." : "Route the reference track (e.g. the close mic) into the sidechain.";
        b = ref ? "SumAlign listens to both tracks and sets Delay and Polarity for you." : "Then press ALIGN and play the song.";
    }
    if (a != line1 || b != line2 || listening) { line1 = a; line2 = b; repaint(); }
}

void AlignStatusView::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (colours::text);
    g.setFont (FontOptions (13.0f, Font::bold));
    g.drawText (line1, b.removeFromTop (18.0f), Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (FontOptions (11.5f));
    g.drawFittedText (line2, b.removeFromTop (30.0f).toNearestInt(), Justification::topLeft, 2);
    if (listening)
    {
        auto bar = b.removeFromTop (6.0f).withTrimmedTop (1.0f);
        g.setColour (colours::bg);
        g.fillRoundedRectangle (bar, 2.0f);
        g.setColour (colours::accent);
        g.fillRoundedRectangle (bar.withWidth (jmax (4.0f, bar.getWidth() * progress)), 2.0f);
    }
}

//==============================================================================
std::vector<int> SessionList::targets() const
{
    std::vector<int> t;
    for (int id : selected)
        for (auto& m : st.members) if (m.id == id) { t.push_back (id); break; }   // still in the session
    if (t.empty()) t.push_back (proc.hubMemberId());
    return t;
}

void SessionList::mouseDown (const MouseEvent& e)
{
    const int row = (e.y - 22) / 18;
    if (e.y < 22 || row < 0 || row >= (int) st.members.size()) { clearSelection(); return; }
    const int id = st.members[(size_t) row].id;
    auto it = std::find (selected.begin(), selected.end(), id);
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        if (selected.empty() && id != proc.hubMemberId()) selected.push_back (proc.hubMemberId());   // add to "this track"
        if (it != selected.end()) selected.erase (it); else selected.push_back (id);
        anchorRow = row;
    }
    else if (e.mods.isShiftDown() && anchorRow >= 0 && anchorRow < (int) st.members.size())
    {
        selected.clear();
        for (int r = std::min (anchorRow, row); r <= std::max (anchorRow, row); ++r) selected.push_back (st.members[(size_t) r].id);
    }
    else
    {
        selected.clear();
        if (id != proc.hubMemberId()) selected.push_back (id);   // clicking your own row goes back to "this track"
        anchorRow = row;
    }
    repaint();
    if (onSelectionChanged) onSelectionChanged();
}

void SessionList::update()
{
    st = proc.hubStatus();
    String s2 = String ((int) st.state) + "|" + String (st.id) + "|" + String (proc.hubMemberId());
    for (auto& m : st.members)
        s2 << "|" << m.id << m.name << (int) m.ref << m.group << m.set << m.setId << String (m.setLabel) << m.result.group << m.result.letter << (int) m.result.why
           << String (m.result.delaySamples, 2) << m.result.polarity << (int) m.live;
    if (s2 != sig) { sig = s2; setSize (getWidth(), rowsHeight()); repaint(); }
}

String SessionList::leftAloneText (const sa::AlignHub::MemberView& m)
{
    using W = sa::LeftAlone;
    const String dash (CharPointer_UTF8 (" \xe2\x80\x94 "));
    switch (m.result.why)
    {
        case W::off:          return m.group == -2 ? "off" + dash + "sits out"
                                   : m.nameSaysTrigger ? "off" + dash + "name says trigger/sample" : "off" + dash + "name looks like a bus";
        case W::noAudio:      return "left alone" + dash + "no audio heard";
        case W::disagree:     return "left alone" + dash + "measurements disagree";
        case W::notWithGroup: return "left alone" + dash + "nothing shared with group " + String::charToString ((juce_wchar) ('A' + jmax (0, m.group)));
        case W::nothingShared:return "left alone" + dash + "nothing shared";
        default:              return {};
    }
}

void SessionList::paint (Graphics& g)
{
    const double rate = proc.currentSampleRate();
    const int w = getWidth();
    const int cName = 10, cGroup = w - 360, cDelay = w - 290, cPol = w - 160, cSure = w - 90;
    g.setFont (FontOptions (10.5f, Font::bold));
    g.setColour (colours::dim);
    g.drawText ("TRACK", cName, 2, 200, 16, Justification::centredLeft);
    g.drawText ("GROUP", cGroup, 2, 60, 16, Justification::centredLeft);
    g.drawText ("DELAY", cDelay, 2, 120, 16, Justification::centredLeft);
    g.drawText ("POLARITY", cPol, 2, 70, 16, Justification::centredLeft);
    g.drawText ("SURE", cSure, 2, 80, 16, Justification::centredLeft);
    const bool hasResult = st.state == sa::AlignHub::State::done || st.state == sa::AlignHub::State::listening;
    int y = 22;
    for (auto& m : st.members)
    {
        const bool me = m.id == proc.hubMemberId();
        const auto tg = targets();
        const bool target = std::find (tg.begin(), tg.end(), m.id) != tg.end();
        if (target) { g.setColour (colours::accent.withAlpha (0.22f)); g.fillRect (0, y - 1, w, 18); }
        else if (me) { g.setColour (colours::accent.withAlpha (0.08f)); g.fillRect (0, y - 1, w, 18); }
        if (me) { g.setColour (colours::accent); g.fillRect (0, y - 1, 3, 18); }   // this window's own track
        g.setFont (FontOptions (12.0f, me ? Font::bold : Font::plain));
        g.setColour (me ? colours::text : colours::text.withAlpha (0.85f));
        String name = m.name.empty() ? "Track " + String (m.id) : String (m.name);
        if (m.ref) name << "  [REF]";
        const int nameW = cGroup - cName - 8;
        g.drawText (name, cName, y, nameW, 16, Justification::centredLeft);
        // what the name told it (dim), and the user's group / set settings
        String tag = sa::familyName (m.family);
        if (m.group >= 0) tag << (tag.isEmpty() ? "" : ", ") << "group " << String::charToString ((juce_wchar) ('A' + m.group));
        if (! m.setLabel.empty())
            tag << (tag.isEmpty() ? "" : ", ") << (m.set >= 0 ? String (m.setLabel).toLowerCase() : "set: " + String (m.setLabel));
        if (tag.isNotEmpty())
        {
            const int used = jmin (nameW - 40, GlyphArrangement::getStringWidthInt (g.getCurrentFont(), name) + 10);
            g.setFont (FontOptions (10.5f));
            g.setColour (colours::dim);
            g.drawText (tag, cName + used, y, nameW - used, 16, Justification::centredLeft);
        }
        g.setColour (colours::dim);
        if (hasResult && st.id > 0 && m.result.group >= 0)
        {
            const double ms = m.result.delaySamples * 1000.0 / rate;
            g.setColour (colours::text);
            g.setFont (FontOptions (12.0f, me ? Font::bold : Font::plain));
            String grp = String::charToString ((juce_wchar) ('A' + jmax (0, m.result.letter)));
            if (m.set >= 0) grp << " / " << String (m.set + 1);   // moved as one block with its set
            else if (m.setId >= 0) grp << " / " << String (m.setLabel).substring (0, 1) + String (m.setLabel).retainCharacters ("0123456789");
            g.drawText (grp, cGroup, y, 60, 16, Justification::centredLeft);
            const String msText = std::abs (ms) < 0.0005 ? String ("0.000") : (ms > 0 ? "+" : "") + String (ms, 3);
            g.drawText (msText + " ms" + (m.result.anchor ? "  (anchor)" : ""), cDelay, y, 130, 16, Justification::centredLeft);
            g.drawText (m.result.polarity < 0 ? "inverted" : "normal", cPol, y, 70, 16, Justification::centredLeft);
            g.setColour (m.result.sure >= 0.7 ? colours::good : colours::accent);
            g.drawText (String (roundToInt (m.result.sure * 100.0)) + " %", cSure, y, 80, 16, Justification::centredLeft);
        }
        else if (m.off())
            g.drawText (leftAloneText (m), cGroup, y, w - cGroup, 16, Justification::centredLeft);
        else if (hasResult && st.id > 0)
            g.drawText (leftAloneText (m), cGroup, y, w - cGroup, 16, Justification::centredLeft);
        else
            g.drawText (st.state == sa::AlignHub::State::listening ? (m.live ? "listening..." : "no audio yet") : "", cGroup, y, w - cGroup, 16, Justification::centredLeft);
        y += 18;
    }
}

//==============================================================================
SumAlignEditor::SumAlignEditor (SumAlignProcessor& p)
    : AudioProcessorEditor (&p), proc (p), curve (p), meter (p), alignStatus (p), sessionList (p)
{
    setLookAndFeel (&look);

    makeKnob (delay, sa::pid::delay, "DELAY",
              "Moves this track later (+) or earlier (-), up to 30 ms either way, in fractions of a sample. "
              "Shift-click and drag for fine moves; double-click for 0; click the number to type a value.", 0.0);
    makeKnob (phase, sa::pid::phase, "PHASE",
              "Rotates the phase, like the Little Labs IBP: 0 = untouched, 180 = fully flipped above the Phase Center. "
              "Use it for what a delay can't fix (DI vs amp, kick in vs out). It's an all-pass: the level never changes.", 0.0);
    makeKnob (phaseCenter, sa::pid::phaseCenter, "CENTER",
              "The frequency the Phase knob's angle is set at. Low for kick/bass/toms, higher for snare, guitars and vocals.",
              sa::kPhaseCenterDefault);
    delay.slider.getProperties().set ("colour", (int) colours::accent.getARGB());
    phase.slider.getProperties().set ("colour", (int) colours::phase.getARGB());
    phaseCenter.slider.getProperties().set ("colour", (int) colours::phase.getARGB());
    phaseCenter.slider.setSkewFactorFromMidPoint (400.0);

    delayDetail.setJustificationType (Justification::centred);
    delayDetail.setColour (Label::textColourId, colours::dim);
    delayDetail.setFont (FontOptions (12.0f));
    addAndMakeVisible (delayDetail);

    const double steps[5] = { -1.0, -0.1, 0.0, 0.1, 1.0 };
    for (int i = 0; i < 5; ++i)
    {
        const double st = steps[i];
        nudge[i].onClick = [this, st]
        {
            if (st == 0.0)
            {
                auto* prm = proc.apvts.getParameter (sa::pid::delay);
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (prm->getDefaultValue());
                prm->endChangeGesture();
            }
            else
                proc.nudgeDelaySamples (st);
        };
        nudge[i].setTooltip (st == 0.0 ? "Delay back to 0" : "Nudge the delay by " + String (std::abs (st), 1) + " sample" + (std::abs (st) == 1.0 ? "" : "s"));
        addAndMakeVisible (nudge[i]);
    }
    nudgeLabel.setText ("NUDGE (samples)", dontSendNotification);
    nudgeLabel.setJustificationType (Justification::centred);
    nudgeLabel.setFont (FontOptions (10.0f));
    addAndMakeVisible (nudgeLabel);

    invert.setClickingTogglesState (true);
    invert.setTooltip ("Flips the polarity (0 / 180 at every frequency). Switching ramps through zero, so it never clicks.");
    invertAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, sa::pid::invert, invert);
    addAndMakeVisible (invert);

    curve.setTooltip ("How much the Phase knob shifts each frequency. The dot is the Phase Center, where the angle is exactly what the knob says.");
    meter.setTooltip ("How well this track sums with the reference: +1 = perfectly in phase, 0 = unrelated, -1 = cancelling. "
                      "Measured on what you hear, after Delay, Phase and Polarity.");
    addAndMakeVisible (curve);
    addAndMakeVisible (meter);

    alignButton.setTooltip ("Press, then play the song: SumAlign listens to this track and the reference on the sidechain, "
                            "and sets Delay and Polarity when it's sure. Press again while listening to finish early.");
    alignButton.onClick = [this] { proc.alignPressed(); };
    alignButton.setColour (TextButton::textColourOffId, colours::accent);
    addAndMakeVisible (alignButton);
    earlierPoint.setTooltip ("Jump to the next point where this track also lines up with the reference, but earlier. "
                             "Other points are e.g. a room mic's reflections: still phase-coherent, a different sense of space.");
    laterPoint.setTooltip ("Jump to the next point where this track also lines up with the reference, but later "
                           "(e.g. to keep some of a room mic's natural distance while staying in phase).");
    earlierPoint.onClick = [this] { proc.stepPoint (-1); };
    laterPoint.onClick   = [this] { proc.stepPoint (+1); };
    addAndMakeVisible (earlierPoint);
    addAndMakeVisible (laterPoint);
    pointLabel.setJustificationType (Justification::centred);
    pointLabel.setFont (FontOptions (11.0f));
    addAndMakeVisible (pointLabel);
    addAndMakeVisible (alignStatus);

    refButton.setClickingTogglesState (true);
    refButton.setTooltip ("Anchor the session to this track: it stays put and the others line up to it. "
                          "Without a REF, the earliest track in each group stays at 0 and the rest move earlier.");
    refButton.onClick = [this]
    {
        const auto t = sessionList.targets();
        if (t.size() == 1) proc.setMemberRef (t.front(), refButton.getToggleState());
        updateTargetControls();
    };
    addChildComponent (refButton);
    groupBox.addItem ("Auto", 1);
    for (int g = 0; g < 8; ++g) groupBox.addItem ("Group " + String::charToString ((juce_wchar) ('A' + g)), 2 + g);
    groupBox.addItem ("Off", 10);
    groupBox.setTooltip ("Auto: grouped by the sound tracks share, helped by track names (drums, bass, guitar, vocals, keys "
                         "never mix; names like 'Drum Bus' or 'Verb' sit out).\n"
                         "Group A-H: put this track in that group yourself. It's only aligned with tracks in the same group.\n"
                         "Off: sits out of session ALIGN. Use it on buses, aux returns and effect tracks.");
    groupBox.onChange = [this]
    {
        const int id = groupBox.getSelectedId();
        if (id == 0) return;   // "mixed": nothing chosen
        for (int m : sessionList.targets()) proc.setMemberGroup (m, id == 1 ? -1 : id == 10 ? -2 : id - 2);
    };
    groupBox.setTextWhenNothingSelected (CharPointer_UTF8 ("mixed \xe2\x80\xa6"));
    addChildComponent (groupBox);
    setBox.addItem ("Set: Auto", 1);
    setBox.addItem ("No set", 2);
    for (int s = 0; s < 8; ++s) setBox.addItem ("Set " + String (s + 1), 3 + s);
    setBox.setTextWhenNothingSelected (CharPointer_UTF8 ("mixed \xe2\x80\xa6"));
    setBox.setTooltip ("Auto (the default): sets come from the track names, one per drum: Kick (in/port/sub), Snare (top/bottom/LDC), "
                       "each tom by its number (Tom 1, Rack 2, Floor 1...). Overheads, rooms, hats and cymbals aren't in a set.\n"
                       "Mics on the same source (snare top + bottom + LDC, kick in + port, two mics on a cab): give them the same Set.\n"
                       "They're lined up with each other first, then moved together as one block to the rest of the group "
                       "(the REF, e.g. an overhead). Sets work inside a group: put the set's tracks in the same group too.\n"
                       "Changing a set (or group, or REF) after an ALIGN updates the result right away, no need to play again.");
    setBox.onChange = [this]
    {
        const int id = setBox.getSelectedId();
        if (id == 0) return;
        for (int m : sessionList.targets()) proc.setMemberSet (m, id == 1 ? sa::AlignHub::kSetAuto : id == 2 ? -1 : id - 3);
    };
    addChildComponent (setBox);
    targetLabel.setFont (FontOptions (11.0f));
    targetLabel.setColour (Label::textColourId, colours::dim);
    targetLabel.setJustificationType (Justification::centredLeft);
    addChildComponent (targetLabel);
    sessionList.onSelectionChanged = [this] { updateTargetControls(); };
    sessionList.setTooltip ("Every SumAlign track in this session. Tracks in the same group were lined up together; "
                            "'left alone' tracks keep their settings (the reason is shown). The dim words after a name are what was read from it.\n"
                            "Click a track to set its GROUP / SET / REF from here; Cmd-click to add tracks, Shift-click for a range. "
                            "Click your own track (or empty space) to go back to this track.");
    sessionView.setViewedComponent (&sessionList, false);
    sessionView.setScrollBarsShown (true, false);
    addChildComponent (sessionView);

    setSize (760, 640);
    startTimerHz (30);
    timerCallback();
}

SumAlignEditor::~SumAlignEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void SumAlignEditor::makeKnob (Knob& k, const char* id, const String& name, const String& tip, double defaultValue)
{
    k.slider.setTextBoxStyle (Slider::TextBoxBelow, false, 96, 20);
    k.slider.setColour (Slider::textBoxOutlineColourId, colours::edge);
    k.slider.setColour (Slider::textBoxBackgroundColourId, colours::bg);
    k.slider.setColour (Slider::textBoxTextColourId, colours::text);
    k.slider.setTooltip (tip);
    k.att = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);
    k.slider.setDoubleClickReturnValue (true, defaultValue);
    k.label.setText (name, dontSendNotification);
    k.label.setJustificationType (Justification::centred);
    k.label.setFont (FontOptions (11.0f, Font::bold));
    addAndMakeVisible (k.slider);
    addAndMakeVisible (k.label);
}

void SumAlignEditor::updateTargetControls()
{
    const auto t = sessionList.targets();
    const auto& st = sessionList.status();
    std::vector<const sa::AlignHub::MemberView*> ms;
    for (int id : t) for (auto& m : st.members) if (m.id == id) ms.push_back (&m);
    if (ms.empty()) return;
    auto groupId = [] (int g) { return g == -1 ? 1 : g == -2 ? 10 : g + 2; };
    auto setId   = [] (int s) { return s == sa::AlignHub::kSetAuto ? 1 : s == -1 ? 2 : s + 3; };
    bool sameG = true, sameS = true, sameLabel = true;
    for (auto* m : ms)
    {
        sameG = sameG && m->group == ms[0]->group;
        sameS = sameS && m->set == ms[0]->set;
        sameLabel = sameLabel && m->setLabel == ms[0]->setLabel;
    }
    // "Set: Auto" shows what the name gave, when that's the same for every target
    String autoText = "Set: Auto";
    if (sameS && ms[0]->set == sa::AlignHub::kSetAuto && sameLabel)
        autoText = ms[0]->setLabel.empty() ? String ("Auto: no set") : "Auto: " + String (ms[0]->setLabel);
    if (setBox.getItemText (0) != autoText) setBox.changeItemText (1, autoText);
    groupBox.setSelectedId (sameG ? groupId (ms[0]->group) : 0, dontSendNotification);
    setBox.setSelectedId (sameS ? setId (ms[0]->set) : 0, dontSendNotification);
    if (setBox.getSelectedId() == 1) setBox.setText (autoText, dontSendNotification);
    refButton.setEnabled (ms.size() == 1);
    refButton.setToggleState (ms.size() == 1 && ms[0]->ref, dontSendNotification);

    String label;
    if (ms.size() == 1 && ms[0]->id == proc.hubMemberId()) label = "This track";
    else
    {
        label << "Editing " << (int) ms.size() << (ms.size() == 1 ? " track: " : " tracks: ");
        for (size_t i = 0; i < ms.size() && i < 3; ++i) label << (i ? ", " : "") << (ms[i]->name.empty() ? "Track " + String (ms[i]->id) : String (ms[i]->name));
        if (ms.size() > 3) label << " +" << (int) ms.size() - 3;
    }
    if (targetLabel.getText() != label)
    {
        targetLabel.setText (label, dontSendNotification);
        targetLabel.setColour (Label::textColourId, label == "This track" ? colours::dim : colours::accent);
    }
}

void SumAlignEditor::timerCallback()
{
    const auto s = proc.readSettings();
    const double rate = proc.currentSampleRate();
    const double ms = s.delaySamples * 1000.0 / rate;
    const double cm = ms * 0.1 * sa::kSpeedOfSound;   // 1 ms = 34.3 cm
    const String sign = s.delaySamples > 0.0005 ? String ("+")
                      : s.delaySamples < -0.0005 ? String (CharPointer_UTF8 ("\xe2\x88\x92")) : String();
    const double smp = std::abs (s.delaySamples);
    String detail = sign + (smp == std::round (smp) ? String ((int) smp) : String (smp, 2)) + " smp   "
                  + sign + String (std::abs (cm), 1) + " cm   " + sign + String (std::abs (cm) / 2.54, 1) + " in";
    if (delayDetail.getText() != detail) delayDetail.setText (detail, dontSendNotification);

    curve.update();
    meter.update();
    alignStatus.update();

    const bool session = proc.sessionMode();
    if (session != lastSession) { lastSession = session; resized(); repaint(); }
    refButton.setVisible (session);
    groupBox.setVisible (session);
    setBox.setVisible (session);
    targetLabel.setVisible (session);
    sessionView.setVisible (session);
    earlierPoint.setVisible (! session); laterPoint.setVisible (! session); pointLabel.setVisible (! session);
    if (session)
    {
        sessionList.update();
        updateTargetControls();
    }

    const bool listening = session ? proc.hubStatus().state == sa::AlignHub::State::listening
                                   : proc.alignStatus().state == sa::AlignAnalyzer::State::listening;
    alignButton.setButtonText (listening ? "FINISH" : "ALIGN");
    alignButton.setToggleState (listening, dontSendNotification);
    const auto pts = proc.alignPoints();
    const int cur = proc.currentPointIndex();
    earlierPoint.setEnabled (pts.size() > 1);
    laterPoint.setEnabled (pts.size() > 1);
    String pl = pts.empty() ? String ("no ALIGN yet")
              : pts.size() == 1 ? String ("1 point")
              : cur >= 0 ? "point " + String (cur + 1) + " of " + String ((int) pts.size())
                         : String ((int) pts.size()) + " points (moved by hand)";
    if (pointLabel.getText() != pl) pointLabel.setText (pl, dontSendNotification);
}

void SumAlignEditor::paint (Graphics& g)
{
    g.fillAll (colours::bg);

    g.setColour (colours::text);
    g.setFont (FontOptions (22.0f, Font::bold));
    g.drawText ("SumAlign", 16, 10, 200, 26, Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (FontOptions (11.0f));
    g.drawText ("NORKA DSP", 128, 16, 120, 18, Justification::centredLeft);
    g.drawText (String ("v") + JucePlugin_VersionString, getWidth() - 116, getHeight() - 22, 100, 16, Justification::centredRight);
    g.drawText ("Shift-drag = fine   |   double-click = reset   |   hover 3 s for help", 16, getHeight() - 22, 420, 16, Justification::centredLeft);

    for (auto* a : { &delayArea, &phaseArea, &outArea, &alignArea })
    {
        g.setColour (colours::panel);
        g.fillRoundedRectangle (a->toFloat(), 6.0f);
        g.setColour (colours::edge);
        g.drawRoundedRectangle (a->toFloat().reduced (0.5f), 6.0f, 1.0f);
    }
    g.setColour (colours::text);
    g.setFont (FontOptions (11.0f, Font::bold));
    g.drawText ("TIME", delayArea.getX() + 12, delayArea.getY() + 8, 100, 14, Justification::centredLeft);
    g.drawText ("PHASE", phaseArea.getX() + 12, phaseArea.getY() + 8, 100, 14, Justification::centredLeft);
    g.drawText ("POLARITY", outArea.getX() + 12, outArea.getY() + 8, 100, 14, Justification::centredLeft);
    g.drawText (proc.sessionMode() ? "AUTO  -  SESSION" : "AUTO  -  SIDECHAIN", alignArea.getX() + 12, alignArea.getY() + 8, 200, 14, Justification::centredLeft);
}

void SumAlignEditor::resized()
{
    auto r = getLocalBounds().reduced (12).withTrimmedTop (36).withTrimmedBottom (18);
    alignArea = r.removeFromBottom (232);
    r.removeFromBottom (10);
    delayArea = r.removeFromLeft (250);
    r.removeFromLeft (10);
    outArea = r.removeFromRight (196);
    r.removeFromRight (10);
    phaseArea = r;

    // TIME
    {
        auto a = delayArea.reduced (10).withTrimmedTop (18);
        delay.label.setBounds (a.removeFromTop (14));
        delay.slider.setBounds (a.removeFromTop (170).withSizeKeepingCentre (170, 170));
        delayDetail.setBounds (a.removeFromTop (20));
        a.removeFromTop (10);
        nudgeLabel.setBounds (a.removeFromTop (14));
        auto row = a.removeFromTop (26);
        const int bw = (row.getWidth() - 4 * 4) / 5;
        for (int i = 0; i < 5; ++i) { nudge[i].setBounds (row.removeFromLeft (bw)); row.removeFromLeft (4); }
    }
    // PHASE
    {
        auto a = phaseArea.reduced (10).withTrimmedTop (18);
        auto knobs = a.removeFromTop (150);
        auto left = knobs.removeFromLeft (knobs.getWidth() / 2), right = knobs;
        phase.label.setBounds (left.removeFromTop (14));
        phase.slider.setBounds (left.withSizeKeepingCentre (130, 136));
        phaseCenter.label.setBounds (right.removeFromTop (14));
        phaseCenter.slider.setBounds (right.withSizeKeepingCentre (130, 136));
        a.removeFromTop (8);
        curve.setBounds (a);
    }
    // AUTO: ALIGN
    {
        auto a = alignArea.reduced (12).withTrimmedTop (16);
        auto top = a.removeFromTop (60);
        alignButton.setBounds (top.removeFromLeft (150).withSizeKeepingCentre (150, 46));
        top.removeFromLeft (16);
        auto pts = top.removeFromRight (proc.sessionMode() ? 290 : 196);
        auto row = pts.withSizeKeepingCentre (pts.getWidth(), 28).translated (0, -8);
        earlierPoint.setBounds (row.removeFromLeft (row.getWidth() / 2 - 2));
        row.removeFromLeft (4);
        laterPoint.setBounds (row);
        pointLabel.setBounds (pts.withTop (row.getBottom() + 2).withHeight (16));
        auto ctl = pts.withSizeKeepingCentre (pts.getWidth(), 30).translated (0, -8);
        refButton.setBounds (ctl.withWidth (70).withX (pts.getRight() - 70));
        groupBox.setBounds (ctl.withWidth (104).withX (pts.getX()));
        setBox.setBounds (ctl.withWidth (110).withX (pts.getX() + 108));
        targetLabel.setBounds (pts.withTop (ctl.getBottom() + 2).withHeight (16));
        top.removeFromRight (12);
        alignStatus.setBounds (top.withSizeKeepingCentre (top.getWidth(), 56));
        a.removeFromTop (6);
        sessionView.setBounds (a);
        sessionList.setSize (a.getWidth() - 10, sessionList.rowsHeight());
    }
    // POLARITY + meter
    {
        auto a = outArea.reduced (12).withTrimmedTop (18);
        invert.setBounds (a.removeFromTop (40));
        a.removeFromTop (20);
        meter.setBounds (a);
    }
}
