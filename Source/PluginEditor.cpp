#include "PluginEditor.h"
#include "VoiceTypes.h"
#include "BinaryData.h"

using namespace ttm;

namespace ui
{
//======================================================================================
Fonts::Fonts()
{
    bebas       = juce::Typeface::createSystemTypefaceFor (BinaryData::BebasNeueRegular_ttf, BinaryData::BebasNeueRegular_ttfSize);
    courier     = juce::Typeface::createSystemTypefaceFor (BinaryData::CourierPrimeRegular_ttf, BinaryData::CourierPrimeRegular_ttfSize);
    courierBold = juce::Typeface::createSystemTypefaceFor (BinaryData::CourierPrimeBold_ttf, BinaryData::CourierPrimeBold_ttfSize);
}

static juce::Typeface::Ptr typeface (int which)
{
    juce::SharedResourcePointer<Fonts> f;      // l'interfaccia aperta ne tiene già uno: qui è solo un riferimento in più
    return which == 0 ? f->bebas : (which == 1 ? f->courier : f->courierBold);
}

juce::Font bebas (float h)              { return juce::Font (juce::FontOptions (typeface (0)).withHeight (h)); }
juce::Font courier (float h, bool bold) { return juce::Font (juce::FontOptions (typeface (bold ? 2 : 1)).withHeight (h)); }

static juce::String pct (double v)      { return juce::String ((int) std::lround (v * 100.0)) + " %"; }
static juce::String hz (double v)       { return v >= 1000.0 ? juce::String (v / 1000.0, 1) + " k" : juce::String ((int) std::lround (v)) + " Hz"; }

//======================================================================================
Look::Look()
{
    setColour (juce::TextEditor::backgroundColourId, col::bg0);
    setColour (juce::TextEditor::textColourId, col::cream);
    setColour (juce::TextEditor::highlightColourId, col::amber.withAlpha (0.35f));
    setColour (juce::TextEditor::highlightedTextColourId, col::cream);
    setColour (juce::TextEditor::outlineColourId, col::line);
    setColour (juce::TextEditor::focusedOutlineColourId, col::amber);
    setColour (juce::CaretComponent::caretColourId, col::amber);
    setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::ScrollBar::thumbColourId, col::amber.withAlpha (0.5f));
    setColour (juce::PopupMenu::backgroundColourId, col::bg2);
    setColour (juce::PopupMenu::textColourId, col::cream);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, col::amber);
    setColour (juce::PopupMenu::highlightedTextColourId, col::bg0);
    setColour (juce::Label::textColourId, col::cream);
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const auto kind = b.getProperties()["kind"].toString();
    const bool on = b.getToggleState();
    juce::Colour fill = kind == "talk" ? col::orange : (kind == "primary" ? col::amber : (kind == "chip" ? col::bg0 : (on ? col::amber : col::bg2)));
    if (kind == "aqua" && on) fill = col::aqua;
    if (! b.isEnabled()) fill = fill.withMultipliedSaturation (0.35f).withMultipliedBrightness (0.55f);
    if (down) fill = fill.darker (0.18f); else if (over) fill = fill.brighter (0.10f);
    const float rad = kind == "talk" ? 8.0f : 5.0f;
    if (kind == "talk")
    {
        g.setColour (col::orange.withAlpha (0.18f));
        g.fillRoundedRectangle (r.expanded (2.0f), rad + 2.0f);
        g.setGradientFill (juce::ColourGradient (fill.brighter (0.12f), 0, r.getY(), fill.darker (0.12f), 0, r.getBottom(), false));
    }
    else g.setColour (fill);
    g.fillRoundedRectangle (r, rad);
    if ((kind.isEmpty() || kind == "chip" || kind == "aqua") && ! on)
    {
        g.setColour (kind == "chip" ? col::line.brighter (0.2f) : col::line);
        g.drawRoundedRectangle (r, rad, 1.0f);
    }
}

void Look::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const auto kind = b.getProperties()["kind"].toString();
    const bool dark = kind == "talk" || kind == "primary" || b.getToggleState();
    g.setColour ((dark ? col::bg0 : (kind == "chip" ? col::dim.brighter (0.3f) : col::cream)).withAlpha (b.isEnabled() ? 1.0f : 0.55f));
    g.setFont (kind == "talk" ? bebas (32.0f) : (kind == "chip" ? bebas (14.0f) : getTextButtonFont (b, b.getHeight())));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), juce::Justification::centred, 1);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 3.0f;
    const auto c = bounds.getCentre();
    const float angle = a0 + pos * (a1 - a0);
    const auto accent = s.findColour (juce::Slider::rotarySliderFillColourId);

    juce::Path track; track.addCentredArc (c.x, c.y, radius, radius, 0.0f, a0, a1, true);
    g.setColour (col::line);
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path val; val.addCentredArc (c.x, c.y, radius, radius, 0.0f, a0, angle, true);
    g.setColour (accent);
    g.strokePath (val, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float kr = radius - 5.5f;
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (c.x - kr, c.y - kr + 1.5f, kr * 2.0f, kr * 2.0f);
    g.setGradientFill (juce::ColourGradient (col::cream, c.x, c.y - kr, col::cream.darker (0.28f), c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (col::bg0);
    juce::Path ptr; ptr.addRoundedRectangle (-1.6f, -kr + 2.0f, 3.2f, kr * 0.62f, 1.6f);
    g.fillPath (ptr, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void Look::fillTextEditorBackground (juce::Graphics& g, int w, int h, juce::TextEditor&)
{
    g.setColour (col::bg0);
    g.fillRoundedRectangle (0.0f, 0.0f, (float) w, (float) h, 5.0f);
}

void Look::drawTextEditorOutline (juce::Graphics& g, int w, int h, juce::TextEditor& te)
{
    g.setColour (te.hasKeyboardFocus (true) ? col::amber : col::line);
    g.drawRoundedRectangle (0.5f, 0.5f, (float) w - 1.0f, (float) h - 1.0f, 5.0f, 1.0f);
}

void Look::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int thumbStart, int thumbSize, bool, bool)
{
    g.setColour (col::amber.withAlpha (0.45f));
    if (vertical) g.fillRoundedRectangle ((float) x + 2.0f, (float) thumbStart, (float) w - 4.0f, (float) thumbSize, 2.0f);
    else          g.fillRoundedRectangle ((float) thumbStart, (float) y + 2.0f, (float) thumbSize, (float) h - 4.0f, 2.0f);
}

//======================================================================================
Knob::Knob (TalkProcessor& p, const char* paramId, const juce::String& l, juce::Colour accent, Format fmt)
    : label (l), format (std::move (fmt))
{
    init (accent);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, paramId, slider);
    if (auto* prm = p.apvts.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
}

Knob::Knob (const juce::String& l, juce::Colour accent, double min, double max, double def, Format fmt)
    : label (l), format (std::move (fmt))
{
    init (accent);
    slider.setRange (min, max);
    slider.setValue (def, juce::dontSendNotification);
    slider.setDoubleClickReturnValue (true, def);
}

void Knob::init (juce::Colour accent)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.addMouseListener (this, false);
    slider.onValueChange = [this] { repaint(); };
    addAndMakeVisible (slider);
}

void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (15);
    slider.setBounds (r);
}

void Knob::paint (juce::Graphics& g)
{
    const bool showValue = slider.isMouseOverOrDragging();
    auto r = getLocalBounds().removeFromBottom (15);
    g.setFont (bebas (14.0f));
    g.setColour (showValue ? col::cream : col::dim);
    juce::String text = label;
    if (showValue) text = format ? format (slider.getValue()) : pct (slider.getValue());
    g.drawFittedText (text, r, juce::Justification::centred, 1);
}

//======================================================================================
void Stepper::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::bg0); g.fillRoundedRectangle (r, 5.0f);
    g.setColour (col::line); g.drawRoundedRectangle (r, 5.0f, 1.0f);
    const float cy = r.getCentreY();
    juce::Path l, rr;
    l.addTriangle (r.getX() + 7.0f, cy, r.getX() + 15.0f, cy - 5.0f, r.getX() + 15.0f, cy + 5.0f);
    rr.addTriangle (r.getRight() - 7.0f, cy, r.getRight() - 15.0f, cy - 5.0f, r.getRight() - 15.0f, cy + 5.0f);
    g.setColour (col::cream.withAlpha (0.8f)); g.fillPath (l); g.fillPath (rr);
    const int i = getIndex ? getIndex() : 0;
    g.setColour (textColour); g.setFont (bebas (fontHeight));
    g.drawFittedText (items[juce::jlimit (0, juce::jmax (0, items.size() - 1), i)], getLocalBounds().reduced (20, 0), juce::Justification::centred, 1);
}

void Stepper::mouseDown (const juce::MouseEvent& e)
{
    if (items.isEmpty() || ! setIndex || ! getIndex) return;
    const int n = items.size(), i = getIndex();
    if (e.x < 22)                    setIndex ((i + n - 1) % n);
    else if (e.x > getWidth() - 22)  setIndex ((i + 1) % n);
    else
    {
        juce::PopupMenu m;
        for (int k = 0; k < n; ++k) m.addItem (k + 1, items[k], true, k == i);
        juce::Component::SafePointer<Stepper> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                         [safe] (int res) { if (safe != nullptr && res > 0 && safe->setIndex) { safe->setIndex (res - 1); safe->repaint(); } });
    }
    repaint();
}

void Seg::paint (juce::Graphics& g)
{
    const int n = juce::jmax (1, items.size());
    const int i = getIndex ? getIndex() : 0;
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (col::bg0); g.fillRoundedRectangle (r, 5.0f);
    const float w = r.getWidth() / (float) n;
    for (int k = 0; k < items.size(); ++k)
    {
        juce::Rectangle<float> c (r.getX() + w * (float) k, r.getY(), w, r.getHeight());
        if (k == i) { g.setColour (onColour); g.fillRoundedRectangle (c.reduced (1.5f), 4.0f); }
        g.setColour (k == i ? col::bg0 : col::cream.withAlpha (0.85f));
        g.setFont (bebas (juce::jmin (16.0f, r.getHeight() * 0.68f)));
        g.drawFittedText (items[k], c.toNearestInt().reduced (2, 0), juce::Justification::centred, 1);
    }
    g.setColour (col::line); g.drawRoundedRectangle (r, 5.0f, 1.0f);
}

void Seg::mouseDown (const juce::MouseEvent& e)
{
    if (items.isEmpty() || ! setIndex) return;
    setIndex (juce::jlimit (0, items.size() - 1, e.x * items.size() / juce::jmax (1, getWidth())));
    repaint();
}

void VoiceSlot::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const float a = active ? 1.0f : 0.45f;
    g.setColour (isMouseOver() ? col::bg2 : col::bg0); g.fillRoundedRectangle (r, 6.0f);
    g.setColour (isMouseOver() ? col::amber : col::line); g.drawRoundedRectangle (r, 6.0f, 1.0f);
    auto badge = r.removeFromLeft (r.getHeight()).reduced (8.0f);
    g.setColour ((letter == "A" ? col::orange : col::aqua).withAlpha (a)); g.fillEllipse (badge);
    g.setColour (col::bg0); g.setFont (bebas (20.0f)); g.drawText (letter, badge.toNearestInt(), juce::Justification::centred);
    auto t = r.reduced (2.0f, 4.0f).toNearestInt();
    g.setColour (col::cream.withAlpha (a)); g.setFont (bebas (18.0f));
    g.drawFittedText (name.isEmpty() ? juce::String ("CHOOSE A VOICE") : name.toUpperCase(), t.removeFromTop (t.getHeight() / 2 + 2), juce::Justification::centredLeft, 1);
    g.setColour (col::dim.withAlpha (a)); g.setFont (courier (11.5f));
    g.drawText (desc.isEmpty() ? juce::String ("click to browse") : desc, t, juce::Justification::centredLeft, true);
}

//======================================================================================
void WaveView::setTake (Take::Ptr t)
{
    if (t == take) return;
    take = t;
    rebuild();
    repaint();
}

void WaveView::setPlayhead (float p)
{
    if (std::abs (p - playhead) < 1.0e-5f) return;
    playhead = p;
    repaint();
}

void WaveView::rebuild()
{
    const int w = juce::jmax (1, getWidth());
    lo.assign ((size_t) w, 0.0f); hi.assign ((size_t) w, 0.0f);
    if (take == nullptr || take->length() < 2) return;
    const int n = take->length();
    auto* d = take->audio.getReadPointer (0);
    for (int x = 0; x < w; ++x)
    {
        const int a = (int) ((juce::int64) x * n / w), b = juce::jmax (a + 1, (int) ((juce::int64) (x + 1) * n / w));
        float mn = 0, mx = 0;
        for (int i = a; i < b && i < n; ++i) { mn = juce::jmin (mn, d[i]); mx = juce::jmax (mx, d[i]); }
        lo[(size_t) x] = mn; hi[(size_t) x] = mx;
    }
}

int WaveView::wordAt (float p) const
{
    if (take == nullptr || p < 0.0f) return -1;
    const int s = (int) (p * (float) take->length());
    for (int i = 0; i < (int) take->words.size(); ++i)
        if (s >= take->words[(size_t) i].start && s < take->words[(size_t) i].end) return i;
    return -1;
}

void WaveView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::bg0); g.fillRoundedRectangle (r, 6.0f);
    const int w = getWidth(), h = getHeight();

    if (take == nullptr || take->length() < 2)
    {
        g.setColour (col::dim); g.setFont (courier (14.0f));
        g.drawFittedText ("Your takes land here.\nDrop a WAV on the window to slice your own recording.", getLocalBounds().reduced (20), juce::Justification::centred, 2);
        g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        return;
    }

    const int n = take->length();
    const int mode = (int) proc.getParam (id::mode);
    const float mid = (float) h * 0.46f, amp = (float) h * 0.40f;
    auto xOf = [&] (int sample) { return (float) sample / (float) n * (float) w; };

    // fasce delle parole (o delle frasi)
    const int cur = wordAt (playhead);
    const bool byPhrase = (mode == modeSlice || mode == modeFlow) && (int) proc.getParam (id::unit) == 1 && ! take->phrases.empty();
    if (byPhrase)
    {
        for (size_t i = 0; i < take->phrases.size(); ++i)
        {
            const auto& p = take->phrases[i];
            const bool on = playhead >= 0.0f && (int) (playhead * (float) n) >= p.start && (int) (playhead * (float) n) < p.end;
            g.setColour (on ? col::orange.withAlpha (0.30f) : (i % 2 ? col::bg2.withAlpha (0.9f) : col::bg1));
            g.fillRect (xOf (p.start), 2.0f, xOf (p.end) - xOf (p.start), (float) h - 4.0f);
        }
    }
    else
    {
        for (size_t i = 0; i < take->words.size(); ++i)
        {
            const auto& wd = take->words[i];
            g.setColour ((int) i == cur ? col::orange.withAlpha (0.30f) : (i % 2 ? col::bg2.withAlpha (0.9f) : col::bg1));
            g.fillRect (xOf (wd.start), 2.0f, xOf (wd.end) - xOf (wd.start), (float) h - 4.0f);
        }
    }

    // forma d'onda
    const float s0 = proc.getParam (id::start), s1 = proc.getParam (id::end);
    for (int x = 0; x < w && x < (int) lo.size(); ++x)
    {
        const float p = (float) x / (float) w;
        const bool inside = mode > modeOneShot || (p >= s0 && p <= s1);
        g.setColour (inside ? col::amber : col::amber.withAlpha (0.25f));
        const float y0 = mid - hi[(size_t) x] * amp, y1 = mid - lo[(size_t) x] * amp;
        g.fillRect ((float) x, y0, 1.0f, juce::jmax (1.0f, y1 - y0));
    }

    // parole scritte sotto
    g.setFont (courier (11.0f));
    float lastRight = -100.0f;
    for (size_t i = 0; i < take->words.size(); ++i)
    {
        const auto& wd = take->words[i];
        const float x0 = xOf (wd.start);
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), wd.text) + 4.0f;
        if (x0 < lastRight + 2.0f) continue;
        g.setColour ((int) i == cur ? col::cream : col::dim);
        g.drawText (wd.text, juce::Rectangle<float> (x0 + 2.0f, (float) h - 15.0f, tw, 13.0f), juce::Justification::centredLeft, false);
        lastRight = x0 + tw;
    }

    // l'appoggio di ogni parola (dove attacca la voce): è il punto che in FLOW va sul beat
    {
        g.setColour (mode == modeFlow ? col::orange : col::orange.withAlpha (0.45f));
        for (auto& wd : take->words)
        {
            if (wd.anchor <= wd.start + 96) continue;                  // attacco immediato: niente da segnare
            const float xa = xOf (wd.anchor);
            juce::Path tri;
            tri.addTriangle (xa - 3.5f, 2.0f, xa + 3.5f, 2.0f, xa, 8.0f);
            g.fillPath (tri);
        }
    }

    // in SLICE: il tasto di ogni fetta
    if (mode == modeSlice)
    {
        g.setFont (bebas (11.0f)); g.setColour (col::aqua);
        float lastX = -100.0f;
        const int count = byPhrase ? (int) take->phrases.size() : (int) take->words.size();
        for (int i = 0; i < count && i < 92; ++i)
        {
            const float x0 = xOf (byPhrase ? take->phrases[(size_t) i].start : take->words[(size_t) i].start);
            // il numero d'ottava solo sui DO: così c'è posto per il nome di ogni tasto
            const int note = Engine::baseNote + i;
            const auto name = juce::MidiMessage::getMidiNoteName (note, true, note % 12 == 0, 3);
            const float need = note % 12 == 0 ? 18.0f : 15.0f;
            if (x0 < lastX + need) continue;
            g.setColour (note % 12 == 0 ? col::cream : col::aqua);
            g.drawText (name, juce::Rectangle<float> (x0 + 2.0f, 3.0f, 24.0f, 11.0f), juce::Justification::centredLeft, false);
            lastX = x0;
        }
    }

    // ritaglio (CLASSIC e 1-SHOT)
    if (mode <= modeOneShot)
    {
        g.setColour (col::aqua);
        for (float p : { s0, s1 })
        {
            const float x = juce::jlimit (1.0f, (float) w - 2.0f, p * (float) w);
            g.fillRect (x - 0.75f, 2.0f, 1.5f, (float) h - 4.0f);
            g.fillRoundedRectangle (x - 4.0f, 2.0f, 8.0f, 10.0f, 2.0f);
        }
    }

    // testina
    if (playhead >= 0.0f)
    {
        g.setColour (col::cream);
        g.fillRect (playhead * (float) w - 0.75f, 2.0f, 1.5f, (float) h - 4.0f);
        if (cur >= 0)
        {
            g.setFont (bebas (26.0f)); g.setColour (col::cream);
            g.drawText (take->words[(size_t) cur].text.toUpperCase(), 10, 14, w - 20, 28, juce::Justification::topLeft, true);
        }
    }
    g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
}

void WaveView::mouseMove (const juce::MouseEvent& e)
{
    if (take == nullptr) return;
    const int mode = (int) proc.getParam (id::mode);
    const float w = (float) getWidth();
    const bool nearHandle = mode <= modeOneShot && (std::abs ((float) e.x - proc.getParam (id::start) * w) < 7.0f || std::abs ((float) e.x - proc.getParam (id::end) * w) < 7.0f);
    setMouseCursor (nearHandle ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor);
}

void WaveView::mouseDown (const juce::MouseEvent& e)
{
    if (take == nullptr) return;
    const int mode = (int) proc.getParam (id::mode);
    const float w = (float) juce::jmax (1, getWidth());
    dragging = 0;
    if (mode <= modeOneShot)
    {
        if (std::abs ((float) e.x - proc.getParam (id::start) * w) < 7.0f) dragging = 1;
        else if (std::abs ((float) e.x - proc.getParam (id::end) * w) < 7.0f) dragging = 2;
        if (dragging != 0) return;
    }
    // clic su una parola (o frase): la fa sentire
    const int s = (int) ((float) e.x / w * (float) take->length());
    if ((mode == modeSlice || mode == modeFlow) && (int) proc.getParam (id::unit) == 1)
    {
        for (auto& p : take->phrases) if (s >= p.start && s < p.end) { proc.engine.auditionRegion (p.start, p.end); return; }
    }
    else
    {
        for (auto& wd : take->words) if (s >= wd.start && s < wd.end) { proc.engine.auditionRegion (wd.start, wd.end); return; }
    }
    proc.engine.auditionRegion (s, take->length());
}

void WaveView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == 0) return;
    const float p = juce::jlimit (0.0f, 1.0f, (float) e.x / (float) juce::jmax (1, getWidth()));
    if (dragging == 1) proc.setParam (id::start, juce::jmin (p, proc.getParam (id::end) - 0.01f));
    else               proc.setParam (id::end, juce::jmax (p, proc.getParam (id::start) + 0.01f));
    repaint();
}

//======================================================================================
void PatternView::update()
{
    const int p = (int) proc.getParam (id::pattern), s = proc.engine.flowStep.load();
    if (p != shownPattern || s != shownStep) { shownPattern = p; shownStep = s; repaint(); }
}

void PatternView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::bg0); g.fillRoundedRectangle (r, 6.0f);
    g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    const auto& pat = pattern ((int) proc.getParam (id::pattern));
    const int len = (int) std::strlen (pat.steps);
    const int perBar = pat.stepsPerBar;
    const int bars = juce::jmax (1, len / perBar);
    const float padX = 10.0f, top = 8.0f;
    const float rowH = (r.getHeight() - top * 2.0f - 13.0f) / (float) bars;
    const float cw = (r.getWidth() - padX * 2.0f) / (float) perBar;
    const int group = perBar % 3 == 0 ? 3 : 4;

    for (int i = 0; i < len; ++i)
    {
        const int bar = i / perBar, k = i % perBar;
        const float cx = padX + cw * ((float) k + 0.5f), cy = top + rowH * ((float) bar + 0.5f);
        const char ch = pat.steps[i];
        const bool here = (i == shownStep);
        float rad = ch == 'X' ? juce::jmin (cw, rowH) * 0.36f : (ch == 'x' ? juce::jmin (cw, rowH) * 0.27f : 1.8f);
        rad = juce::jmin (rad, 9.0f);
        juce::Colour c = ch == 'X' ? col::orange : (ch == 'x' ? col::amber : col::line.brighter (0.25f));
        if (pat.natural) { c = col::aqua.withAlpha (k % group == 0 ? 0.9f : 0.45f); rad = juce::jmin (juce::jmin (cw, rowH) * 0.22f, 6.0f); }
        if (here) { g.setColour (col::cream.withAlpha (0.25f)); g.fillEllipse (cx - rad - 4.0f, cy - rad - 4.0f, (rad + 4.0f) * 2.0f, (rad + 4.0f) * 2.0f); c = col::cream; }
        g.setColour (c); g.fillEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);
        if (k % group == 0 && bar == 0)
        {
            g.setColour (col::dim.withAlpha (0.7f)); g.setFont (bebas (11.0f));
            g.drawText (juce::String (k / group + 1), juce::Rectangle<float> (cx - 8.0f, r.getBottom() - 15.0f, 16.0f, 12.0f), juce::Justification::centred, false);
        }
    }
}

//======================================================================================
void DragHandle::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool has = proc.currentTake() != nullptr;
    g.setColour (has ? (isMouseOver() ? col::green.brighter (0.1f) : col::green) : col::bg2);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (has ? col::bg0 : col::dim);
    // sei puntini "afferrabili"
    for (int ix = 0; ix < 2; ++ix) for (int iy = 0; iy < 3; ++iy)
        g.fillEllipse (r.getX() + 10.0f + (float) ix * 6.0f, r.getCentreY() - 8.0f + (float) iy * 6.0f, 3.0f, 3.0f);
    g.setFont (bebas (19.0f));
    const bool flow = (int) proc.getParam (id::mode) == modeFlow;
    g.drawFittedText (flow ? "DRAG FLOW TO LIVE" : "DRAG TO LIVE", getLocalBounds().withTrimmedLeft (24), juce::Justification::centred, 1);
}

void DragHandle::mouseDrag (const juce::MouseEvent& e)
{
    if (started || e.getDistanceFromDragStart() < 6) return;
    started = true;
    juce::String err;
    auto f = proc.makeDragFile (err);
    if (! f.existsAsFile()) { proc.setStatus (err.isEmpty() ? juce::String ("Nothing to drag yet.") : err, true); return; }
    proc.setStatus ("Dragging " + f.getFileName());
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

//======================================================================================
VoiceBrowser::TypeModel::TypeModel (VoiceBrowser& o) : owner (o)
{
    int n; auto* t = voiceTypeTable (n);
    for (int i = 0; i < n; ++i)
    {
        if (t[i].group != nullptr) rows.push_back (-(i + 1));
        rows.push_back (i);
    }
}

void VoiceBrowser::TypeModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    int n; auto* t = voiceTypeTable (n);
    const int v = rows[(size_t) row];
    if (v < 0)
    {
        g.setColour (col::orange); g.setFont (bebas (13.0f));
        g.drawText (t[-v - 1].group, 4, 0, w - 8, h - 2, juce::Justification::bottomLeft);
        g.setColour (col::line); g.fillRect (4, h - 1, w - 12, 1);
        return;
    }
    const bool on = v == owner.activeType;
    if (on) { g.setColour (col::amber); g.fillRoundedRectangle (2.0f, 1.0f, (float) w - 8.0f, (float) h - 2.0f, 4.0f); }
    g.setColour (on ? col::bg0 : col::cream); g.setFont (bebas (16.0f));
    g.drawText (t[v].name, 10, 0, w - 18, h, juce::Justification::centredLeft, true);
}

void VoiceBrowser::TypeModel::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, (int) rows.size()) && rows[(size_t) row] >= 0) owner.pickType (rows[(size_t) row]);
}

VoiceBrowser::VoiceBrowser (TalkProcessor& p) : proc (p)
{
    tabs.items = { "MY VOICES", "VOICE LIBRARY" };
    tabs.getIndex = [this] { return library ? 1 : 0; };
    tabs.setIndex = [this] (int i) { library = i == 1; if (library && proc.libraryResults.empty()) search (0); list.updateContent(); list.deselectAllRows(); resized(); repaint(); };
    addAndMakeVisible (tabs);

    genderSeg.items = { "ANY", "MALE", "FEMALE" };
    genderSeg.getIndex = [this] { return gender; };
    genderSeg.setIndex = [this] (int i) { gender = i; search (0); };
    ageSeg.items = { "ANY AGE", "YOUNG", "MIDDLE", "OLD" };
    ageSeg.getIndex = [this] { return age; };
    ageSeg.setIndex = [this] (int i) { age = i; search (0); };
    addChildComponent (genderSeg); addChildComponent (ageSeg);

    searchEd.setFont (courier (15.0f));
    searchEd.setTextToShowWhenEmpty ("or describe it: deep, smoky, old...", col::dim);
    searchEd.onTextChange = [this] { if (activeType >= 0) { activeType = -1; typeList.repaint(); } };
    searchEd.onReturnKey = [this] { search (0); };
    addChildComponent (searchEd);
    searchBtn.getProperties().set ("kind", "primary");
    searchBtn.onClick = [this] { search (0); };
    addChildComponent (searchBtn);
    englishBtn.setClickingTogglesState (true);
    englishBtn.setToggleState (true, juce::dontSendNotification);
    englishBtn.onClick = [this] { activeType = -1; typeList.repaint(); search (0); };
    addChildComponent (englishBtn);
    moreBtn.onClick = [this] { search (page + 1); };
    addChildComponent (moreBtn);
    closeBtn.onClick = [this] { proc.stopPreview(); if (onClose) onClose(); };
    addAndMakeVisible (closeBtn);

    typeList.setModel (&typeModel);
    typeList.setRowHeight (23);
    addChildComponent (typeList);

    list.setModel (this);
    list.setRowHeight (46);
    addAndMakeVisible (list);
}

void VoiceBrowser::pickType (int typeIndex)
{
    int n; auto* t = voiceTypeTable (n);
    if (! juce::isPositiveAndBelow (typeIndex, n)) return;
    const auto& vt = t[typeIndex];
    searchEd.setText (vt.query, false);
    const juce::String gs (vt.gender), as (vt.age);
    gender = gs == "male" ? 1 : (gs == "female" ? 2 : 0);
    age = as == "young" ? 1 : (as == "middle_aged" ? 2 : (as == "old" ? 3 : 0));
    englishBtn.setToggleState (juce::String (vt.lang) == "en", juce::dontSendNotification);
    activeType = typeIndex;
    typeList.repaint();
    search (0);
}

const std::vector<VoiceInfo>& VoiceBrowser::current() const { return library ? proc.libraryResults : proc.myVoices; }

void VoiceBrowser::open (bool forB)
{
    targetB = forB;
    if (proc.myVoices.empty() && proc.elevenKey.isNotEmpty()) proc.refreshVoices();
    sync();
    setVisible (true);
    toFront (true);
}

void VoiceBrowser::sync()
{
    list.updateContent();
    list.repaint();
    moreBtn.setVisible (library && proc.libraryHasMore);
    repaint();
}

void VoiceBrowser::search (int pg)
{
    page = pg;
    static const char* const g[] = { "", "male", "female" };
    static const char* const a[] = { "", "young", "middle_aged", "old" };
    juce::String lang = englishBtn.getToggleState() ? "en" : "", fallback;
    if (activeType >= 0)
    {
        int n; auto* t = voiceTypeTable (n);
        lang = t[activeType].lang; fallback = t[activeType].fallback;
    }
    proc.searchLibrary (searchEd.getText(), g[juce::jlimit (0, 2, gender)], a[juce::jlimit (0, 3, age)], lang, pg, fallback);
    genderSeg.repaint(); ageSeg.repaint();
}

void VoiceBrowser::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (r.translated (0, 4), 10.0f);
    g.setColour (col::bg1); g.fillRoundedRectangle (r, 10.0f);
    g.setColour (col::amber); g.drawRoundedRectangle (r.reduced (0.75f), 10.0f, 1.5f);
    g.setFont (bebas (26.0f)); g.setColour (col::cream);
    g.drawText (juce::String ("VOICE ") + (targetB ? "B" : "A"), 18, 10, 200, 30, juce::Justification::centredLeft);
    g.setFont (courier (12.0f)); g.setColour (col::dim);
    juce::String hint = library ? "Pick a type on the left, or search. PLAY = listen, USE = pick it. A voice marked x2 / x3 CREDITS costs that much more."
                                : "PLAY = listen   USE = pick it        More voices: VOICE LIBRARY";
    if (proc.elevenKey.isEmpty()) hint = "No ElevenLabs key yet: open SETUP and paste it there.";
    else if (current().empty())   hint = proc.isWorking() ? "Loading..." : (library ? (proc.libraryError.isNotEmpty() ? proc.libraryError : juce::String ("Nothing found. Try other words.")) : juce::String ("No voices loaded yet."));
    g.drawFittedText (hint, 18, getHeight() - 38, getWidth() - 220, 30, juce::Justification::centredLeft, 2);
}

void VoiceBrowser::resized()
{
    auto r = getLocalBounds().reduced (16);
    auto top = r.removeFromTop (30);
    closeBtn.setBounds (top.removeFromRight (80));
    top.removeFromLeft (110);
    tabs.setBounds (top.removeFromLeft (300).reduced (0, 2));
    r.removeFromTop (8);

    for (auto* c : std::initializer_list<juce::Component*> { &searchEd, &searchBtn, &genderSeg, &ageSeg, &englishBtn, &typeList }) c->setVisible (library);
    if (library)
    {
        // a sinistra i tipi di voce, a destra la ricerca e i risultati
        auto left = r.removeFromLeft (226);
        r.removeFromLeft (10);
        typeList.setBounds (left.withTrimmedBottom (36));
        auto row = r.removeFromTop (28);
        searchBtn.setBounds (row.removeFromRight (90));
        row.removeFromRight (6);
        searchEd.setBounds (row);
        r.removeFromTop (6);
        auto row2 = r.removeFromTop (24);
        genderSeg.setBounds (row2.removeFromLeft (150)); row2.removeFromLeft (6);
        ageSeg.setBounds (row2.removeFromLeft (232)); row2.removeFromLeft (6);
        englishBtn.setBounds (row2);
        r.removeFromTop (6);
    }
    auto bottom = r.removeFromBottom (34);
    moreBtn.setBounds (bottom.removeFromRight (90).reduced (0, 4));
    list.setBounds (r);
}

int VoiceBrowser::getNumRows() { return (int) current().size(); }

void VoiceBrowser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    const auto& v = current();
    if (! juce::isPositiveAndBelow (row, (int) v.size())) return;
    const auto& x = v[(size_t) row];
    const auto& cur = targetB ? proc.voiceB : proc.voiceA;
    const bool isCur = cur.id == x.id;
    auto r = juce::Rectangle<int> (0, 0, w, h).reduced (0, 2).toFloat();
    g.setColour (selected ? col::bg2 : col::bg0); g.fillRoundedRectangle (r, 5.0f);
    if (isCur) { g.setColour (col::orange); g.drawRoundedRectangle (r.reduced (0.75f), 5.0f, 1.5f); }
    // PLAY
    auto play = r.removeFromLeft (46.0f).reduced (9.0f, 7.0f);
    g.setColour (col::amber); g.fillEllipse (play.withSizeKeepingCentre (26.0f, 26.0f));
    juce::Path tri; const auto c = play.getCentre();
    tri.addTriangle (c.x - 4.0f, c.y - 6.0f, c.x - 4.0f, c.y + 6.0f, c.x + 7.0f, c.y);
    g.setColour (col::bg0); g.fillPath (tri);
    // USE
    auto use = r.removeFromRight (64.0f).reduced (8.0f, 9.0f);
    g.setColour (isCur ? col::orange : col::green); g.fillRoundedRectangle (use, 4.0f);
    g.setColour (col::bg0); g.setFont (bebas (15.0f)); g.drawText (isCur ? "IN USE" : "USE", use.toNearestInt(), juce::Justification::centred);
    auto t = r.toNearestInt().reduced (4, 3);
    g.setColour (col::cream); g.setFont (bebas (19.0f));
    g.drawFittedText (x.name.toUpperCase(), t.removeFromTop (20), juce::Justification::centredLeft, 1);
    g.setColour (col::dim); g.setFont (courier (11.5f));
    g.drawText (x.desc, t, juce::Justification::centredLeft, true);
}

void VoiceBrowser::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    const auto& v = current();
    if (! juce::isPositiveAndBelow (row, (int) v.size())) return;
    if (e.x < 46)                         proc.previewVoice (v[(size_t) row]);
    else if (e.x > list.getWidth() - 80)  choose (row);
}

void VoiceBrowser::listBoxItemDoubleClicked (int row, const juce::MouseEvent& e) { if (e.x >= 46) choose (row); }

void VoiceBrowser::choose (int row)
{
    const auto& v = current();
    if (! juce::isPositiveAndBelow (row, (int) v.size())) return;
    (targetB ? proc.voiceB : proc.voiceA) = v[(size_t) row];
    proc.setStatus (juce::String ("Voice ") + (targetB ? "B" : "A") + ": " + v[(size_t) row].name);
    list.repaint();
}

//======================================================================================
SetupPanel::SetupPanel (TalkProcessor& p) : proc (p)
{
    for (auto* e : { &keyEd, &aiKeyEd, &aiModelEd })
    {
        e->setFont (courier (14.0f));
        addAndMakeVisible (*e);
    }
    keyEd.setPasswordCharacter ((juce::juce_wchar) 0x2022);
    aiKeyEd.setPasswordCharacter ((juce::juce_wchar) 0x2022);
    keyEd.setTextToShowWhenEmpty ("paste your ElevenLabs API key here", col::dim);
    aiKeyEd.setTextToShowWhenEmpty ("optional: Anthropic API key for the AI writer", col::dim);
    aiModelEd.setTextToShowWhenEmpty ("claude-sonnet-5-5", col::dim);

    logEd.setMultiLine (true); logEd.setReadOnly (true); logEd.setFont (courier (11.5f));
    logEd.setScrollbarsShown (true);
    addAndMakeVisible (logEd);

    modelSeg.items = { "ELEVEN V4", "ELEVEN V3", "MULTILINGUAL V2" };
    modelSeg.getIndex = [this] { return proc.voiceModel == "eleven_v3" ? 1 : (proc.voiceModel == "eleven_multilingual_v2" ? 2 : 0); };
    modelSeg.setIndex = [this] (int i)
    {
        static const char* const m[] = { "eleven_v4", "eleven_v3", "eleven_multilingual_v2" };
        proc.voiceModel = m[juce::jlimit (0, 2, i)];
        proc.saveSettings();
    };
    addAndMakeVisible (modelSeg);

    saveBtn.getProperties().set ("kind", "primary");
    saveBtn.onClick = [this]
    {
        proc.elevenKey = keyEd.getText().trim();
        proc.aiKey = aiKeyEd.getText().trim();
        proc.aiModel = aiModelEd.getText().trim().isEmpty() ? juce::String ("claude-sonnet-5-5") : aiModelEd.getText().trim();
        proc.saveSettings();
        if (proc.elevenKey.isEmpty()) { proc.setStatus ("Paste the ElevenLabs key first.", true); return; }
        proc.setStatus ("Checking the key...");
        proc.refreshAccount();
        proc.refreshVoices();
    };
    folderBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Where should TALKTOME keep its takes?", proc.getTakesFolder());
        juce::Component::SafePointer<SetupPanel> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr) return;
                                  auto f = fc.getResult();
                                  if (f.isDirectory()) { safe->proc.takesFolder = f.getFullPathName(); safe->proc.saveSettings(); safe->repaint(); }
                              });
    };
    showBtn.onClick = [this] { auto f = proc.getTakesFolder(); f.createDirectory(); f.revealToUser(); };
    copyBtn.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (proc.getLog().joinIntoString ("\n")); proc.setStatus ("Log copied."); };
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    for (auto* b : { &saveBtn, &folderBtn, &showBtn, &copyBtn, &closeBtn }) addAndMakeVisible (*b);
}

void SetupPanel::open()
{
    keyEd.setText (proc.elevenKey, false);
    aiKeyEd.setText (proc.aiKey, false);
    aiModelEd.setText (proc.aiModel, false);
    sync();
    setVisible (true);
    toFront (true);
}

void SetupPanel::sync()
{
    const auto text = proc.getLog().joinIntoString ("\n");
    if (text != logEd.getText()) { logEd.setText (text, false); logEd.moveCaretToEnd(); }
    modelSeg.repaint();
    repaint();
}

void SetupPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (r.translated (0, 4), 10.0f);
    g.setColour (col::bg1); g.fillRoundedRectangle (r, 10.0f);
    g.setColour (col::amber); g.drawRoundedRectangle (r.reduced (0.75f), 10.0f, 1.5f);
    g.setFont (bebas (26.0f)); g.setColour (col::cream);
    g.drawText ("SETUP", 18, 10, 200, 30, juce::Justification::centredLeft);

    auto label = [&] (const juce::String& t, int y) { g.setFont (bebas (16.0f)); g.setColour (col::amber); g.drawText (t, 18, y, getWidth() - 36, 18, juce::Justification::centredLeft); };
    auto note  = [&] (const juce::String& t, int y, int h, juce::Colour c) { g.setFont (courier (12.0f)); g.setColour (c); g.drawFittedText (t, 18, y, getWidth() - 36, h, juce::Justification::topLeft, 3); };

    label ("1  ELEVENLABS KEY (THE VOICE)", 50);
    juce::String acc = "On elevenlabs.io: Developers > API Keys > Create Key (leave Restrict Key off). Paste it above, press SAVE & TEST. The key stays on this computer, outside your Live sets.";
    juce::Colour accCol = col::dim;
    if (proc.account.ok)
    {
        acc = "Connected. Plan: " + proc.account.tier.toUpperCase() + "   Credits left this month: " + juce::String (proc.account.remaining())
              + " of " + juce::String (proc.account.limit) + "   (one character of text = about one credit)";
        accCol = col::green;
    }
    else if (proc.account.error.isNotEmpty() && proc.elevenKey.isNotEmpty()) { acc = "Not connected: " + proc.account.error; accCol = col::red; }
    note (acc, 106, 34, accCol);

    label ("2  VOICE MODEL", 146);
    note ("V4 is the most expressive. If your plan does not have it, TALKTOME falls back to V3 and then V2 by itself.", 196, 30, col::dim);

    label ("3  AI WRITER (OPTIONAL)", 232);
    note ("Without a key, WRITE uses the built-in writer. With an Anthropic key (console.anthropic.com), the AI button writes a new text around the meaning of your word every time.", 288, 44, col::dim);

    label ("4  TAKES FOLDER", 338);
    note (proc.getTakesFolder().getFullPathName(), 360, 30, col::cream);

    label ("LOG (if something fails, press COPY LOG and paste it to Claude)", 424);
}

void SetupPanel::resized()
{
    const int w = getWidth();
    closeBtn.setBounds (w - 98, 12, 80, 26);
    keyEd.setBounds (18, 72, w - 36 - 150, 28);
    saveBtn.setBounds (w - 18 - 140, 72, 140, 28);
    modelSeg.setBounds (18, 168, 420, 24);
    aiKeyEd.setBounds (18, 254, w - 36 - 230, 28);
    aiModelEd.setBounds (w - 18 - 220, 254, 220, 28);
    folderBtn.setBounds (18, 392, 150, 24);
    showBtn.setBounds (176, 392, 150, 24);
    copyBtn.setBounds (w - 18 - 110, 420, 110, 24);
    logEd.setBounds (18, 448, w - 36, getHeight() - 448 - 16);
}
}

//======================================================================================
//======================================================================================
using namespace ui;

namespace
{
    constexpr int W = 1060, H = 704;
    const juce::Rectangle<int> rSay    { 10, 80, 280, 262 };
    const juce::Rectangle<int> rScript { 296, 80, 464, 262 };
    const juce::Rectangle<int> rVoice  { 766, 80, 284, 262 };
    const juce::Rectangle<int> rTakes  { 10, 348, 236, 166 };
    const juce::Rectangle<int> rWave   { 252, 348, 608, 166 };
    const juce::Rectangle<int> rPlay   { 866, 348, 184, 166 };
    const juce::Rectangle<int> rFlow   { 10, 520, 1040, 84 };
    const juce::Rectangle<int> rChar   { 10, 610, 1040, 86 };
}

TalkEditor::TalkEditor (TalkProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p),
      intensity ("INTENSITY", col::orange, 0.0, 1.0, 0.5),
      wave (p), dragHandle (p),
      pitchKnob (p, id::pitch, "PITCH", col::aqua, [] (double v) { return (v > 0 ? "+" : "") + juce::String ((int) std::lround (v)) + " st"; }),
      releaseKnob (p, id::release, "RELEASE", col::aqua, [] (double v) { return juce::String ((int) std::lround (v)) + " ms"; }),
      patView (p),
      swingKnob (p, id::swing, "SWING", col::amber),
      gateKnob (p, id::gate, "GATE", col::amber, [] (double v) { return v >= 1.95 ? juce::String ("FULL") : pct (v); }),
      accentKnob (p, id::accent, "ACCENT", col::amber),
      loKnob (p, id::loCut, "LOW CUT", col::green, hz),
      hiKnob (p, id::hiCut, "HIGH CUT", col::green, hz),
      gritKnob (p, id::grit, "GRIT", col::orange),
      driveKnob (p, id::drive, "DRIVE", col::orange),
      wobbleKnob (p, id::wobble, "WOBBLE", col::orange),
      squashKnob (p, id::squash, "SQUASH", col::orange),
      noiseKnob (p, id::noise, "NOISE", col::amber),
      echoKnob (p, id::echo, "ECHO", col::aqua),
      fbKnob (p, id::echoFb, "REPEATS", col::aqua),
      spaceKnob (p, id::space, "SPACE", col::aqua),
      sizeKnob (p, id::size, "SIZE", col::aqua),
      outKnob (p, id::out, "OUTPUT", col::cream, [] (double v) { return juce::String (v, 1) + " dB"; }),
      browser (p), setup (p)
{
    setLookAndFeel (&look);
    setSize (W, H);

    auto choiceGet = [this] (const char* pid) { return [this, pid] { return (int) proc.getParam (pid); }; };
    auto choiceSet = [this] (const char* pid) { return [this, pid] (int i) { proc.setParam (pid, (float) i); }; };
    auto attachToggle = [this] (juce::TextButton& b, const char* pid)
    {
        b.setClickingTogglesState (true);
        buttonAtts.push_back (std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, pid, b));
        addAndMakeVisible (b);
    };

    //---- intestazione
    setupBtn.onClick = [this] { browser.setVisible (false); setup.open(); };
    addAndMakeVisible (setupBtn);

    //---- 1 · la parola
    wordEd.setFont (courier (22.0f, true));
    wordEd.setJustification (juce::Justification::centredLeft);
    wordEd.setColour (juce::TextEditor::textColourId, col::amber);
    wordEd.setTextToShowWhenEmpty ("a word...", col::dim);
    wordEd.setText (proc.script.word, false);
    wordEd.onTextChange = [this] { proc.script.word = wordEd.getText(); };
    wordEd.onReturnKey = [this] { proc.writeScript(); };
    addAndMakeVisible (wordEd);

    const auto styles = Writer::styleNames();
    for (int i = 0; i < styles.size(); ++i)
    {
        auto* b = styleBtns.add (new juce::TextButton (styles[i]));
        b->setTooltip (Writer::styleHint (i));
        b->onClick = [this, i] { proc.script.style = i; proc.changed(); };
        addAndMakeVisible (b);
    }
    moodStep.items = Writer::moodNames();
    moodStep.fontHeight = 16.0f;
    moodStep.getIndex = [this] { return proc.script.mood; };
    moodStep.setIndex = [this] (int i) { proc.script.mood = i; proc.changed(); };
    addAndMakeVisible (moodStep);
    lengthSeg.items = Writer::lengthNames();
    lengthSeg.getIndex = [this] { return proc.script.length; };
    lengthSeg.setIndex = [this] (int i) { proc.script.length = i; proc.changed(); };
    addAndMakeVisible (lengthSeg);
    writeBtn.getProperties().set ("kind", "primary");
    writeBtn.onClick = [this] { proc.writeScript(); };
    addAndMakeVisible (writeBtn);
    aiBtn.setClickingTogglesState (true);
    aiBtn.getProperties().set ("kind", "aqua");
    aiBtn.setTooltip ("Use the AI writer (needs an Anthropic key in SETUP)");
    aiBtn.onClick = [this]
    {
        if (aiBtn.getToggleState() && proc.aiKey.isEmpty())
        {
            aiBtn.setToggleState (false, juce::dontSendNotification);
            proc.setStatus ("The AI writer needs an Anthropic key: open SETUP. The built-in writer works without it.", true);
            return;
        }
        proc.script.useAi = aiBtn.getToggleState();
    };
    addAndMakeVisible (aiBtn);

    //---- 2 · il copione
    scriptEd.setMultiLine (true, true);
    scriptEd.setReturnKeyStartsNewLine (true);
    scriptEd.setScrollbarsShown (true);
    scriptEd.setFont (courier (15.5f));
    scriptEd.setLineSpacing (1.25f);
    scriptEd.setIndents (10, 8);
    scriptEd.setTextToShowWhenEmpty ("Press WRITE, or type what the voice should say.\n\n[tags in brackets] direct the delivery.\nLines starting with A: and B: make a dialogue.", col::dim);
    scriptEd.setText (proc.script.text, false);
    scriptEd.onTextChange = [this] { proc.script.text = scriptEd.getText(); repaint (rScript); };
    addAndMakeVisible (scriptEd);

    //---- 3 · la voce
    slotA.letter = "A"; slotB.letter = "B";
    slotA.onClick = [this] { setup.setVisible (false); browser.open (false); };
    slotB.onClick = [this] { setup.setVisible (false); browser.open (true); };
    addAndMakeVisible (slotA); addAndMakeVisible (slotB);
    intensity.slider.setValue (proc.script.intensity, juce::dontSendNotification);
    intensity.slider.onValueChange = [this] { proc.script.intensity = (float) intensity.slider.getValue(); intensity.repaint(); };
    addAndMakeVisible (intensity);
    takesSeg.items = { "1", "2", "3" };
    takesSeg.getIndex = [this] { return proc.script.takesPerGo - 1; };
    takesSeg.setIndex = [this] (int i) { proc.script.takesPerGo = i + 1; };
    addAndMakeVisible (takesSeg);
    talkBtn.getProperties().set ("kind", "talk");
    talkBtn.onClick = [this] { juce::Component::unfocusAllComponents(); proc.talk(); };
    addAndMakeVisible (talkBtn);

    //---- take
    takeList.setModel (this);
    takeList.setRowHeight (30);
    addAndMakeVisible (takeList);
    modeSeg.items = modeNames();
    modeSeg.getIndex = choiceGet (id::mode);
    modeSeg.setIndex = [this] (int i) { proc.setParam (id::mode, (float) i); updateModeControls(); };
    addAndMakeVisible (modeSeg);
    addAndMakeVisible (wave);
    playBtn.getProperties().set ("kind", "primary");
    playBtn.onClick = [this] { juce::Component::unfocusAllComponents(); proc.audition (! proc.engine.isBusy()); };
    addAndMakeVisible (playBtn);
    attachToggle (revBtn, id::reverse);
    slicePlaySeg.items = slicePlayNames();
    slicePlaySeg.getIndex = choiceGet (id::slicePlay);
    slicePlaySeg.setIndex = choiceSet (id::slicePlay);
    addChildComponent (slicePlaySeg);
    wetBtn.setClickingTogglesState (true);
    wetBtn.setToggleState (proc.dragWet, juce::dontSendNotification);
    wetBtn.onClick = [this] { proc.dragWet = wetBtn.getToggleState(); };
    addAndMakeVisible (wetBtn);
    addAndMakeVisible (dragHandle);
    addAndMakeVisible (pitchKnob); addAndMakeVisible (releaseKnob);

    //---- flow
    patStep.items = ttm::patternNames();
    patStep.getIndex = choiceGet (id::pattern);
    patStep.setIndex = [this] (int i) { proc.setParam (id::pattern, (float) i); repaint (rFlow); };
    addAndMakeVisible (patStep);
    addAndMakeVisible (patView);
    unitSeg.items = { "BY WORD", "BY PHRASE" }; unitSeg.getIndex = choiceGet (id::unit);
    unitSeg.setIndex = [this] (int i) { proc.setParam (id::unit, (float) i); wave.repaint(); };
    rateSeg.items = { "1/2", "1x", "2x" }; rateSeg.getIndex = choiceGet (id::rate); rateSeg.setIndex = choiceSet (id::rate);
    breathSeg.items = breathNames(); breathSeg.getIndex = choiceGet (id::breath); breathSeg.setIndex = choiceSet (id::breath);
    for (auto* s : { &rateSeg, &breathSeg }) addAndMakeVisible (*s);
    addChildComponent (unitSeg);
    attachToggle (loopBtn, id::flowLoop);
    attachToggle (fitBtn, id::fit);
    fitBtn.setTooltip ("ON: every word is heard to its end, the next one waits for the next dot. OFF: one word per dot, cut on the grid.");
    for (auto* k : { &swingKnob, &gateKnob, &accentKnob }) addAndMakeVisible (*k);

    //---- carattere
    { int n; auto* tab = characterTable (n); for (int i = 0; i < n; ++i) charStep.items.add (tab[i].name); }
    charStep.getIndex = [this] { return proc.characterIndex; };
    charStep.setIndex = [this] (int i) { proc.applyCharacter (i); };
    addAndMakeVisible (charStep);
    noiseStep.items = noiseNames(); noiseStep.fontHeight = 14.0f; noiseStep.textColour = col::cream;
    noiseStep.getIndex = choiceGet (id::noiseType); noiseStep.setIndex = choiceSet (id::noiseType);
    echoStep.items = echoDivNames(); echoStep.fontHeight = 14.0f; echoStep.textColour = col::cream;
    echoStep.getIndex = choiceGet (id::echoDiv); echoStep.setIndex = choiceSet (id::echoDiv);
    addAndMakeVisible (noiseStep); addAndMakeVisible (echoStep);
    for (auto* k : { &loKnob, &hiKnob, &gritKnob, &driveKnob, &wobbleKnob, &squashKnob, &noiseKnob, &echoKnob, &fbKnob, &spaceKnob, &sizeKnob, &outKnob })
        addAndMakeVisible (*k);

    refreshables = { &moodStep, &lengthSeg, &takesSeg, &modeSeg, &patStep, &unitSeg, &slicePlaySeg, &rateSeg, &breathSeg, &charStep, &noiseStep, &echoStep };

    //---- pannelli sopra
    browser.onClose = [this] { browser.setVisible (false); sync(); };
    setup.onClose = [this] { setup.setVisible (false); sync(); };
    addChildComponent (browser);
    addChildComponent (setup);

    // solo i campi di testo prendono la tastiera: così la barra spaziatrice non "preme" mai un pulsante
    // (TALK costa crediti) e, fuori dai campi di testo, i tasti tornano a Live
    std::function<void (juce::Component&)> noFocus = [&noFocus] (juce::Component& c)
    {
        if (dynamic_cast<juce::TextEditor*> (&c) != nullptr) return;      // i campi di testo restano come sono
        c.setWantsKeyboardFocus (false);
        c.setMouseClickGrabsKeyboardFocus (false);
        for (auto* ch : c.getChildren()) noFocus (*ch);
    };
    for (auto* ch : getChildren()) noFocus (*ch);
    setWantsKeyboardFocus (true);

    resized();
    updateModeControls();
    sync();
    startTimerHz (30);
}

void TalkEditor::mouseDown (const juce::MouseEvent&)
{
    // clic sul fondo: i campi di testo lasciano la tastiera
    juce::Component::unfocusAllComponents();
}

TalkEditor::~TalkEditor()
{
    stopTimer();
    proc.stopPreview();
    setLookAndFeel (nullptr);
}

void TalkEditor::resized()
{
    setupBtn.setBounds (W - 10 - 84, 12, 84, 26);

    // 1
    {
        auto r = rSay.reduced (10);
        r.removeFromTop (20);
        wordEd.setBounds (r.removeFromTop (34));
        r.removeFromTop (6);
        auto grid = r.removeFromTop (126);
        const int cw = (grid.getWidth() - 4) / 2;
        for (int i = 0; i < styleBtns.size(); ++i)
            styleBtns[i]->setBounds (grid.getX() + (i % 2) * (cw + 4), grid.getY() + (i / 2) * 21, cw, 19);
        r.removeFromTop (6);
        auto row = r.removeFromTop (24);
        moodStep.setBounds (row.removeFromLeft (150)); row.removeFromLeft (4);
        lengthSeg.setBounds (row);
        r.removeFromTop (6);
        auto row2 = r.removeFromTop (28);
        aiBtn.setBounds (row2.removeFromRight (52)); row2.removeFromRight (4);
        writeBtn.setBounds (row2);
    }
    // 2
    {
        auto r = rScript.reduced (10);
        r.removeFromTop (20);
        r.removeFromBottom (18);
        scriptEd.setBounds (r);
    }
    // 3
    {
        auto r = rVoice.reduced (10);
        r.removeFromTop (20);
        slotA.setBounds (r.removeFromTop (40)); r.removeFromTop (4);
        slotB.setBounds (r.removeFromTop (40)); r.removeFromTop (6);
        auto talk = r.removeFromBottom (46);
        talkBtn.setBounds (talk);
        r.removeFromBottom (6);
        auto left = r.removeFromLeft (92);
        intensity.setBounds (left.withSizeKeepingCentre (84, juce::jmin (left.getHeight(), 86)));
        r.removeFromLeft (10);
        r.removeFromTop (18);
        takesSeg.setBounds (r.removeFromTop (24).removeFromLeft (120));
    }
    // take
    {
        auto r = rTakes.reduced (8);
        r.removeFromTop (20);
        takeList.setBounds (r);
        auto wv = rWave.reduced (8);
        auto top = wv.removeFromTop (24);
        modeSeg.setBounds (top.removeFromLeft (252)); top.removeFromLeft (6);
        revBtn.setBounds (top.removeFromRight (72)); top.removeFromRight (6);
        unitSeg.setBounds (top.removeFromLeft (122)); top.removeFromLeft (6);
        slicePlaySeg.setBounds (top);
        wv.removeFromTop (6);
        wave.setBounds (wv);
        auto pl = rPlay.reduced (10);
        playBtn.setBounds (pl.removeFromTop (28)); pl.removeFromTop (5);
        dragHandle.setBounds (pl.removeFromTop (34)); pl.removeFromTop (4);
        wetBtn.setBounds (pl.removeFromTop (20)); pl.removeFromTop (2);
        auto kn = pl;
        pitchKnob.setBounds (kn.removeFromLeft (kn.getWidth() / 2).withSizeKeepingCentre (56, juce::jmin (kn.getHeight(), 56)));
        releaseKnob.setBounds (kn.withSizeKeepingCentre (56, juce::jmin (kn.getHeight(), 56)));
    }
    // flow
    {
        const int y = rFlow.getY();
        patStep.setBounds (20, y + 24, 204, 26);
        patView.setBounds (232, y + 8, 256, 68);
        breathSeg.setBounds (550, y + 12, 130, 24);
        rateSeg.setBounds (728, y + 12, 96, 24);
        loopBtn.setBounds (550, y + 46, 62, 24);
        fitBtn.setBounds (618, y + 46, 110, 24);
        int x = 842;
        for (auto* k : { &swingKnob, &gateKnob, &accentKnob }) { k->setBounds (x, y + 8, 56, 68); x += 62; }
    }
    // carattere
    {
        const int y = rChar.getY();
        charStep.setBounds (20, y + 30, 184, 28);
        int x = 212;
        auto place = [&] (Knob& k) { k.setBounds (x, y + 10, 54, 68); x += 55; };
        place (loKnob); place (hiKnob); place (gritKnob); place (driveKnob); place (wobbleKnob); place (squashKnob); place (noiseKnob);
        noiseStep.setBounds (x, y + 30, 76, 24); x += 80;
        place (echoKnob); place (fbKnob);
        echoStep.setBounds (x, y + 30, 70, 24); x += 74;
        place (spaceKnob); place (sizeKnob); place (outKnob);
    }
    browser.setBounds (110, 58, 840, 636);
    setup.setBounds (170, 60, 720, 630);
}

void TalkEditor::panel (juce::Graphics& g, juce::Rectangle<int> r, const juce::String& title, juce::Colour accent)
{
    g.setColour (col::bg1); g.fillRoundedRectangle (r.toFloat(), 8.0f);
    g.setColour (col::line.withAlpha (0.6f)); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 8.0f, 1.0f);
    g.setColour (accent); g.fillRoundedRectangle ((float) r.getX() + 10.0f, (float) r.getY() + 11.0f, 4.0f, 12.0f, 2.0f);
    g.setFont (bebas (16.0f)); g.setColour (col::cream.withAlpha (0.9f));
    g.drawText (title, r.getX() + 20, r.getY() + 7, r.getWidth() - 30, 20, juce::Justification::centredLeft);
}

void TalkEditor::paint (juce::Graphics& g)
{
    g.fillAll (col::bg0);

    // intestazione
    g.setColour (col::cream); g.setFont (bebas (46.0f));
    g.drawText ("TALKTOME", 12, 2, 220, 50, juce::Justification::centredLeft);
    g.setColour (col::dim); g.setFont (bebas (15.0f));
    g.drawText ("A VOICE FOR YOUR RECORDS", 184, 10, 300, 16, juce::Justification::centredLeft);
    g.setColour (col::orange);
    g.drawText ("PAFFETTI  /  POWERED BY BLACK LOOPS", 184, 27, 300, 16, juce::Justification::centredLeft);
    g.setColour (col::dim.withAlpha (0.7f)); g.setFont (bebas (13.0f));
    g.drawText (juce::String ("V") + TTM_VERSION, W - 10 - 84 - 60, 16, 52, 18, juce::Justification::centredRight);

    // la scala della radio: ogni stile è una stazione
    {
        juce::Rectangle<float> dial (352.0f, 9.0f, 296.0f, 34.0f);
        g.setColour (col::bg1); g.fillRoundedRectangle (dial, 5.0f);
        g.setColour (col::line.withAlpha (0.7f)); g.drawRoundedRectangle (dial.reduced (0.5f), 5.0f, 1.0f);
        const float x0 = dial.getX() + 14.0f, span = dial.getWidth() - 28.0f;
        for (int i = 0; i <= 60; ++i)
        {
            const float x = x0 + span * (float) i / 60.0f;
            const bool major = i % 12 == 0, mid = i % 6 == 0;
            g.setColour (col::cream.withAlpha (major ? 0.75f : (mid ? 0.45f : 0.25f)));
            g.fillRect (x - 0.5f, dial.getY() + 5.0f, 1.0f, major ? 10.0f : (mid ? 7.0f : 4.0f));
            if (major)
            {
                g.setFont (bebas (11.0f)); g.setColour (col::dim);
                g.drawText (juce::String (88 + i / 3), juce::Rectangle<float> (x - 12.0f, dial.getBottom() - 15.0f, 24.0f, 12.0f), juce::Justification::centred, false);
            }
        }
        const int nStyles = juce::jmax (1, styleBtns.size());
        const float nx = x0 + span * ((float) proc.script.style + 0.5f) / (float) nStyles;
        g.setColour (col::orange.withAlpha (0.25f)); g.fillRect (nx - 3.0f, dial.getY() + 3.0f, 6.0f, dial.getHeight() - 6.0f);
        g.setColour (col::orange); g.fillRect (nx - 1.0f, dial.getY() + 3.0f, 2.0f, dial.getHeight() - 6.0f);
    }

    // ON AIR
    {
        juce::Rectangle<float> r ((float) W - 10 - 84 - 60 - 100, 12.0f, 92.0f, 26.0f);
        g.setColour (col::red.withAlpha (0.10f + 0.35f * lamp)); g.fillRoundedRectangle (r.expanded (3.0f), 8.0f);
        g.setColour (col::red.interpolatedWith (col::bg2, 1.0f - lamp).withAlpha (1.0f)); g.fillRoundedRectangle (r, 5.0f);
        g.setColour (lamp > 0.3f ? col::cream : col::dim.withAlpha (0.6f)); g.setFont (bebas (18.0f));
        g.drawText ("ON AIR", r.toNearestInt(), juce::Justification::centred);
    }
    // crediti
    {
        juce::String c = proc.elevenKey.isEmpty() ? juce::String ("NO KEY YET: OPEN SETUP")
                         : (proc.account.ok ? juce::String (proc.account.remaining()) + " CREDITS LEFT" : juce::String ("NOT CONNECTED"));
        g.setColour (proc.account.ok ? col::green : col::amber); g.setFont (bebas (15.0f));
        g.drawText (c, W - 10 - 84 - 60 - 100 - 260, 16, 250, 18, juce::Justification::centredRight);
    }

    // riga di stato
    {
        juce::Rectangle<int> r (10, 52, W - 20, 22);
        g.setColour (col::bg1); g.fillRoundedRectangle (r.toFloat(), 5.0f);
        const bool err = proc.statusIsError();
        juce::String s = proc.getStatus();
        if (proc.isWorking()) s << juce::String::repeatedString (" .", 1 + (spin / 8) % 3);
        g.setColour (err ? col::red.brighter (0.25f) : col::amber); g.setFont (courier (13.0f, true));
        g.drawText (s, r.reduced (10, 0), juce::Justification::centredLeft, true);
    }

    panel (g, rSay, "1  THE WORD", col::amber);
    panel (g, rScript, "2  THE SCRIPT", col::amber);
    panel (g, rVoice, "3  THE VOICE", col::orange);
    panel (g, rTakes, "TAKES", col::green);
    if (proc.takes.isEmpty())
    {
        g.setFont (courier (12.0f)); g.setColour (col::dim);
        g.drawFittedText ("nothing yet:\nWRITE, then TALK", rTakes.reduced (16).withTrimmedTop (20), juce::Justification::centred, 2);
    }
    g.setColour (col::bg1); g.fillRoundedRectangle (rWave.toFloat(), 8.0f);
    g.setColour (col::line.withAlpha (0.6f)); g.drawRoundedRectangle (rWave.toFloat().reduced (0.5f), 8.0f, 1.0f);
    g.setColour (col::bg1); g.fillRoundedRectangle (rPlay.toFloat(), 8.0f);
    g.setColour (col::line.withAlpha (0.6f)); g.drawRoundedRectangle (rPlay.toFloat().reduced (0.5f), 8.0f, 1.0f);

    // piè del copione
    {
        const auto text = scriptEd.getText();
        const int chars = text.length();
        g.setFont (courier (11.5f)); g.setColour (col::dim);
        g.drawText (juce::String (chars) + " characters x " + juce::String (proc.script.takesPerGo) + " = about " + juce::String (chars * proc.script.takesPerGo) + " credits",
                    rScript.getX() + 12, rScript.getBottom() - 22, 270, 16, juce::Justification::centredLeft);
        g.drawText ("A: / B: = two voices", rScript.getRight() - 172, rScript.getBottom() - 22, 160, 16, juce::Justification::centredRight);
    }
    // voce: etichette
    {
        auto r = rVoice.reduced (10);
        g.setFont (bebas (13.0f)); g.setColour (col::dim);
        g.drawText ("TAKES PER GO", r.getX() + 102, r.getY() + 112, 120, 14, juce::Justification::centredLeft);
        g.setFont (courier (11.0f));
        g.drawFittedText ("intensity: low = steady voice, high = it lets go", r.getX() + 102, r.getY() + 160, r.getWidth() - 104, 30, juce::Justification::topLeft, 2);
    }

    // flow
    {
        const bool flowOn = (int) proc.getParam (id::mode) == modeFlow;
        panel (g, rFlow, "", col::aqua);
        g.setFont (bebas (16.0f)); g.setColour (col::cream.withAlpha (0.9f));
        g.drawText ("FLOW  /  WORDS ON THE BEAT", rFlow.getX() + 20, rFlow.getY() + 4, 220, 20, juce::Justification::centredLeft);
        g.setFont (courier (11.0f)); g.setColour (flowOn ? col::dim : col::amber);
        const auto& pat = pattern ((int) proc.getParam (id::pattern));
        g.drawFittedText (flowOn ? juce::String (pat.hint) : juce::String ("pick FLOW above to hear it: hold a key and the words follow the beat"),
                          20, rFlow.getY() + 52, 206, 28, juce::Justification::topLeft, 2);
        g.setFont (bebas (13.0f)); g.setColour (col::dim);
        g.drawText ("BREATH", 492, rFlow.getY() + 12, 54, 24, juce::Justification::centredRight);
        g.drawText ("SPEED", 686, rFlow.getY() + 12, 38, 24, juce::Justification::centredRight);
    }
    panel (g, rChar, "CHARACTER", col::orange);
}

//======================================================================================
int TalkEditor::getNumRows() { return proc.takes.size(); }

void TalkEditor::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    auto t = proc.takes[row];
    if (t == nullptr) return;
    const bool sel = row == proc.selectedTake;
    auto r = juce::Rectangle<int> (0, 0, w, h).reduced (0, 2).toFloat();
    g.setColour (sel ? col::green.withAlpha (0.9f) : col::bg0); g.fillRoundedRectangle (r, 4.0f);
    g.setColour (sel ? col::bg0 : col::cream); g.setFont (bebas (16.0f));
    const auto nm = t->name.toUpperCase();
    const int nw = juce::jmin (w - 76, (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), nm) + 4);
    g.drawText (nm, 8, 2, nw, h - 4, juce::Justification::centredLeft, true);
    g.setFont (courier (10.5f)); g.setColour (sel ? col::bg0.withAlpha (0.8f) : col::dim);
    if (w - 76 - nw > 30) g.drawText (t->voiceName.toLowerCase(), 12 + nw, 3, w - 76 - nw, h - 4, juce::Justification::centredLeft, true);
    g.setFont (courier (11.0f));
    g.drawText (juce::String (t->seconds(), 1) + "s", w - 62, 2, 36, h - 4, juce::Justification::centredRight);
    // x
    g.setColour (sel ? col::bg0.withAlpha (0.7f) : col::dim.withAlpha (0.7f));
    const float cx = (float) w - 13.0f, cy = (float) h * 0.5f;
    g.drawLine (cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f, 1.6f); g.drawLine (cx - 4.0f, cy + 4.0f, cx + 4.0f, cy - 4.0f, 1.6f);
}

void TalkEditor::listBoxItemClicked (int row, const juce::MouseEvent& e)
{
    if (e.x > takeList.getWidth() - 34) proc.deleteTake (row);
    else                                 proc.selectTake (row);
}

void TalkEditor::deleteKeyPressed (int row) { proc.deleteTake (row); }

bool TalkEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (juce::File (f).hasFileExtension ("wav;aif;aiff;mp3;flac")) return true;
    return false;
}

void TalkEditor::filesDropped (const juce::StringArray& files, int, int)
{
    for (auto& f : files) if (juce::File (f).hasFileExtension ("wav;aif;aiff;mp3;flac")) proc.importTake (juce::File (f));
}

void TalkEditor::sync()
{
    // i campi di testo e il processore restano allineati mentre si scrive: se differiscono, ha scritto il plugin (WRITE)
    if (wordEd.getText() != proc.script.word)   wordEd.setText (proc.script.word, false);
    if (scriptEd.getText() != proc.script.text) scriptEd.setText (proc.script.text, false);

    for (int i = 0; i < styleBtns.size(); ++i) styleBtns[i]->setToggleState (i == proc.script.style, juce::dontSendNotification);
    aiBtn.setToggleState (proc.script.useAi && proc.aiKey.isNotEmpty(), juce::dontSendNotification);
    if (std::abs (intensity.slider.getValue() - (double) proc.script.intensity) > 0.001 && ! intensity.slider.isMouseButtonDown())
        intensity.slider.setValue (proc.script.intensity, juce::dontSendNotification);
    wetBtn.setToggleState (proc.dragWet, juce::dontSendNotification);

    slotA.name = proc.voiceA.name; slotA.desc = proc.voiceA.desc;
    slotB.name = proc.voiceB.name; slotB.desc = proc.voiceB.desc;
    bool dialogue = false;
    { juce::StringArray ls; ls.addLines (proc.script.text); for (auto& l : ls) { auto t = l.trim(); dialogue = dialogue || t.startsWithIgnoreCase ("A:") || t.startsWithIgnoreCase ("B:"); } }
    slotB.active = dialogue;
    slotA.repaint(); slotB.repaint();

    takeList.updateContent();
    takeList.repaint();
    wave.setTake (proc.currentTake());
    wave.repaint();
    dragHandle.repaint();
    talkBtn.setEnabled (! proc.isWorking());
    talkBtn.setButtonText (proc.isWorking() ? "..." : "TALK");
    if (browser.isVisible()) browser.sync();
    if (setup.isVisible()) setup.sync();
    repaint();
}

void TalkEditor::timerCallback()
{
    proc.housekeeping();
    ++spin;
    const int c = proc.getChangeCount();
    if (c != lastChange) { lastChange = c; sync(); }

    if ((int) proc.getParam (id::mode) != shownMode) updateModeControls();
    wave.setPlayhead (proc.engine.playhead.load());
    patView.update();
    for (auto* r : refreshables) r->refresh();

    const bool busy = proc.engine.isBusy();
    if (playBtn.getButtonText() != (busy ? "STOP" : "PLAY")) playBtn.setButtonText (busy ? "STOP" : "PLAY");

    const float target = juce::jlimit (0.0f, 1.0f, proc.outLevel.load() * 3.0f);
    const float nl = target > lamp ? target : lamp * 0.88f;
    if (std::abs (nl - lamp) > 0.01f) { lamp = nl; repaint (W - 280, 6, 140, 40); }
    if (proc.isWorking() && spin % 8 == 0) repaint (10, 52, W - 20, 22);
}

void TalkEditor::testOpen (int which)
{
    browser.setVisible (false); setup.setVisible (false);
    if (which == 1) { browser.open (false); browser.showLibrary (false); }
    if (which == 2) { browser.open (true);  browser.showLibrary (true); }
    if (which == 3) setup.open();
}

void TalkEditor::updateModeControls()
{
    shownMode = (int) proc.getParam (id::mode);
    unitSeg.setVisible (shownMode == modeSlice || shownMode == modeFlow);     // a parole o a frasi: vale per SLICE e per FLOW
    slicePlaySeg.setVisible (shownMode == modeSlice);
    wave.modeChanged();
    dragHandle.repaint();
    repaint();
}
