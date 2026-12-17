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

// giapponese, cinese, coreano: i caratteri che i nostri font non hanno vengono dai font del sistema
static juce::FontOptions withCJK (juce::FontOptions o)
{
    return o.withFallbacks ({ "Hiragino Sans", "Hiragino Kaku Gothic ProN", "PingFang SC", "Apple SD Gothic Neo",
                              "Noto Sans CJK JP", "Noto Sans CJK SC", "Arial Unicode MS" }).withFallbackEnabled (true);
}
juce::Font bebas (float h)              { return juce::Font (withCJK (juce::FontOptions (typeface (0)).withHeight (h))); }
juce::Font courier (float h, bool bold) { return juce::Font (withCJK (juce::FontOptions (typeface (bold ? 2 : 1)).withHeight (h))); }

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
    if (hasSwitch)
    {
        t.removeFromRight (54);
        auto sw = switchRect().toFloat();
        g.setColour (switchOn ? col::aqua : col::bg2); g.fillRoundedRectangle (sw, 10.0f);
        g.setColour (switchOn ? col::aqua : col::line); g.drawRoundedRectangle (sw.reduced (0.5f), 10.0f, 1.0f);
        g.setColour (switchOn ? col::bg0 : col::dim); g.setFont (bebas (14.0f));
        g.drawText (switchOn ? "ON" : "OFF", sw.toNearestInt(), juce::Justification::centred);
    }
    g.setColour (col::cream.withAlpha (a)); g.setFont (bebas (18.0f));
    g.drawFittedText (name.isEmpty() ? juce::String ("CHOOSE A VOICE") : name.toUpperCase(), t.removeFromTop (t.getHeight() / 2 + 2), juce::Justification::centredLeft, 1);
    g.setColour (note.isNotEmpty() ? col::aqua.withAlpha (0.9f) : col::dim.withAlpha (a)); g.setFont (courier (11.5f));
    g.drawText (note.isNotEmpty() ? note : (desc.isEmpty() ? juce::String ("click to browse") : desc), t, juce::Justification::centredLeft, true);
}

//======================================================================================
void WaveView::setTake (Take::Ptr t)
{
    if (t == take) return;
    take = t;
    v0 = 0.0; v1 = 1.0;                                  // un take nuovo si vede intero
    rebuild();
    repaint();
}

void WaveView::setPlayhead (float p)
{
    if (std::abs (p - playhead) < 1.0e-5f) return;
    playhead = p;
    // zoomati: la vista segue la testina se esce dallo schermo
    if (p >= 0.0f && (v1 - v0) < 0.999 && dragging == 0 && ((double) p > v1 || (double) p < v0))
        setView ((double) p - 0.1 * (v1 - v0), (double) p + 0.9 * (v1 - v0));
    repaint();
}

void WaveView::setView (double a, double b)
{
    const double minSpan = take != nullptr && take->length() > 0 ? juce::jmin (1.0, 0.020 * take->sampleRate / take->length()) : 0.01;   // fino a 20 ms sullo schermo
    double span = juce::jlimit (minSpan, 1.0, b - a);
    a = juce::jlimit (0.0, 1.0 - span, a);
    v0 = a; v1 = a + span;
    rebuild();
    repaint();
}

void WaveView::zoomBy (float factor, float atX)
{
    const double at = posOfX (atX), span = (v1 - v0) / (double) factor;
    const double frac = (double) atX / juce::jmax (1, getWidth());
    setView (at - frac * span, at - frac * span + span);
}

void WaveView::zoomFit() { setView (0.0, 1.0); }

void WaveView::rebuild()
{
    const int w = juce::jmax (1, getWidth());
    lo.assign ((size_t) w, 0.0f); hi.assign ((size_t) w, 0.0f);
    if (take == nullptr || take->length() < 2) return;
    const int n = take->length();
    auto* d = take->audio.getReadPointer (0);
    const double a0 = v0 * n, span = (v1 - v0) * n;
    for (int x = 0; x < w; ++x)
    {
        const int a = (int) (a0 + span * x / w), b = juce::jmax (a + 1, (int) (a0 + span * (x + 1) / w));
        float mn = 0, mx = 0;
        for (int i = juce::jmax (0, a); i < b && i < n; ++i) { mn = juce::jmin (mn, d[i]); mx = juce::jmax (mx, d[i]); }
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

juce::Rectangle<int> WaveView::buttonRect (int i) const
{
    const int x0 = getWidth() - 6 - (20 + 3 + 20 + 3 + 30);
    static const int xs[] = { 0, 23, 46 }, ws[] = { 20, 20, 30 };
    return { x0 + xs[juce::jlimit (0, 2, i)], 4, ws[juce::jlimit (0, 2, i)], 15 };
}

int WaveView::buttonAt (juce::Point<int> p) const
{
    if (take == nullptr) return -1;
    for (int i = 0; i < 3; ++i) if (buttonRect (i).expanded (2).contains (p)) return i;
    return -1;
}

int WaveView::cutAt (float x, float y) const
{
    // i tagli si prendono nella fascia bassa (dove ci sono i nomi delle parole) o con lo zoom in qualunque punto
    if (take == nullptr) return -1;
    const bool zoomed = (v1 - v0) < 0.6;
    if (! zoomed && y < getHeight() * 0.62f) return -1;
    const int n = take->length();
    int best = -1; float bd = 6.0f;
    for (int i = 0; i < (int) take->words.size(); ++i)
    {
        const auto& w = take->words[(size_t) i];
        const float xs = xOfPos ((double) w.start / n), xe = xOfPos ((double) w.end / n);
        if (std::abs (x - xs) < bd) { bd = std::abs (x - xs); best = i * 2; }
        const bool gapAfter = i + 1 >= (int) take->words.size() || take->words[(size_t) (i + 1)].start - w.end > (int) (0.010 * take->sampleRate);
        if (gapAfter && std::abs (x - xe) < bd) { bd = std::abs (x - xe); best = i * 2 + 1; }
    }
    return best;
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

    g.saveState();
    g.reduceClipRegion (getLocalBounds().reduced (1));
    const int n = take->length();
    const int mode = (int) proc.getParam (id::mode);
    const float mid = (float) h * 0.46f, amp = (float) h * 0.40f;
    auto xOf = [&] (int sample) { return xOfPos ((double) sample / (double) n); };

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
        const double p = posOfX ((float) x);
        const bool inside = mode > modeOneShot || (p >= s0 && p <= s1);
        g.setColour (inside ? col::amber : col::amber.withAlpha (0.25f));
        const float y0 = mid - hi[(size_t) x] * amp, y1 = mid - lo[(size_t) x] * amp;
        g.fillRect ((float) x, y0, 1.0f, juce::jmax (1.0f, y1 - y0));
    }

    // i tagli delle parole: segni in basso (più visibili sotto il mouse o mentre si trascinano)
    for (int i = 0; i < (int) take->words.size(); ++i)
    {
        const auto& wd = take->words[(size_t) i];
        for (int e = 0; e < 2; ++e)
        {
            if (e == 1 && ! (i + 1 >= (int) take->words.size() || take->words[(size_t) (i + 1)].start - wd.end > (int) (0.010 * take->sampleRate))) continue;
            const float x = xOf (e == 0 ? wd.start : wd.end);
            if (x < -2.0f || x > (float) w + 2.0f) continue;
            const bool hot = hoverCut == i * 2 + e || (dragging == 3 && dragCut == i * 2 + e);
            g.setColour (hot ? col::cream : col::cream.withAlpha (0.28f));
            if (hot) g.fillRect (x - 0.75f, 2.0f, 1.5f, (float) h - 4.0f);
            else     g.fillRect (x - 0.5f, (float) h - 18.0f, 1.0f, 16.0f);
        }
    }

    // WORD: la parola scelta ha una cornice; le parole con una velocità loro hanno una riga sotto (arancio = più lenta,
    // acqua = più svelta) e la percentuale accanto al nome
    const int picked = proc.selWord.load();
    for (int i = 0; i < (int) take->words.size(); ++i)
    {
        const auto& wd = take->words[(size_t) i];
        const float xa = xOf (wd.start), xb = xOf (wd.end);
        if (xb < 0.0f || xa > (float) w) continue;
        const float sp = proc.wordSpeedOf (i);
        if (ttm::speed::on (sp))
        {
            g.setColour ((sp < 1.0f ? col::orange : col::aqua).withAlpha (0.9f));
            g.fillRect (xa + 1.0f, (float) h - 3.0f, juce::jmax (2.0f, xb - xa - 2.0f), 2.0f);
        }
        if (i == picked)
        {
            g.setColour (col::cream.withAlpha (0.10f)); g.fillRect (xa, 2.0f, xb - xa, (float) h - 4.0f);
            g.setColour (col::cream); g.drawRect (juce::Rectangle<float> (xa, 2.0f, xb - xa, (float) h - 4.0f), 1.5f);
        }
    }

    // parole scritte sotto
    g.setFont (courier (11.0f));
    float lastRight = -100.0f;
    for (size_t i = 0; i < take->words.size(); ++i)
    {
        const auto& wd = take->words[i];
        const float x0 = xOf (wd.start);
        if (xOf (wd.end) < 0.0f || x0 > (float) w) continue;
        const float sp = proc.wordSpeedOf ((int) i);
        const juce::String label = ttm::speed::on (sp) ? wd.text + " " + juce::String (juce::roundToInt (sp * 100.0f)) + "%" : wd.text;
        const float tw = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 4.0f;
        if (x0 < lastRight + 2.0f && x0 > 0.0f && (int) i != picked) continue;
        const float xl = juce::jmax (x0, 0.0f);
        g.setColour (((int) i == cur || (int) i == picked) ? col::cream : (ttm::speed::on (sp) ? col::amber : col::dim));
        if ((int) i == picked) { g.setColour (col::bg0.withAlpha (0.85f)); g.fillRect (xl + 1.0f, (float) h - 15.0f, tw, 12.0f); g.setColour (col::cream); }
        g.drawText (label, juce::Rectangle<float> (xl + 2.0f, (float) h - 15.0f, tw, 13.0f), juce::Justification::centredLeft, false);
        lastRight = xl + tw;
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

    // SING: le sillabe (dove attacca ogni vocale) e la linea dell'intonazione
    const bool bySyll = (mode == modeSlice || mode == modeFlow) && (int) proc.getParam (id::unit) == 2 && take->pitch != nullptr && take->pitch->syllCount.load() > 0;
    const bool singShown = take->pitch != nullptr
                           && (proc.getParam (id::stretch) > 0.5f || proc.getParam (id::tune) > 0.5f || proc.getParam (id::melodyOn) > 0.5f || bySyll);
    if (singShown)
    {
        const auto& pm = *take->pitch;
        const int ns = pm.syllCount.load();
        g.setColour (col::aqua.withAlpha (bySyll ? 0.9f : 0.55f));
        for (int i = 0; i < ns; ++i)
        {
            const float xa = xOf (pm.sylls[(size_t) i].anchor);
            if (xa < -2.0f || xa > (float) w + 2.0f) continue;
            g.fillRect (xa - 0.5f, (float) h - 24.0f, 1.0f, 6.0f);
            g.fillEllipse (xa - 2.0f, (float) h - 27.0f, 4.0f, 4.0f);
        }
        if ((proc.getParam (id::tune) > 0.5f || proc.getParam (id::melodyOn) > 0.5f) && ! pm.f0.empty() && pm.hop > 0)
        {
            // un punto ogni due pixel: la nota della voce, più alta = più in alto (due ottave attorno al suo registro)
            const float centre = pm.medianMidi;
            juce::Path line; bool pen = false;
            for (int x = 0; x < w; x += 2)
            {
                const int smp = (int) (posOfX ((float) x) * (double) n);
                const int fi = smp / pm.hop;
                const float hz = fi >= 0 && fi < (int) pm.f0.size() ? pm.f0[(size_t) fi] : 0.0f;
                if (hz <= 0.0f) { pen = false; continue; }
                const float y = juce::jlimit (12.0f, (float) h - 30.0f, mid - (scale::midiOf (hz) - centre) / 12.0f * amp * 0.9f);
                if (pen) line.lineTo ((float) x, y); else line.startNewSubPath ((float) x, y);
                pen = true;
            }
            g.setColour (col::aqua.withAlpha (0.85f));
            g.strokePath (line, juce::PathStrokeType (1.4f));
        }
    }

    // in SLICE: il tasto di ogni fetta
    if (mode == modeSlice)
    {
        g.setFont (bebas (11.0f)); g.setColour (col::aqua);
        float lastX = -100.0f;
        const int count = bySyll ? take->pitch->syllCount.load() : byPhrase ? (int) take->phrases.size() : (int) take->words.size();
        for (int i = 0; i < count && i < 92; ++i)
        {
            const float x0 = xOf (bySyll ? take->pitch->sylls[(size_t) i].start : byPhrase ? take->phrases[(size_t) i].start : take->words[(size_t) i].start);
            const int note = Engine::baseNote + i;
            const auto name = juce::MidiMessage::getMidiNoteName (note, true, note % 12 == 0, 3);
            const float need = note % 12 == 0 ? 18.0f : 15.0f;
            if (x0 < lastX + need || x0 > (float) w) continue;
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
            const float x = juce::jlimit (1.0f, (float) w - 2.0f, xOfPos (p));
            if (xOfPos (p) < -4.0f || xOfPos (p) > (float) w + 4.0f) continue;
            g.fillRect (x - 0.75f, 2.0f, 1.5f, (float) h - 4.0f);
            g.fillRoundedRectangle (x - 4.0f, 2.0f, 8.0f, 10.0f, 2.0f);
        }
    }

    // testina
    if (playhead >= 0.0f)
    {
        g.setColour (col::cream);
        g.fillRect (xOfPos (playhead) - 0.75f, 2.0f, 1.5f, (float) h - 4.0f);
        if (cur >= 0)
        {
            g.setFont (bebas (26.0f)); g.setColour (col::cream);
            g.drawText (take->words[(size_t) cur].text.toUpperCase(), 10, 14, w - 120, 28, juce::Justification::topLeft, true);
        }
    }

    // zoom: barra che mostra la parte visibile + pulsanti
    const bool zoomed = (v1 - v0) < 0.999;
    if (zoomed)
    {
        g.setColour (col::bg0.withAlpha (0.85f)); g.fillRect (0.0f, (float) h - 4.0f, (float) w, 4.0f);
        g.setColour (col::aqua.withAlpha (0.8f));
        g.fillRoundedRectangle ((float) (v0 * w), (float) h - 4.0f, juce::jmax (6.0f, (float) ((v1 - v0) * w)), 3.0f, 1.5f);
    }
    for (int i = 0; i < 3; ++i)
    {
        auto br = buttonRect (i).toFloat();
        const bool on = hoverBtn == i;
        g.setColour ((on ? col::bg2 : col::bg0).withAlpha (0.92f)); g.fillRoundedRectangle (br, 3.0f);
        g.setColour (on ? col::amber : col::line); g.drawRoundedRectangle (br.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (i == 2 && ! zoomed ? col::dim : col::cream); g.setFont (bebas (14.0f));
        g.drawText (i == 0 ? "-" : (i == 1 ? "+" : "ALL"), br.toNearestInt(), juce::Justification::centred);
    }
    g.restoreState();
    g.setColour (col::line); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
}

void WaveView::mouseMove (const juce::MouseEvent& e)
{
    if (take == nullptr) return;
    const int mode = (int) proc.getParam (id::mode);
    const int btn = buttonAt (e.getPosition());
    const bool nearHandle = btn < 0 && mode <= modeOneShot
                            && (std::abs ((float) e.x - xOfPos (proc.getParam (id::start))) < 7.0f || std::abs ((float) e.x - xOfPos (proc.getParam (id::end))) < 7.0f);
    const int cut = (btn < 0 && ! nearHandle) ? cutAt ((float) e.x, (float) e.y) : -1;
    if (cut != hoverCut || btn != hoverBtn) { hoverCut = cut; hoverBtn = btn; repaint(); }
    setMouseCursor (btn >= 0 ? juce::MouseCursor::PointingHandCursor
                             : ((nearHandle || cut >= 0) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor));
}

void WaveView::mouseDown (const juce::MouseEvent& e)
{
    if (take == nullptr) return;
    const int mode = (int) proc.getParam (id::mode);
    dragging = 0; dragCut = -1;

    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.addItem (1, "Restore the automatic cuts", ! take->autoWords.empty());
        m.addItem (4, "Every word back to its own speed (WORD 100%)", take->rated || proc.selWord.load() >= 0);
        m.addItem (2, "Show the whole take", (v1 - v0) < 0.999);
        m.addSeparator();
        m.addItem (3, "Zoom: mouse wheel or pinch. Drag a cut (line at the bottom) to move it. Click a word to pick it for WORD.", false);
        juce::Component::SafePointer<WaveView> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition(), [safe] (int r)
        {
            if (safe == nullptr) return;
            if (r == 1) { safe->proc.restoreCuts(); safe->repaint(); }
            if (r == 2) safe->zoomFit();
            if (r == 4) { safe->proc.resetWordSpeeds(); safe->repaint(); }
        });
        return;
    }

    const int btn = buttonAt (e.getPosition());
    if (btn == 0) { zoomBy (0.5f, getWidth() * 0.5f); return; }
    if (btn == 1)
    {
        // con la testina o una parola accesa si zooma lì, altrimenti al centro
        float at = getWidth() * 0.5f;
        if (playhead >= 0.0f && xOfPos (playhead) >= 0.0f && xOfPos (playhead) <= getWidth()) at = xOfPos (playhead);
        zoomBy (2.0f, at); return;
    }
    if (btn == 2) { zoomFit(); return; }

    if (mode <= modeOneShot)
    {
        if (std::abs ((float) e.x - xOfPos (proc.getParam (id::start))) < 7.0f) { dragging = 1; return; }
        if (std::abs ((float) e.x - xOfPos (proc.getParam (id::end))) < 7.0f)   { dragging = 2; return; }
    }
    const int cut = cutAt ((float) e.x, (float) e.y);
    if (cut >= 0) { dragging = 3; dragCut = cut; return; }

    // trascinare con Alt (o con la barra in basso) scorre la vista
    if ((v1 - v0) < 0.999 && (e.mods.isAltDown() || e.y > getHeight() - 6)) { dragging = 4; dragViewStart = v0; return; }

    // clic su una parola (o frase): la fa sentire. La parola cliccata diventa anche quella scelta: è lei che gira WORD.
    const int s = (int) (posOfX ((float) e.x) * (double) take->length());
    int hitWord = -1;
    for (int i = 0; i < (int) take->words.size(); ++i)
        if (s >= take->words[(size_t) i].start && s < take->words[(size_t) i].end) { hitWord = i; break; }
    if (hitWord != proc.selWord.load())
    {
        proc.selectWord (hitWord);
        if (hitWord >= 0)
            proc.setStatus ("\"" + take->words[(size_t) hitWord].text + "\" picked (" + juce::String (juce::roundToInt (proc.wordSpeedOf (hitWord) * 100.0f))
                            + "%). Turn WORD to say it slower or faster; double-click WORD = as it was said.");
    }
    if ((mode == modeSlice || mode == modeFlow) && (int) proc.getParam (id::unit) == 1)
    {
        for (auto& p : take->phrases) if (s >= p.start && s < p.end) { proc.engine.auditionRegion (p.start, p.end); return; }
    }
    else if (hitWord >= 0)
    {
        const auto& wd = take->words[(size_t) hitWord];
        proc.engine.auditionRegion (wd.start, wd.end);
        return;
    }
    proc.engine.auditionRegion (s, take->length());
}

void WaveView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging == 0 || take == nullptr) return;
    const float p = (float) juce::jlimit (0.0, 1.0, posOfX ((float) e.x));
    if (dragging == 1) proc.setParam (id::start, juce::jmin (p, proc.getParam (id::end) - 0.002f));
    else if (dragging == 2) proc.setParam (id::end, juce::jmax (p, proc.getParam (id::start) + 0.002f));
    else if (dragging == 3)
        proc.moveCut (dragCut / 2, (dragCut & 1) != 0, (int) std::lround ((double) p * take->length()));
    else if (dragging == 4)
    {
        const double d = (double) e.getDistanceFromDragStartX() / juce::jmax (1, getWidth()) * (v1 - v0);
        setView (dragViewStart - d, dragViewStart - d + (v1 - v0));
    }
    repaint();
}

void WaveView::mouseUp (const juce::MouseEvent&)
{
    if (dragging == 3 && take != nullptr && dragCut >= 0)
    {
        // si fa sentire la parola appena ritagliata e si salva la mappa
        proc.saveTakeMap();
        const auto& w = take->words[(size_t) juce::jlimit (0, (int) take->words.size() - 1, dragCut / 2)];
        proc.engine.auditionRegion (w.start, w.end);
    }
    dragging = 0; dragCut = -1;
    repaint();
}

void WaveView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wd)
{
    if (take == nullptr) return;
    // rotella su/giù = zoom (dove c'è il mouse); trackpad a destra/sinistra (o Shift + rotella) = scorrere
    const float dx = wd.deltaX, dy = wd.deltaY;
    if (std::abs (dx) > std::abs (dy) || e.mods.isShiftDown())
    {
        const float d = std::abs (dx) > std::abs (dy) ? dx : dy;
        const double move = -(double) d * (wd.isReversed ? -1.0 : 1.0) * 0.5 * (v1 - v0);
        setView (v0 + move, v1 + move);
    }
    else if (std::abs (dy) > 1.0e-6f)
        zoomBy (std::exp (dy * (wd.isReversed ? -1.0f : 1.0f) * 1.6f), (float) e.x);
}

void WaveView::mouseMagnify (const juce::MouseEvent& e, float scale)
{
    if (take != nullptr && scale > 0.0f) zoomBy (scale, (float) e.x);
}

void WaveView::mouseDoubleClick (const juce::MouseEvent& e)
{
    // doppio clic su una parola: zoom su di lei (con un po' d'aria attorno); di nuovo: tutto il take
    if (take == nullptr || buttonAt (e.getPosition()) >= 0 || cutAt ((float) e.x, (float) e.y) >= 0) return;
    if ((v1 - v0) < 0.25) { zoomFit(); return; }
    const int s = (int) (posOfX ((float) e.x) * (double) take->length());
    for (auto& wd : take->words)
        if (s >= wd.start && s < wd.end)
        {
            const double n = take->length(), a = wd.start / n, b = wd.end / n, pad = juce::jmax (0.15 * (b - a), 0.06 * take->sampleRate / n);
            setView (a - pad, b + pad);
            return;
        }
}

//======================================================================================
void MelodyView::update()
{
    const int step = proc.getParam (id::melodyOn) > 0.5f ? proc.engine.flowStep.load() : -1;
    if (proc.melody.get() != shown || step != shownStep || proc.fit != shownFit) { shown = proc.melody.get(); shownStep = step; shownFit = proc.fit; repaint(); }
}

void MelodyView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::bg0); g.fillRoundedRectangle (r, 6.0f);
    const bool on = proc.getParam (id::melodyOn) > 0.5f;
    auto mel = proc.melody;
    if (mel == nullptr || mel->notes.empty())
    {
        g.setColour (dragOver ? col::aqua : col::dim); g.setFont (bebas (15.0f));
        g.drawText ("DROP YOUR HUMMED MELODY", 0, getHeight() / 2 - 20, getWidth(), 18, juce::Justification::centred);
        g.setFont (courier (10.5f));
        g.drawText ("an audio file, or click here", 0, getHeight() / 2 + 2, getWidth(), 14, juce::Justification::centred);
    }
    else
    {
        int lo = 127, hi = 0;
        for (auto& n : mel->notes) { lo = juce::jmin (lo, n.midi); hi = juce::jmax (hi, n.midi); }
        const float pad = 5.0f, w = r.getWidth() - 2 * pad, h = r.getHeight() - 2 * pad - 10.0f;
        const double len = juce::jmax (1.0, mel->lengthBeats);
        const int range = juce::jmax (4, hi - lo + 1);
        g.setColour (col::line.withAlpha (0.5f));
        for (double b = 0; b <= len + 0.001; b += 4.0) g.fillRect (pad + (float) (b / len) * w, pad, 1.0f, h);
        for (auto& n : mel->notes)
        {
            const float x = pad + (float) (n.beat / len) * w, nw = juce::jmax (2.0f, (float) (n.len / len) * w - 1.0f);
            const float y = pad + h - (float) (n.midi - lo + 1) / (float) range * h;
            g.setColour ((on ? col::aqua : col::dim).withAlpha (n.phraseStart ? 1.0f : 0.8f));
            g.fillRoundedRectangle (x, y, nw, juce::jmax (2.5f, h / (float) range - 1.0f), 1.5f);
        }
        g.setColour (dragOver ? col::aqua : col::dim); g.setFont (courier (10.0f));
        g.drawText (mel->describe(), getLocalBounds().reduced (5, 1).removeFromBottom (12), juce::Justification::centredLeft, true);
    }
    g.setColour (dragOver ? col::aqua : col::line); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, dragOver ? 1.5f : 1.0f);
}

void MelodyView::mouseUp (const juce::MouseEvent& e)
{
    if (! getLocalBounds().contains (e.getPosition())) return;
    juce::PopupMenu m;
    m.addItem (1, proc.melody != nullptr ? "Load another hummed melody..." : "Choose a hummed melody (audio file)...");
    m.addSeparator();
    m.addItem (3, "One note too many? Merge the shortest note", proc.melody != nullptr && proc.melody->notes.size() > 2);
    m.addItem (4, "Back to the notes as recognised", proc.melody != nullptr && ! proc.melody->recognised.empty());
    m.addSeparator();
    m.addItem (2, "Remove the melody", proc.melody != nullptr);
    juce::Component::SafePointer<MelodyView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 2) safe->proc.clearMelody();
        if (r == 3) safe->proc.simplifyMelody();
        if (r == 4) safe->proc.restoreMelody();
        if (r == 1)
        {
            safe->chooser = std::make_unique<juce::FileChooser> ("Choose the recording of your melody", juce::File(), "*.wav;*.aif;*.aiff;*.mp3;*.m4a;*.flac");
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
            {
                if (safe != nullptr && fc.getResult().existsAsFile()) safe->proc.importMelody (fc.getResult());
            });
        }
    });
}

//======================================================================================
void PatternView::update()
{
    const int p = (int) proc.getParam (id::pattern), s = proc.engine.flowStep.load();
    const auto steps = proc.effectiveSteps();
    if (p != shownPattern || s != shownStep || steps != shownSteps) { shownPattern = p; shownStep = s; shownSteps = steps; repaint(); }
}

void PatternView::layout (int len, int perBar, float& padX, float& top, float& rowH, float& cw) const
{
    const auto r = getLocalBounds().toFloat();
    const int bars = juce::jmax (1, len / juce::jmax (1, perBar));
    padX = 10.0f; top = 8.0f;
    rowH = (r.getHeight() - top * 2.0f - 13.0f) / (float) bars;
    cw = (r.getWidth() - padX * 2.0f) / (float) juce::jmax (1, perBar);
}

void PatternView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const int pi = (int) proc.getParam (id::pattern);
    const bool custom = pi == customPatternIndex();
    g.setColour (col::bg0); g.fillRoundedRectangle (r, 6.0f);
    g.setColour (custom ? col::aqua.withAlpha (0.75f) : col::line); g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    const auto& pat = pattern (pi);
    int perBar = pat.stepsPerBar; bool softened = false;
    const auto steps = proc.effectiveSteps (&perBar, &softened);          // quello che suona davvero: tabella, CUSTOM, chiusura piana
    const juce::String base = custom ? proc.customSteps : juce::String (pat.steps);
    const int len = steps.length();
    float padX, top, rowH, cw; layout (len, perBar, padX, top, rowH, cw);
    const int group = perBar % 3 == 0 ? 3 : 4;

    for (int i = 0; i < len; ++i)
    {
        const int bar = i / perBar, k = i % perBar;
        const float cx = padX + cw * ((float) k + 0.5f), cy = top + rowH * ((float) bar + 0.5f);
        const auto ch = steps[i];
        const bool here = (i == shownStep);
        const bool added = softened && i < base.length() && base[i] == '.' && ch != '.';      // il colpo debole della chiusura piana
        float rad = ch == 'X' ? juce::jmin (cw, rowH) * 0.36f : (ch == 'x' ? juce::jmin (cw, rowH) * 0.27f : 1.8f);
        rad = juce::jmin (rad, 9.0f);
        juce::Colour c = ch == 'X' ? col::orange : (ch == 'x' ? col::amber : col::line.brighter (0.25f));
        if (added) c = col::aqua;
        if (pat.natural) { c = col::aqua.withAlpha (k % group == 0 ? 0.9f : 0.45f); rad = juce::jmin (juce::jmin (cw, rowH) * 0.22f, 6.0f); }
        if (custom && ch == '.')
        {
            // i passi vuoti di CUSTOM: un anellino, si vede che si possono cliccare
            const float rr = juce::jmin (juce::jmin (cw, rowH) * 0.20f, 4.0f);
            g.setColour (col::line.brighter (k % group == 0 ? 0.7f : 0.3f));
            g.drawEllipse (cx - rr, cy - rr, rr * 2.0f, rr * 2.0f, 1.0f);
            if (here) { g.setColour (col::cream.withAlpha (0.5f)); g.fillEllipse (cx - rr, cy - rr, rr * 2.0f, rr * 2.0f); }
        }
        else
        {
            if (here) { g.setColour (col::cream.withAlpha (0.25f)); g.fillEllipse (cx - rad - 4.0f, cy - rad - 4.0f, (rad + 4.0f) * 2.0f, (rad + 4.0f) * 2.0f); c = col::cream; }
            g.setColour (c); g.fillEllipse (cx - rad, cy - rad, rad * 2.0f, rad * 2.0f);
        }
        if (k % group == 0 && bar == 0)
        {
            g.setColour (col::dim.withAlpha (0.7f)); g.setFont (bebas (11.0f));
            g.drawText (juce::String (k / group + 1), juce::Rectangle<float> (cx - 8.0f, r.getBottom() - 15.0f, 16.0f, 12.0f), juce::Justification::centred, false);
        }
    }
}

void PatternView::clickStep (int index)
{
    const auto s = proc.customSteps;
    if (index < 0 || index >= s.length()) return;
    const auto c = s[index];
    const auto t = s.replaceSection (index, 1, c == '.' ? "x" : (c == 'x' ? "X" : "."));
    if (! t.containsAnyOf ("Xx")) { proc.setStatus ("A pattern needs at least one hit."); return; }
    proc.setCustomSteps (t, false);
    proc.touch (TalkProcessor::cPattern);
    repaint();
}

void PatternView::testClick (int bar, int k) { clickStep (bar * 16 + k); }

void PatternView::mouseDown (const juce::MouseEvent& e)
{
    const int pi = (int) proc.getParam (id::pattern);
    const auto& pat = pattern (pi);
    const bool custom = pi == customPatternIndex();
    if (custom && ! e.mods.isPopupMenu())
    {
        const int len = proc.customSteps.length();
        float padX, top, rowH, cw; layout (len, 16, padX, top, rowH, cw);
        const int k = (int) std::floor (((float) e.x - padX) / cw), bar = (int) std::floor (((float) e.y - top) / rowH);
        if (k >= 0 && k < 16 && bar >= 0 && bar * 16 + k < len) { clickStep (bar * 16 + k); return; }
    }
    juce::PopupMenu m;
    const bool canCopy = ! custom && ! pat.natural && pat.stepsPerBar == 16;
    m.addItem (1, "Draw your own: start from a copy of " + juce::String (pat.name), canCopy);
    m.addItem (2, custom ? "CUSTOM: start again from an empty bar" : "Draw your own: start from an empty bar");
    m.addSeparator();
    m.addItem (3, "CUSTOM: one bar", custom && proc.customSteps.length() > 16);
    m.addItem (4, "CUSTOM: two bars", custom && proc.customSteps.length() <= 16);
    m.addSeparator();
    m.addItem (5, "Ask Claude for a pattern that fits this track (AI must be on)");
    juce::Component::SafePointer<PatternView> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe, pi] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& p = safe->proc;
        static const char* const how = " Click the dots: one click = a hit, another = a strong hit, another = off.";
        if (r == 1) { p.setCustomSteps (pattern (pi).steps, true); p.setStatus (juce::String ("CUSTOM: a copy of ") + pattern (pi).name + "." + how); }
        if (r == 2) { p.setCustomSteps ("X...............", true); p.setStatus (juce::String ("CUSTOM: one hit on the one, the rest is yours.") + how); }
        if (r == 3) { p.setCustomSteps (p.customSteps.substring (0, 16), true); p.setStatus ("CUSTOM: one bar."); }
        if (r == 4) { p.setCustomSteps (p.customSteps.substring (0, 16) + p.customSteps.substring (0, 16), true); p.setStatus ("CUSTOM: two bars (the second starts as a copy of the first)."); }
        if (r == 5) p.askPattern();
        if (r >= 1 && r <= 4) p.touch (TalkProcessor::cPattern);
        safe->repaint();
    });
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
void VoiceBrowser::rebuildRows()
{
    // in cima le voci adatte allo stile scelto, nella lingua del testo; sotto tutti i tipi, come sempre
    auto& rows = typeModel.rows;
    rows.clear();
    styleRows = 0;
    const int prof = proc.activeProfile();
    if (prof >= 0)
    {
        const auto fit = proc.styleVoices();
        if (! fit.empty())
        {
            TypeModel::Row head; head.header = true; head.forStyle = true;
            head.label = juce::String ("FOR ") + ttm::styles::get (prof).name;
            rows.push_back (head);
            for (auto& v : fit)
            {
                TypeModel::Row r; r.forStyle = true;
                r.label = v.label; r.query = v.query; r.gender = v.gender; r.age = v.age; r.lang = v.lang; r.fallback = v.fallback;
                rows.push_back (r);
            }
            styleRows = (int) rows.size();
        }
    }
    int n; auto* t = voiceTypeTable (n);
    for (int i = 0; i < n; ++i)
    {
        if (t[i].group != nullptr) { TypeModel::Row head; head.header = true; head.label = t[i].group; rows.push_back (head); }
        TypeModel::Row r;
        r.label = t[i].name; r.query = t[i].query; r.gender = t[i].gender; r.age = t[i].age; r.lang = t[i].lang; r.fallback = t[i].fallback;
        rows.push_back (r);
    }
    rowsProfile = prof; rowsLanguage = proc.script.language;
    activeType = -1;
    typeList.updateContent();
    typeList.repaint();
}

void VoiceBrowser::TypeModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    if (! juce::isPositiveAndBelow (row, (int) rows.size())) return;
    const auto& r = rows[(size_t) row];
    if (r.header)
    {
        g.setColour (r.forStyle ? col::aqua : col::orange); g.setFont (bebas (13.0f));
        g.drawText (r.label, 4, 0, w - 8, h - 2, juce::Justification::bottomLeft);
        g.setColour (r.forStyle ? col::aqua.withAlpha (0.6f) : col::line); g.fillRect (4, h - 1, w - 12, 1);
        return;
    }
    const bool on = row == owner.activeType;
    if (on) { g.setColour (r.forStyle ? col::aqua : col::amber); g.fillRoundedRectangle (2.0f, 1.0f, (float) w - 8.0f, (float) h - 2.0f, 4.0f); }
    g.setColour (on ? col::bg0 : col::cream); g.setFont (bebas (16.0f));
    g.drawText (r.label, 10, 0, w - 18, h, juce::Justification::centredLeft, true);
}

void VoiceBrowser::TypeModel::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (juce::isPositiveAndBelow (row, (int) rows.size()) && ! rows[(size_t) row].header) owner.pickRow (row);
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

void VoiceBrowser::pickRow (int row)
{
    if (! juce::isPositiveAndBelow (row, (int) typeModel.rows.size()) || typeModel.rows[(size_t) row].header) return;
    const auto vt = typeModel.rows[(size_t) row];
    searchEd.setText (vt.query, false);                     // (cambiare il testo a mano spegne la riga scelta: qui no)
    gender = vt.gender == "male" ? 1 : (vt.gender == "female" ? 2 : 0);
    age = vt.age == "young" ? 1 : (vt.age == "middle_aged" ? 2 : (vt.age == "old" ? 3 : 0));
    englishBtn.setToggleState (vt.lang == "en", juce::dontSendNotification);
    activeType = row; activeLang = vt.lang; activeFallback = vt.fallback;
    typeList.repaint();
    search (0);
}

void VoiceBrowser::openForStyle (bool forB)
{
    open (forB);
    library = true;
    resized();
    // la prima voce adatta allo stile parte subito: si vedono voci vere, da ascoltare e da scegliere
    if (styleRows > 1) { pickRow (1); typeList.scrollToEnsureRowIsOnscreen (0); }
    else if (proc.libraryResults.empty()) search (0);
    sync();
}

const std::vector<VoiceInfo>& VoiceBrowser::current() const { return library ? proc.libraryResults : proc.myVoices; }

void VoiceBrowser::open (bool forB)
{
    targetB = forB;
    if (proc.myVoices.empty() && proc.elevenKey.isNotEmpty()) proc.refreshVoices();
    rebuildRows();
    sync();
    setVisible (true);
    toFront (true);
}

void VoiceBrowser::sync()
{
    // lo stile o la lingua sono cambiati mentre il pannello è aperto: le voci "per lo stile" si rifanno
    if (rowsProfile != proc.activeProfile() || rowsLanguage != proc.script.language)
    {
        rebuildRows();
        if (library && styleRows > 1 && isVisible()) pickRow (1);          // e la prima voce adatta riparte da sola
    }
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
    if (activeType >= 0) { lang = activeLang; fallback = activeFallback; }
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
    if (library && styleRows > 0 && proc.activeProfile() >= 0)
        hint = juce::String (ttm::styles::get (proc.activeProfile()).voiceTip) + " The first group on the left is made for this style. PLAY = listen, USE = pick it.";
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
    if (targetB) proc.script.duo = true;                  // scegliere una voce B la accende
    proc.setStatus (juce::String ("Voice ") + (targetB ? "B" : "A") + ": " + v[(size_t) row].name);
    list.repaint();
}

//======================================================================================
juce::String& TrackPanel::target() const { return kind == 1 ? proc.myWords : proc.script.brief; }

TrackPanel::TrackPanel (TalkProcessor& p, int k) : proc (p), kind (k)
{
    ed.setMultiLine (true); ed.setReturnKeyStartsNewLine (true); ed.setScrollbarsShown (true);
    ed.setFont (courier (14.0f));
    if (kind == 1)
        ed.setTextToShowWhenEmpty ("One per line: a word, a name, a place, something you say. For example: Piazza Tasso / the 23 bus / my grandmother's radio", col::dim);
    else
        ed.setTextToShowWhenEmpty ("Example: deep house, late night. It is about coming home at dawn after the club, tired and happy. "
                                   "A woman, low and close to the microphone. Images: wet streets, the first tram, keys in the door. "
                                   "One short hook that can repeat. Nothing about dancing or DJs.", col::dim);
    ed.onTextChange = [this] { target() = ed.getText(); proc.changed(); repaint(); };
    addAndMakeVisible (ed);
    closeBtn.onClick = [this]
    {
        target() = ed.getText();
        if (kind == 1) proc.saveSettings();               // il quaderno vive fuori dal progetto: si salva sul computer
        proc.changed();
        if (onClose) onClose();
    };
    clearBtn.onClick = [this] { ed.setText ({}, true); };
    addAndMakeVisible (closeBtn); addAndMakeVisible (clearBtn);
}

void TrackPanel::open()
{
    if (ed.getText() != target()) ed.setText (target(), false);
    setVisible (true);
    toFront (true);
    ed.grabKeyboardFocus();
}

void TrackPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.55f)); g.fillRoundedRectangle (r.translated (0, 4), 10.0f);
    g.setColour (col::bg1); g.fillRoundedRectangle (r, 10.0f);
    g.setColour (col::aqua); g.drawRoundedRectangle (r.reduced (0.75f), 10.0f, 1.5f);
    g.setFont (bebas (26.0f)); g.setColour (col::cream);
    g.drawText (kind == 1 ? "MY WORDS" : "THE TRACK", 18, 10, 300, 30, juce::Justification::centredLeft);
    g.setFont (courier (12.0f)); g.setColour (col::dim);
    const int y = getHeight() - 96;
    if (kind == 1)
    {
        g.drawFittedText ("Your notebook: words, names, places and ways of saying things that are yours, one per line, in any language. "
                          "The writer drops a few of them into the texts, so they sound like you and not like anybody.",
                          18, 46, getWidth() - 36, 46, juce::Justification::topLeft, 3);
        g.setFont (bebas (15.0f)); g.setColour (col::aqua);
        g.drawText ("HOW THEY ARE USED", 18, y, 300, 18, juce::Justification::centredLeft);
        g.setFont (courier (12.0f)); g.setColour (col::cream);
        g.drawFittedText ("AI on: Claude takes two or three that fit the track and the style, never all of them.\n"
                          "AI off: now and then a whole line of yours (two words or more) takes the place of a line of the text.\n"
                          "Saved on this computer for every project (not inside the Live set).",
                          18, y + 20, getWidth() - 36, 62, juce::Justification::topLeft, 4);
        return;
    }
    g.drawFittedText ("Tell Claude about the track you are working on, in your own words (Italian is fine): what it is about, the mood, who is speaking, "
                      "images or words you want, what to avoid. You can also ask for things (a subject, words to use, a point of view). It stays in your "
                      "Live set and Claude uses it every time you press WRITE with AI lit.",
                      18, 46, getWidth() - 36, 46, juce::Justification::topLeft, 3);

    // quello che il plugin sa già e passa da solo
    g.setFont (bebas (15.0f)); g.setColour (col::aqua);
    g.drawText ("TALKTOME ADDS BY ITSELF", 18, y, 300, 18, juce::Justification::centredLeft);
    juce::String info;
    info << "tempo " << juce::String (proc.getHostBpm(), 1) << " BPM   language " << Writer::languageNames()[proc.script.language];
    if (const int prof = proc.activeProfile(); prof >= 0) info << "   style " << styles::get (prof).code << " " << styles::get (prof).name;
    else info << "   form " << Writer::styleNames()[proc.script.style];
    info << "   tone " << Writer::moodNames()[proc.script.mood];
    const bool melOn = proc.melody != nullptr && proc.getParam (id::melodyOn) > 0.5f;
    const bool sung = melOn || proc.getParam (id::tune) > 0.5f || proc.getParam (id::stretch) > 0.5f || proc.script.chant;
    const bool rapStyle = proc.activeProfile() >= 0 && juce::String (styles::get (proc.activeProfile()).family) == "RAP";
    if (rapStyle && ! melOn)
        info << "\nwritten as a rap verse: one line a bar" << (proc.meterIsRange() ? ", " + proc.meterHint().replace (" (a bar at this tempo)", " syllables a bar at this tempo") : juce::String());
    else if (melOn)  info << "\nwritten to be sung on your melody: one line per phrase" << (proc.script.meter ? ", syllables per line " + proc.meterHint() : juce::String (" (switch METER on to count the syllables)"));
    else if (sung)   info << "\nwritten to be sung (SING is on)" << (proc.script.meter ? ", syllables per line " + proc.meterHint() : juce::String());
    else             info << "\nwritten to be spoken. Switch on STRETCH, TUNE or MELODY in the SING strip and Claude writes for singing.";
    g.setFont (courier (12.0f)); g.setColour (col::cream);
    g.drawFittedText (info, 18, y + 20, getWidth() - 36 - 200, 34, juce::Justification::topLeft, 2);

    juce::String warn;
    if (proc.aiKey.isEmpty())        warn = "No Anthropic key yet: these notes need the AI writer. Open SETUP, 3 AI WRITER.";
    else if (! proc.script.useAi)    warn = "AI is off: light the AI button next to WRITE, or these notes are not used.";
    if (warn.isNotEmpty()) { g.setColour (col::amber); g.drawFittedText (warn, 18, y + 58, getWidth() - 36 - 200, 30, juce::Justification::topLeft, 2); }
}

void TrackPanel::resized()
{
    closeBtn.setBounds (getWidth() - 98, 12, 80, 26);
    clearBtn.setBounds (getWidth() - 98 - 88, 12, 80, 26);
    ed.setBounds (18, 96, getWidth() - 36, getHeight() - 96 - 106);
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

    // quello che si scrive nei campi viene salvato anche senza premere un pulsante: con Invio, uscendo dal campo, chiudendo
    for (auto* e : { &keyEd, &aiKeyEd, &aiModelEd })
    {
        e->onReturnKey = [this] { commit(); };
        e->onFocusLost = [this] { commit(); };
    }
    aiModelEd.setTooltip ("The Claude model that writes. Leave claude-sonnet-5-5 unless you know you want another one.");
    saveBtn.getProperties().set ("kind", "primary");
    saveBtn.onClick = [this]
    {
        commit();
        if (proc.aiKey.isNotEmpty()) proc.checkAi (false);              // una chiave AI nuova viene provata subito
        if (proc.elevenKey.isEmpty()) { proc.setStatus ("Paste the ElevenLabs key first.", true); return; }
        proc.setStatus ("Checking the key...");
        proc.refreshAccount();
        proc.refreshVoices();
    };
    aiTestBtn.getProperties().set ("kind", "primary");
    aiTestBtn.setTooltip ("Saves the Anthropic key and tries it with one tiny request (a fraction of a cent).");
    aiTestBtn.onClick = [this]
    {
        commit();
        if (proc.aiKey.isEmpty()) { proc.setStatus ("Paste the Anthropic key in the field on the left first.", true); return; }
        proc.setStatus ("Checking the AI writer...");
        proc.checkAi (true);
    };
    addAndMakeVisible (aiTestBtn);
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
    // COPY LOG copia il rapporto intero: versione, impostazioni, il copione, le stesure dello scrittore, il take, il registro
    copyBtn.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (proc.report()); proc.setStatus ("Report copied: settings, script, the writer's drafts and the log. Paste it wherever you need it. Your keys are not in it."); };
    closeBtn.onClick = [this] { commit(); if (onClose) onClose(); };
    for (auto* b : { &saveBtn, &folderBtn, &showBtn, &copyBtn, &closeBtn }) addAndMakeVisible (*b);
}

void SetupPanel::commit()
{
    const auto k = keyEd.getText().trim(), a = aiKeyEd.getText().trim();
    const auto m = aiModelEd.getText().trim().isEmpty() ? juce::String ("claude-sonnet-5-5") : aiModelEd.getText().trim();
    if (k == proc.elevenKey && a == proc.aiKey && m == proc.aiModel) return;
    const bool aiChanged = a != proc.aiKey || m != proc.aiModel;
    proc.elevenKey = k; proc.aiKey = a; proc.aiModel = m;
    proc.saveSettings();
    if (aiChanged) proc.aiSettingsChanged();
    repaint();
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
    {
        juce::String ai = "Without a key, WRITE uses the built-in writer. To let Claude write: paste an Anthropic API key in the field above (Claude Console, platform.claude.com > API keys) and press SAVE & TEST AI.";
        juce::Colour aiCol = col::dim;
        if (proc.aiChecking)                                          { ai = "Checking the AI writer with one tiny request..."; aiCol = col::amber; }
        else if (proc.aiKey.isNotEmpty() && proc.aiOk)                { ai = "AI writer connected (" + proc.aiModel + "). In the main window light AI next to WRITE: Claude writes the texts. The TRACK button is where you tell it about your track."; aiCol = col::green; }
        else if (proc.aiKey.isNotEmpty() && proc.aiCheck.isNotEmpty()) { ai = "Not connected: " + proc.aiCheck; aiCol = col::red; }
        else if (proc.aiKey.isNotEmpty())                             { ai = "Key saved, not tried yet. Press SAVE & TEST AI (the test costs a fraction of a cent)."; aiCol = col::amber; }
        note (ai, 288, 44, aiCol);
    }

    label ("4  TAKES FOLDER", 338);
    note (proc.getTakesFolder().getFullPathName(), 360, 30, col::cream);

    label ("LOG (COPY LOG copies everything for Claude: settings, script, drafts, log. Never your keys)", 424);
}

void SetupPanel::resized()
{
    const int w = getWidth();
    closeBtn.setBounds (w - 98, 12, 80, 26);
    keyEd.setBounds (18, 72, w - 36 - 150, 28);
    saveBtn.setBounds (w - 18 - 140, 72, 140, 28);
    modelSeg.setBounds (18, 168, 420, 24);
    aiTestBtn.setBounds (w - 18 - 150, 254, 150, 28);
    aiModelEd.setBounds (w - 18 - 150 - 8 - 190, 254, 190, 28);
    aiKeyEd.setBounds (18, 254, w - 36 - 150 - 8 - 190 - 8, 28);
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
    constexpr int W = 1060, H = 848;
    const juce::Rectangle<int> rStyle  { 10, 80, 1040, 36 };      // 0.5.0: la fascia degli stili, sotto la riga di stato
    const juce::Rectangle<int> rSay    { 10, 122, 280, 262 };
    const juce::Rectangle<int> rScript { 296, 122, 464, 262 };
    const juce::Rectangle<int> rVoice  { 766, 122, 284, 262 };
    const juce::Rectangle<int> rTakes  { 10, 390, 236, 166 };
    const juce::Rectangle<int> rWave   { 252, 390, 562, 166 };
    const juce::Rectangle<int> rPlay   { 820, 390, 230, 166 };     // più largo dalla 0.6.3: ci stanno quattro manopole vere (PITCH, SPEED, WORD, RELEASE)
    const juce::Rectangle<int> rFlow   { 10, 562, 1040, 84 };
    const juce::Rectangle<int> rSing   { 10, 652, 1040, 96 };
    const juce::Rectangle<int> rChar   { 10, 754, 1040, 86 };
    constexpr int melodyDropX = 600;                              // sulla fascia SING, da qui a destra un file trascinato è una melodia
}

TalkEditor::TalkEditor (TalkProcessor& p)
    : juce::AudioProcessorEditor (p), proc (p),
      intensity ("INTENSITY", col::orange, 0.0, 1.0, 0.5),
      wave (p), dragHandle (p),
      pitchKnob (p, id::pitch, "PITCH", col::aqua, [] (double v) { return (v > 0 ? "+" : "") + juce::String ((int) std::lround (v)) + " st"; }),
      releaseKnob (p, id::release, "RELEASE", col::aqua, [] (double v) { return juce::String ((int) std::lround (v)) + " ms"; }),
      speedKnob (p, id::speed, "SPEED", col::orange, [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; }),
      wordKnob (p, id::wordSpeed, "WORD", col::amber, [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; }),
      patView (p),
      swingKnob (p, id::swing, "SWING", col::amber),
      gateKnob (p, id::gate, "GATE", col::amber, [] (double v) { return v >= 1.95 ? juce::String ("FULL") : pct (v); }),
      accentKnob (p, id::accent, "ACCENT", col::amber),
      fluidKnob (p, id::fluid, "FLUID", col::aqua),
      feelKnob (p, id::feel, "FEEL", col::orange, [] (double v) { return v < 0.5 ? juce::String ("ON IT") : juce::String ((int) std::lround (v)) + " ms"; }),
      humanKnob (p, id::human, "HUMAN", col::orange),
      lockKnob (p, id::tuneLock, "LOCK", col::aqua),
      formantKnob (p, id::formant, "TIMBRE", col::orange, [] (double v) { return (v > 0.05 ? "+" : "") + juce::String (v, 1) + " st"; }),
      harmKnob (p, id::harmLevel, "VOICES", col::aqua),
      melodyView (p),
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
      browser (p), setup (p), track (p, 0), words (p, 1)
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
    setupBtn.onClick = [this] { browser.setVisible (false); track.setVisible (false); words.setVisible (false); setup.open(); };
    addAndMakeVisible (setupBtn);

    //---- STYLE: i profili dell'Atlante delle voci
    styleStep.items = ttm::styles::menuNames();
    styleStep.fontHeight = 17.0f;
    styleStep.getIndex = [this] { return proc.styleProfile; };
    styleStep.setIndex = [this] (int i) { proc.setStyle (i); };
    addAndMakeVisible (styleStep);
    undoBtn.setTooltip ("UNDO: every control goes back to how it was before the style changed it.");
    undoBtn.onClick = [this] { proc.undoStyle(); };
    keepBtn.setClickingTogglesState (true);
    keepBtn.getProperties().set ("kind", "aqua");
    keepBtn.setTooltip ("KEEP MINE: when it is lit, a style leaves alone the controls you have changed by hand.");
    keepBtn.onClick = [this] { proc.setKeepMine (keepBtn.getToggleState()); };
    wordsBtn.getProperties().set ("kind", "aqua");
    wordsBtn.setTooltip ("MY WORDS: your notebook of words, names and places. The writer puts a few of them in the texts.");
    wordsBtn.onClick = [this] { browser.setVisible (false); setup.setVisible (false); track.setVisible (false); words.open(); };
    voicesBtn.getProperties().set ("kind", "primary");
    voicesBtn.setTooltip ("VOICES: the voices that fit this style, in the language of the text. Listen with PLAY, pick one with USE.");
    voicesBtn.onClick = [this]
    {
        setup.setVisible (false); track.setVisible (false); words.setVisible (false);
        if (proc.activeProfile() < 0) proc.setStatus ("Pick a style first (or AUTO and one WRITE): VOICES then shows the voices that fit it. For now, the whole library.");
        browser.openForStyle (false);
    };
    for (auto* b : { &undoBtn, &keepBtn, &wordsBtn, &voicesBtn }) addAndMakeVisible (*b);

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
        b->onClick = [this, i] { proc.script.style = i; proc.touch (TalkProcessor::cTextType); proc.changed(); };
        addAndMakeVisible (b);
    }
    moodStep.items = Writer::moodNames();
    moodStep.fontHeight = 16.0f;
    moodStep.getIndex = [this] { return proc.script.mood; };
    // 0.6.4: il tono vale anche per il testo scritto a mano: TALK lo mette in testa, e senza uno stile porta con sé la sua intensità
    moodStep.setIndex = [this] (int i)
    {
        proc.script.mood = i; proc.touch (TalkProcessor::cMood);
        if (proc.activeProfile() < 0) proc.script.intensity = Writer::moodIntensity (i);
        proc.setStatus ("Tone: " + Writer::moodNames()[juce::jlimit (0, Writer::moodNames().size() - 1, i)]
                        + ". TALK asks the voice for it, also on a text you typed (unless your text already opens with a [tag]).");
        proc.changed();
    };
    addAndMakeVisible (moodStep);
    langStep.items = Writer::languageNames();
    langStep.fontHeight = 13.0f;
    langStep.textColour = col::aqua;
    langStep.getIndex = [this] { return proc.script.language; };
    langStep.setIndex = [this] (int i)
    {
        proc.script.language = i;
        static const char* const tip[] = { "", "JAMAICAN / PATOIS", "BRAZILIAN", "JAPANESE", "CHINESE", "ITALIAN", "SPANISH", "FRENCH" };
        if (i > 0) proc.setStatus (juce::String ("Language: ") + Writer::languageNames()[i] + ". Press WRITE. Sounds best with a matching voice: VOICE LIBRARY > " + tip[juce::jlimit (0, 7, i)] + ".");
        else       proc.setStatus ("Language: English.");
        proc.changed();
    };
    addAndMakeVisible (langStep);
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
            proc.setStatus ("No Anthropic key saved yet. Open SETUP, paste it under 3 AI WRITER and press SAVE & TEST AI. (The built-in writer works without it.)", false);
            return;
        }
        proc.script.useAi = aiBtn.getToggleState();
        proc.setStatus (proc.script.useAi ? "AI on: WRITE asks Claude. Tell it about your track with the TRACK button."
                                          : "AI off: WRITE uses the built-in writer.");
        proc.changed();
    };
    trackBtn.setClickingTogglesState (false);
    trackBtn.getProperties().set ("kind", "aqua");
    trackBtn.setTooltip ("Tell the AI writer about the track you are working on: Claude writes the texts for it.");
    trackBtn.onClick = [this] { browser.setVisible (false); setup.setVisible (false); words.setVisible (false); track.open(); };
    addAndMakeVisible (trackBtn);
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
    // riga per riga: detta, sussurrata, cantata (sulla riga dov'è il cursore, o sulle righe selezionate)
    for (auto* b : { &sayBtn, &whisperBtn, &singLineBtn }) { b->getProperties().set ("kind", "chip"); addAndMakeVisible (*b); }
    sayBtn.setTooltip ("SAY: the line where the cursor is (or the lines you selected) is spoken plainly. Takes the marks away.");
    whisperBtn.setTooltip ("WHISPER: the line is whispered. The tag [whispering] goes to the voice at the next TALK.");
    singLineBtn.setTooltip ("SING: marks the line with ~. Marked lines follow STRETCH, TUNE and HARMONY, the others stay spoken. With no line marked, everything follows the SING strip as before.");
    sayBtn.onClick = [this] { markScriptLines (0); };
    whisperBtn.onClick = [this] { markScriptLines (1); };
    singLineBtn.onClick = [this] { markScriptLines (2); };

    //---- 3 · la voce
    slotA.letter = "A"; slotB.letter = "B";
    slotA.onClick = [this] { setup.setVisible (false); browser.open (false); };
    slotB.onClick = [this] { setup.setVisible (false); browser.open (true); };
    slotB.hasSwitch = true;
    slotB.onSwitch = [this]
    {
        proc.script.duo = ! proc.script.duo;
        if (proc.script.duo && ! proc.voiceB.isValid()) { setup.setVisible (false); browser.open (true); }
        proc.setStatus (proc.script.duo ? "Voice B ON: it answers voice A line by line (or the B: lines, if you write them)."
                                        : "Voice B OFF: voice A says everything (unless the text has A: / B: lines).");
        sync();
    };
    addAndMakeVisible (slotA); addAndMakeVisible (slotB);
    intensity.slider.setValue (proc.script.intensity, juce::dontSendNotification);
    intensity.slider.onValueChange = [this] { proc.script.intensity = (float) intensity.slider.getValue(); proc.touch (TalkProcessor::cIntensity); intensity.repaint(); };
    addAndMakeVisible (intensity);
    takesSeg.items = { "1", "2", "3" };
    takesSeg.getIndex = [this] { return proc.script.takesPerGo - 1; };
    takesSeg.setIndex = [this] (int i) { proc.script.takesPerGo = i + 1; };
    addAndMakeVisible (takesSeg);
    talkBtn.getProperties().set ("kind", "talk");
    talkBtn.onClick = [this] { juce::Component::unfocusAllComponents(); proc.talk(); };
    addAndMakeVisible (talkBtn);
    adlibBtn.getProperties().set ("kind", "aqua");
    adlibBtn.setTooltip ("AD-LIB: the short answers behind the lead (a yes, a hum, one or two words). Recorded as a second take and played from the keys C5 and up, over everything else.");
    adlibBtn.onClick = [this]
    {
        juce::PopupMenu m;
        const auto who = proc.script.duo && proc.voiceB.isValid() ? proc.voiceB.name : proc.voiceA.name;
        const bool ai = proc.script.useAi && proc.aiKey.isNotEmpty();
        m.addItem (1, "Record ad-libs with " + (who.isEmpty() ? juce::String ("voice A") : who)
                      + (ai ? juce::String (" (Claude writes them for this track; about 50 credits)") : " (about " + juce::String (proc.adlibPreview().length()) + " credits)"));
        m.addItem (2, "Use the selected take as the ad-libs", proc.currentTake() != nullptr);
        m.addSeparator();
        m.addItem (3, "Take the ad-libs off the keys", proc.adlibTake != nullptr);
        juce::Component::SafePointer<TalkEditor> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&adlibBtn), [safe] (int r)
        {
            if (safe == nullptr) return;
            if (r == 1) safe->proc.makeAdlibs();
            if (r == 2) safe->proc.useTakeAsAdlib (safe->proc.selectedTake);
            if (r == 3) safe->proc.clearAdlib();
        });
    };
    addAndMakeVisible (adlibBtn);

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
    meterBtn.setToggleState (proc.script.meter, juce::dontSendNotification);
    chantBtn.setToggleState (proc.script.chant, juce::dontSendNotification);
    wetBtn.setTooltip ("What DRAG TO LIVE gives you: ON = the take printed with the CHARACTER section (tape, radio, church...). OFF = the clean voice.");
    wetBtn.onClick = [this] { proc.dragWet = wetBtn.getToggleState(); sync(); };
    addAndMakeVisible (wetBtn);
    addAndMakeVisible (dragHandle);
    addAndMakeVisible (pitchKnob); addAndMakeVisible (releaseKnob);

    //---- SPEED e WORD: la velocità della voce, tutta o una parola alla volta
    addAndMakeVisible (speedKnob); addAndMakeVisible (wordKnob);
    for (auto* k : { &speedKnob, &wordKnob }) k->slider.setMouseDragSensitivity (420);      // corsa lunga: si regola di fino
    speedKnob.slider.setTooltip ("SPEED: how fast the voice speaks, from half speed to double. The pitch does not change, and the words keep their sound: vowels give, consonants stay. Double-click = 100%.");
    wordKnob.slider.setTooltip ("WORD: the speed of one word only. Click a word in the wave (or play its key in SLICE), then turn: left = slower and longer, right = faster. Double-click = 100%.");
    speedKnob.slider.onValueChange = [this]
    {
        speedKnob.repaint();
        if (! speedKnob.slider.isMouseButtonDown()) return;
        const int pc = juce::roundToInt (speedKnob.slider.getValue() * 100.0);
        juce::String msg = "SPEED " + juce::String (pc) + "%: " + (pc == 100 ? juce::String ("the voice as it was recorded.") : juce::String (pc < 100 ? "slower" : "faster") + ", same pitch.");
        if ((int) proc.getParam (id::mode) == modeFlow && proc.getParam (id::stretch) > 0.5f)
            msg << " In FLOW with STRETCH on, the grid decides when each word starts and how long it lasts: SPEED only moves how many steps a word takes. For the speed itself, switch STRETCH off.";
        proc.setStatus (msg);
    };
    wordKnob.slider.onValueChange = [this]
    {
        wordKnob.repaint();
        if (! wordKnob.slider.isMouseButtonDown()) return;
        auto t = proc.currentTake();
        const int i = proc.selWord.load();
        if (t == nullptr || ! juce::isPositiveAndBelow (i, (int) t->words.size()))
        {
            proc.setStatus ("WORD: first pick a word. Click it in the wave, or play its key in SLICE. Then turn.");
            return;
        }
        const int pc = juce::roundToInt (wordKnob.slider.getValue() * 100.0);
        proc.setStatus ("WORD \"" + t->words[(size_t) i].text + "\": " + juce::String (pc) + "%" + (pc == 100 ? juce::String (", as it was said.") : juce::String (pc < 100 ? ", slower and longer." : ", faster and shorter.")) + " Let go to hear it.");
    };
    wordKnob.slider.onDragEnd = [this]
    {
        if (proc.commitWordSpeed()) proc.saveTakeRates();
        auditionPickedWord();
        wave.repaint();
    };

    //---- flow
    patStep.items = ttm::patternNames();
    patStep.getIndex = choiceGet (id::pattern);
    patStep.setIndex = [this] (int i) { proc.setParam (id::pattern, (float) i); repaint (rFlow); };
    addAndMakeVisible (patStep);
    addAndMakeVisible (patView);
    unitSeg.items = { "WORD", "PHRASE", "SYLLABLE" }; unitSeg.getIndex = choiceGet (id::unit);
    unitSeg.setIndex = [this] (int i) { proc.setParam (id::unit, (float) i); wave.repaint(); };
    rateSeg.items = { "1/2", "1x", "2x" }; rateSeg.getIndex = choiceGet (id::rate); rateSeg.setIndex = choiceSet (id::rate);
    breathSeg.items = breathNames(); breathSeg.getIndex = choiceGet (id::breath); breathSeg.setIndex = choiceSet (id::breath);
    for (auto* s : { &rateSeg, &breathSeg }) addAndMakeVisible (*s);
    addChildComponent (unitSeg);
    attachToggle (loopBtn, id::flowLoop);
    attachToggle (fitBtn, id::fit);
    fitBtn.setTooltip ("ON: every word is heard to its end, the next one waits for the next dot. OFF: one word per dot, cut on the grid.");
    attachToggle (dubBtn, id::dub);
    dubBtn.setTooltip ("DUB VERSION: only the strong hits of the pattern speak, each word rings out, and the echo fills the gaps (it is raised for you while DUB is lit).");
    dubBtn.onClick = [this] { proc.setStatus (dubBtn.getToggleState() ? "DUB ON: only the strong hits speak (the big dots), the rest of the text passes in silence and the echo fills the gaps."
                                                                     : "DUB OFF: every hit speaks again."); };
    softBtn.setClickingTogglesState (true);
    softBtn.setTooltip ("SOFT END: Italian, Spanish and Brazilian words mostly end on a weak syllable. Lit, and BY SYLLABLE: a bar that ends on a strong hit gets one soft hit after it (the light blue dot), so a line can end the way the language does.");
    softBtn.onClick = [this] { proc.setSoftEnd (softBtn.getToggleState()); };
    addAndMakeVisible (softBtn);
    patView.setTooltip ("Click here to draw your own pattern (CUSTOM), or to have Claude write one for the track.");

    //---- SING: le parole dentro la musica
    attachToggle (stretchBtn, id::stretch);
    attachToggle (tuneBtn, id::tune);
    attachToggle (melodyBtn, id::melodyOn);
    for (auto* b : { &meterBtn, &chantBtn }) { b->setClickingTogglesState (true); addAndMakeVisible (*b); }
    stretchBtn.setTooltip ("STRETCH: time and pitch come apart. In FLOW every word (or syllable) is stretched or squeezed to fill its step; on the keys, playing higher or lower no longer changes the speed.");
    tuneBtn.setTooltip ("TUNE: the voice is pulled onto the notes of KEY + SCALE. With PLAYED KEY the key you press is the note that is sung (C3 = the natural register of the voice); in FLOW, play other keys while holding to sing a melody.");
    meterBtn.setTooltip ("METER: WRITE counts the syllables. With a melody: one line per phrase of the melody, one syllable per note. Without: as many syllables as the pattern has hits in a bar.");
    chantBtn.setTooltip ("CHANT: at the next TALK the voice is asked to read in rhythm, like a chant (tags are added for you).");
    melodyBtn.setTooltip ("MELODY: in FLOW the syllables follow your hummed melody (notes and rhythm) instead of the pattern. Drop the recording on the box to the right.");
    stretchBtn.onClick = [this] { proc.setStatus (stretchBtn.getToggleState() ? "STRETCH ON: words fill their space, the pitch stays. Best in FLOW, try BY SYLLABLE." : "STRETCH OFF."); };
    tuneBtn.onClick = [this] { proc.setStatus (tuneBtn.getToggleState() ? "TUNE ON: voice locked to " + scale::keyNames()[(int) proc.getParam (id::tuneKey)] + " " + scale::names()[(int) proc.getParam (id::tuneScale)] + ". LOCK = how firmly." : juce::String ("TUNE OFF.")); wave.repaint(); };
    meterBtn.onClick = [this]
    {
        proc.script.meter = meterBtn.getToggleState();
        proc.touch (TalkProcessor::cMeter);
        proc.setStatus (proc.script.meter ? "METER ON: the next WRITE counts the syllables (per line: " + proc.meterHint() + ")." : juce::String ("METER OFF."));
        proc.changed();
    };
    chantBtn.onClick = [this]
    {
        proc.script.chant = chantBtn.getToggleState();
        proc.touch (TalkProcessor::cChant);
        proc.setStatus (proc.script.chant ? "CHANT ON: at the next TALK the voice reads in rhythm, like a chant." : "CHANT OFF.");
        proc.changed();
    };
    melodyBtn.onClick = [this]
    {
        if (melodyBtn.getToggleState() && proc.melody == nullptr) proc.setStatus ("MELODY needs a hummed melody: drop the recording on the box to the right (or click it).");
        else proc.setStatus (melodyBtn.getToggleState() ? "MELODY ON: pick FLOW and hold a key. The syllables follow your melody. Try the FIT options." : "MELODY OFF: FLOW follows the pattern again.");
        wave.repaint();
    };
    keyStep.items = scale::keyNames(); keyStep.getIndex = choiceGet (id::tuneKey);
    keyStep.setIndex = [this] (int i) { proc.setParam (id::tuneKey, (float) i); };
    scaleStep.items = scale::names(); scaleStep.getIndex = choiceGet (id::tuneScale); scaleStep.fontHeight = 15.0f;
    scaleStep.setIndex = [this] (int i)
    {
        proc.setParam (id::tuneScale, (float) i);
        if (i == 0) proc.setStatus ("PLAYED KEY: the key you press is the note that is sung. C3 to B3 = the natural register of this voice.");
    };
    for (auto& n : fitNames()) fitStep.items.add ("FIT: " + n);
    fitStep.fontHeight = 15.0f; fitStep.textColour = col::aqua;
    fitStep.getIndex = [this] { return proc.fit; };
    fitStep.setIndex = [this] (int i) { proc.setFit (i); };
    for (auto& n : rhythmNames()) rhythmStep.items.add ("RHYTHM: " + n);
    rhythmStep.fontHeight = 15.0f; rhythmStep.textColour = col::aqua;
    rhythmStep.getIndex = [this] { return proc.melody != nullptr ? proc.melody->rhythm : 0; };
    rhythmStep.setIndex = [this] (int i) { if (proc.melody != nullptr) proc.setMelodyRhythm (i); else proc.setStatus ("Load a melody first."); };
    lockKnob.slider.setTooltip ("LOCK: low = the natural rise and fall of the voice, moved onto the notes. High = each syllable held on its note.");
    formantKnob.slider.setTooltip ("TIMBRE: darker (left) or brighter (right) voice without changing the note or the speed.");
    harmStep.items = harmonyNames(); harmStep.fontHeight = 15.0f; harmStep.textColour = col::aqua;
    harmStep.getIndex = choiceGet (id::harmony);
    harmStep.setIndex = [this] (int i)
    {
        proc.setParam (id::harmony, (float) i);
        const bool tune = proc.getParam (id::tune) > 0.5f, mel = proc.getParam (id::melodyOn) > 0.5f && proc.melody != nullptr;
        const int sc = (int) proc.getParam (id::tuneScale);
        const bool scaleOk = tune && sc >= 1 && scale::size (sc) >= 5 && scale::size (sc) < 12;
        if (i == 0) proc.setStatus ("HARMONY OFF.");
        else if ((i == 1 || i == 3) && ! scaleOk) proc.setStatus ("A third above needs TUNE lit and the scale of your track (not PLAYED KEY): then the extra voice stays in key.");
        else if (i == 2 && ! tune && ! mel)       proc.setStatus ("A fifth above needs a note to stand on: light TUNE (or use a MELODY).");
        else proc.setStatus (juce::String ("HARMONY: ") + harmonyNames()[i] + ". Extra voices made from the same take, a little to the side and a little late. VOICES = how loud.");
    };
    for (auto* c : { &keyStep, &scaleStep, &fitStep, &rhythmStep, &harmStep }) addAndMakeVisible (*c);
    harmKnob.slider.setTooltip ("VOICES: how loud the harmony voices are under the lead.");
    for (auto* k : { &lockKnob, &formantKnob, &harmKnob }) addAndMakeVisible (*k);
    addAndMakeVisible (melodyView);
    fluidKnob.slider.setTooltip ("FLUID: 0 = every word cut clean on its dot. Up = the words melt into each other, and where the voice was speaking without a break it keeps going.");
    feelKnob.slider.setTooltip ("FEEL: how far behind the beat the words land. ON IT = on the grid; 15 to 25 ms = laid back, the way a voice sits on a groove.");
    humanKnob.slider.setTooltip ("HUMAN: 0 = exact. Up = every word a little early or late and a little louder or softer; sung notes are reached from below, never perfectly still, with a touch of vibrato when they are held.");
    for (auto* k : { &swingKnob, &gateKnob, &accentKnob, &fluidKnob, &feelKnob, &humanKnob }) addAndMakeVisible (*k);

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

    refreshables = { &keyStep, &scaleStep, &fitStep, &rhythmStep, &moodStep, &langStep, &lengthSeg, &takesSeg, &modeSeg, &patStep, &unitSeg, &slicePlaySeg, &rateSeg, &breathSeg, &charStep, &noiseStep, &echoStep,
                     &styleStep, &harmStep };

    //---- pannelli sopra
    browser.onClose = [this] { browser.setVisible (false); sync(); };
    setup.onClose = [this] { setup.setVisible (false); sync(); };
    track.onClose = [this] { track.setVisible (false); sync(); };
    words.onClose = [this] { words.setVisible (false); sync(); };
    addChildComponent (browser);
    addChildComponent (setup);
    addChildComponent (track);
    addChildComponent (words);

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

    // STYLE
    {
        const int y = rStyle.getY() + 6;
        styleStep.setBounds (70, y, 210, 24);
        wordsBtn.setBounds (rStyle.getRight() - 10 - 80, y, 80, 24);
        keepBtn.setBounds (wordsBtn.getX() - 6 - 80, y, 80, 24);
        undoBtn.setBounds (keepBtn.getX() - 6 - 54, y, 54, 24);
        voicesBtn.setBounds (undoBtn.getX() - 6 - 66, y, 66, 24);
    }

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
        const int li = styleBtns.size();                      // la casella libera accanto a DIALOGUE: la lingua
        langStep.setBounds (grid.getX() + (li % 2) * (cw + 4), grid.getY() + (li / 2) * 21, cw, 19);
        r.removeFromTop (6);
        auto row = r.removeFromTop (24);
        moodStep.setBounds (row.removeFromLeft (150)); row.removeFromLeft (4);
        lengthSeg.setBounds (row);
        r.removeFromTop (6);
        auto row2 = r.removeFromTop (28);
        aiBtn.setBounds (row2.removeFromRight (40)); row2.removeFromRight (4);
        trackBtn.setBounds (row2.removeFromRight (60)); row2.removeFromRight (4);
        writeBtn.setBounds (row2);
    }
    // 2
    {
        auto r = rScript.reduced (10);
        auto top = r.removeFromTop (20);
        singLineBtn.setBounds (top.removeFromRight (56).withHeight (17)); top.removeFromRight (4);
        whisperBtn.setBounds (top.removeFromRight (66).withHeight (17)); top.removeFromRight (4);
        sayBtn.setBounds (top.removeFromRight (40).withHeight (17));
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
        auto row = r.removeFromTop (24);
        takesSeg.setBounds (row.removeFromLeft (92)); row.removeFromLeft (6);
        adlibBtn.setBounds (row);
    }
    // take
    {
        auto r = rTakes.reduced (8);
        r.removeFromTop (20);
        takeList.setBounds (r);
        auto wv = rWave.reduced (8);
        auto top = wv.removeFromTop (24);
        modeSeg.setBounds (top.removeFromLeft (222)); top.removeFromLeft (6);
        revBtn.setBounds (top.removeFromRight (64)); top.removeFromRight (6);
        unitSeg.setBounds (top.removeFromLeft (150)); top.removeFromLeft (6);
        slicePlaySeg.setBounds (top);
        wv.removeFromTop (6);
        wave.setBounds (wv);
        auto pl = rPlay.reduced (10);
        playBtn.setBounds (pl.removeFromTop (26)); pl.removeFromTop (4);
        dragHandle.setBounds (pl.removeFromTop (30)); pl.removeFromTop (4);
        wetBtn.setBounds (pl.removeFromTop (18)); pl.removeFromTop (2);
        // quattro manopole: PITCH, SPEED, WORD, RELEASE
        auto kn = pl.expanded (6, 0);
        const int kw = kn.getWidth() / 4, kh = juce::jmin (kn.getHeight(), 64);
        for (auto* k : { &pitchKnob, &speedKnob, &wordKnob, &releaseKnob })
            k->setBounds (kn.removeFromLeft (kw).withSizeKeepingCentre (juce::jmin (kw, 52), kh));
    }
    // flow
    {
        const int y = rFlow.getY();
        patStep.setBounds (20, y + 24, 190, 26);
        patView.setBounds (216, y + 8, 200, 68);
        breathSeg.setBounds (468, y + 12, 108, 24);
        rateSeg.setBounds (620, y + 12, 84, 24);
        loopBtn.setBounds (424, y + 46, 50, 24);
        fitBtn.setBounds (478, y + 46, 100, 24);
        dubBtn.setBounds (582, y + 46, 44, 24);
        softBtn.setBounds (630, y + 46, 74, 24);
        int x = 714;
        for (auto* k : { &swingKnob, &gateKnob, &accentKnob, &fluidKnob, &feelKnob, &humanKnob }) { k->setBounds (x, y + 8, 52, 68); x += 55; }
    }
    // sing
    {
        const int y = rSing.getY();
        stretchBtn.setBounds (20, y + 30, 92, 24);
        harmStep.setBounds (120, y + 30, 212, 24);
        tuneBtn.setBounds (20, y + 62, 92, 24);
        keyStep.setBounds (120, y + 62, 60, 24);
        scaleStep.setBounds (184, y + 62, 148, 24);
        lockKnob.setBounds (340, y + 20, 52, 68);
        formantKnob.setBounds (394, y + 20, 52, 68);
        harmKnob.setBounds (448, y + 20, 52, 68);
        meterBtn.setBounds (516, y + 30, 76, 24);
        chantBtn.setBounds (516, y + 62, 76, 24);
        melodyBtn.setBounds (608, y + 30, 76, 24);
        fitStep.setBounds (690, y + 30, 156, 24);
        rhythmStep.setBounds (608, y + 62, 238, 24);
        melodyView.setBounds (854, y + 22, 186, 66);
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
    track.setBounds (170, 110, 720, 440);
    words.setBounds (170, 110, 720, 440);
}

void TalkEditor::markScriptLines (int kind)
{
    proc.script.text = scriptEd.getText();
    const auto sel = scriptEd.getHighlightedRegion();
    const int caret = scriptEd.getCaretPosition();
    const int a = sel.isEmpty() ? caret : sel.getStart();
    const int b = sel.isEmpty() ? caret : juce::jmax (sel.getStart(), sel.getEnd() - 1);      // una selezione che finisce a capo non prende la riga dopo
    proc.markLines (a, b, kind);
    sync();
    scriptEd.setCaretPosition (juce::jmin (caret, scriptEd.getText().length()));
}

void TalkEditor::testMarkLine (int line, int kind)
{
    juce::StringArray ls; ls.addLines (scriptEd.getText());
    int pos = 0;
    for (int i = 0; i < line && i < ls.size(); ++i) pos += ls[i].length() + 1;
    scriptEd.setCaretPosition (pos);
    markScriptLines (kind);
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

    // STYLE: che cos'è lo stile scelto, e il consiglio sulla voce
    {
        g.setColour (col::bg1); g.fillRoundedRectangle (rStyle.toFloat(), 8.0f);
        g.setColour ((proc.styleProfile == ttm::styles::off ? col::line : col::aqua).withAlpha (0.6f));
        g.drawRoundedRectangle (rStyle.toFloat().reduced (0.5f), 8.0f, 1.0f);
        g.setFont (bebas (17.0f)); g.setColour (col::cream.withAlpha (0.9f));
        g.drawText ("STYLE", rStyle.getX() + 12, rStyle.getY(), 50, rStyle.getHeight(), juce::Justification::centredLeft);
        const int x0 = styleStep.getRight() + 10, x1 = voicesBtn.getX() - 10;
        juce::StringArray two; two.addLines (proc.styleLine());
        g.setFont (courier (11.5f, true)); g.setColour (proc.styleProfile == ttm::styles::off ? col::dim : col::cream);
        if (two.size() >= 2)
        {
            // (le righe lunghe si stringono un po' invece di essere tagliate: accanto c'è un pulsante in più)
            g.drawFittedText (two[0], x0, rStyle.getY() + 4, x1 - x0, 14, juce::Justification::centredLeft, 1, 0.8f);
            g.setFont (courier (11.0f)); g.setColour (col::aqua.withAlpha (0.9f));
            g.drawFittedText (two[1], x0, rStyle.getY() + 18, x1 - x0, 14, juce::Justification::centredLeft, 1, 0.8f);
        }
        else g.drawFittedText (two.joinIntoString (" "), x0, rStyle.getY() + 3, x1 - x0, rStyle.getHeight() - 6, juce::Justification::centredLeft, 2);
    }

    panel (g, rSay, "1  THE WORD", col::amber);
    panel (g, rScript, "2  THE SCRIPT", col::amber);
    // 0.6.4: chi ha scritto il testo che c'è nel riquadro, accanto al titolo
    {
        int kind = 0; const auto tag = proc.authorTag (kind);
        if (tag.isNotEmpty())
        {
            const int x = rScript.getX() + 118, w = sayBtn.getX() - 8 - x;
            g.setFont (courier (11.5f, true));
            g.setColour (kind == 3 ? col::aqua : (kind == 2 ? col::orange : col::dim));
            g.drawFittedText (tag, x, rScript.getY() + 8, w, 18, juce::Justification::centredLeft, 1, 0.8f);
        }
    }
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
        const auto text = Writer::mainPart (scriptEd.getText());          // le righe di ricambio sotto i trattini non vengono dette
        const int chars = text.length();
        g.setFont (courier (11.0f)); g.setColour (col::dim);
        g.drawText (juce::String (chars) + " chars x " + juce::String (proc.script.takesPerGo) + " = about " + juce::String (chars * proc.script.takesPerGo) + " credits",
                    rScript.getX() + 12, rScript.getBottom() - 22, 224, 16, juce::Justification::centredLeft, true);
        g.drawText ("A: B: voices  ~ sung  --- spares", rScript.getRight() - 12 - 214, rScript.getBottom() - 22, 214, 16, juce::Justification::centredRight, true);
    }
    // voce: etichette
    {
        auto r = rVoice.reduced (10);
        g.setFont (bebas (13.0f)); g.setColour (col::dim);
        g.drawText ("TAKES PER GO", r.getX() + 102, r.getY() + 112, 92, 14, juce::Justification::centredLeft);
        g.setColour (proc.adlibTake != nullptr ? col::aqua : col::dim);
        g.drawText (proc.adlibTake != nullptr ? "ON KEYS C5+" : "KEYS C5+", r.getX() + 200, r.getY() + 112, r.getWidth() - 200, 14, juce::Justification::centredLeft);
        g.setColour (col::dim); g.setFont (courier (11.0f));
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
        const bool sung = flowOn && proc.getParam (id::melodyOn) > 0.5f && proc.melody != nullptr;
        if (sung) g.setColour (col::aqua);
        bool softened = false; proc.effectiveSteps (nullptr, &softened);
        g.drawFittedText (sung ? juce::String ("MELODY is on: your hummed melody sets notes and rhythm, not this pattern")
                               : ! flowOn ? juce::String ("pick FLOW above to hear it: hold a key and the words follow the beat")
                               : softened ? juce::String (pat.hint) + " + soft end (blue dot)" : juce::String (pat.hint),
                          20, rFlow.getY() + 52, 192, 28, juce::Justification::topLeft, 2);
        g.setFont (bebas (13.0f)); g.setColour (col::dim);
        g.drawText ("BREATH", 420, rFlow.getY() + 12, 44, 24, juce::Justification::centredRight);
        g.drawText ("TIME", 580, rFlow.getY() + 12, 36, 24, juce::Justification::centredRight);     // metà tempo / doppio tempo (SPEED adesso è la velocità della voce)
    }
    {
        panel (g, rSing, "", col::aqua);
        g.setColour (col::cream); g.setFont (bebas (16.0f));
        g.drawText ("SING  /  WORDS INTO THE MUSIC", rSing.getX() + 20, rSing.getY() + 4, 260, 20, juce::Justification::centredLeft);
        if (proc.longNotes > 0 && proc.getParam (id::melodyOn) > 0.5f)
        {
            // note più lunghe di quanto la voce riesce a tenere bene: si dice, non si nasconde
            g.setColour (col::amber); g.setFont (courier (10.5f, true));
            g.drawText (juce::String (proc.longNotes) + (proc.longNotes == 1 ? " note is" : " notes are") + " longer than this take can hold well: try another FIT",
                        290, rSing.getY() + 5, 556, 16, juce::Justification::centredRight, true);
        }
        g.setColour (col::line.withAlpha (0.6f));
        g.fillRect (508, rSing.getY() + 26, 1, 62); g.fillRect (600, rSing.getY() + 26, 1, 62);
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
    const bool isAdlib = t.get() == proc.adlibTake.get();
    if (isAdlib) g.setColour (sel ? col::bg0 : col::aqua);
    if (w - 76 - nw > 30) g.drawText (isAdlib ? juce::String ("ad-lib") : t->voiceName.toLowerCase(), 12 + nw, 3, w - 76 - nw, h - 4, juce::Justification::centredLeft, true);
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
    for (auto& f : files) if (juce::File (f).hasFileExtension ("wav;aif;aiff;mp3;flac;m4a")) return true;
    return false;
}

void TalkEditor::filesDropped (const juce::StringArray& files, int x, int y)
{
    // sulla fascia SING (riquadro della melodia) il file è una melodia canticchiata; altrove è una registrazione da tagliare
    const bool onMelody = rSing.contains (x, y) && x >= melodyDropX;
    melodyView.dragOver = false; melodyView.repaint();
    for (auto& f : files)
        if (juce::File (f).hasFileExtension ("wav;aif;aiff;mp3;flac;m4a"))
        {
            if (onMelody) { proc.importMelody (juce::File (f)); break; }
            proc.importTake (juce::File (f));
        }
}

void TalkEditor::fileDragMove (const juce::StringArray&, int x, int y)
{
    const bool over = rSing.contains (x, y) && x >= melodyDropX;
    if (over != melodyView.dragOver) { melodyView.dragOver = over; melodyView.repaint(); }
}

void TalkEditor::fileDragExit (const juce::StringArray&)
{
    if (melodyView.dragOver) { melodyView.dragOver = false; melodyView.repaint(); }
}

void TalkEditor::sync()
{
    // i campi di testo e il processore restano allineati mentre si scrive: se differiscono, ha scritto il plugin (WRITE)
    if (wordEd.getText() != proc.script.word)   wordEd.setText (proc.script.word, false);
    if (scriptEd.getText() != proc.script.text) scriptEd.setText (proc.script.text, false);
    repaint (rScript);                                     // il cartellino "chi ha scritto" accanto al titolo

    for (int i = 0; i < styleBtns.size(); ++i) styleBtns[i]->setToggleState (i == proc.script.style, juce::dontSendNotification);
    aiBtn.setToggleState (proc.script.useAi && proc.aiKey.isNotEmpty(), juce::dontSendNotification);
    trackBtn.setToggleState (proc.script.brief.trim().isNotEmpty(), juce::dontSendNotification);      // acceso = il pezzo è stato raccontato
    if (std::abs (intensity.slider.getValue() - (double) proc.script.intensity) > 0.001 && ! intensity.slider.isMouseButtonDown())
        intensity.slider.setValue (proc.script.intensity, juce::dontSendNotification);
    wetBtn.setToggleState (proc.dragWet, juce::dontSendNotification);
    meterBtn.setToggleState (proc.script.meter, juce::dontSendNotification);
    chantBtn.setToggleState (proc.script.chant, juce::dontSendNotification);
    keepBtn.setToggleState (proc.keepMine, juce::dontSendNotification);
    {
        // con uno stile rap la lunghezza del testo si conta in barre
        const bool rap = proc.activeProfile() >= 0 && juce::String (ttm::styles::get (proc.activeProfile()).family) == "RAP";
        const auto wanted = rap ? juce::StringArray { "2 BARS", "8 BARS", "16 BARS" } : Writer::lengthNames();
        if (lengthSeg.items != wanted) { lengthSeg.items = wanted; lengthSeg.repaint(); }
    }
    softBtn.setToggleState (proc.softEnd, juce::dontSendNotification);
    undoBtn.setEnabled (proc.canUndoStyle());
    adlibBtn.setToggleState (proc.adlibTake != nullptr, juce::dontSendNotification);
    wordsBtn.setToggleState (proc.myWords.trim().isNotEmpty(), juce::dontSendNotification);          // acceso = nel quaderno c'è qualcosa
    shownStyleLine = proc.styleLine();

    slotA.name = proc.voiceA.name; slotA.desc = proc.voiceA.desc;
    slotB.name = proc.voiceB.name; slotB.desc = proc.voiceB.desc;
    bool dialogue = false;
    { juce::StringArray ls; ls.addLines (proc.script.text); for (auto& l : ls) { auto t = l.trim(); dialogue = dialogue || t.startsWithIgnoreCase ("A:") || t.startsWithIgnoreCase ("B:"); } }
    slotB.switchOn = proc.script.duo || dialogue;
    slotB.active = slotB.switchOn;
    slotB.note = dialogue ? juce::String ("speaks the B: lines")
               : (proc.script.duo ? juce::String ("answers A, line by line") : juce::String ("OFF: voice A says it all"));
    if (! proc.voiceB.isValid()) slotB.note = {};
    wetBtn.setButtonText (proc.dragWet ? "DRAG WITH FX: ON" : "DRAG WITH FX: OFF (CLEAN)");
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
    if (track.isVisible()) track.repaint();
    if (words.isVisible()) words.repaint();
    patView.repaint();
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
    {
        // SLICE: la parola appena suonata da un tasto diventa quella che gira WORD
        const int seq = proc.engine.sliceSeq.load();
        if (seq != lastSliceSeq)
        {
            lastSliceSeq = seq;
            const int hit = proc.engine.sliceHit.load();
            if ((int) proc.getParam (id::mode) == modeSlice && (int) proc.getParam (id::unit) == 0 && hit != proc.selWord.load()
                && ! wordKnob.slider.isMouseButtonDown())
                proc.selectWord (hit);
        }
        const int sw = proc.selWord.load();
        const float ws = proc.getParam (id::wordSpeed), sp = proc.getParam (id::speed);
        if (sw != shownSelWord || std::abs (ws - shownWordSpeed) > 1.0e-4f || std::abs (sp - shownSpeed) > 1.0e-4f)
        {
            shownSelWord = sw; shownWordSpeed = ws; shownSpeed = sp;
            wave.repaint();
        }
    }
    patView.update();
    melodyView.update();
    {
        const int k = (proc.getParam (id::stretch) > 0.5f ? 1 : 0) | (proc.getParam (id::tune) > 0.5f ? 2 : 0) | (proc.getParam (id::melodyOn) > 0.5f ? 4 : 0)
                      | ((int) proc.getParam (id::unit) << 3);
        if (k != lastSingKey) { lastSingKey = k; wave.repaint(); }
    }
    for (auto* r : refreshables) r->refresh();

    const bool busy = proc.engine.isBusy();
    if (playBtn.getButtonText() != (busy ? "STOP" : "PLAY")) playBtn.setButtonText (busy ? "STOP" : "PLAY");

    const float target = juce::jlimit (0.0f, 1.0f, proc.outLevel.load() * 3.0f);
    const float nl = target > lamp ? target : lamp * 0.88f;
    if (std::abs (nl - lamp) > 0.01f) { lamp = nl; repaint (W - 280, 6, 140, 40); }
    if (proc.isWorking() && spin % 8 == 0) repaint (10, 52, W - 20, 22);
}

void TalkEditor::auditionPickedWord()
{
    auto t = proc.currentTake();
    const int i = proc.selWord.load();
    if (t == nullptr || ! juce::isPositiveAndBelow (i, (int) t->words.size())) return;
    const auto& w = t->words[(size_t) i];
    proc.engine.auditionRegion (w.start, w.end);
}

void TalkEditor::testOpen (int which)
{
    browser.setVisible (false); setup.setVisible (false); track.setVisible (false); words.setVisible (false);
    if (which == 5) track.open();
    if (which == 6) words.open();
    if (which == 1) { browser.open (false); browser.showLibrary (false); }
    if (which == 2) { browser.open (true);  browser.showLibrary (true); }
    if (which == 7) voicesBtn.onClick();                  // VOICES: le voci adatte allo stile
    if (which == 3) setup.open();
    if (which == 4) { wave.zoomFit(); wave.zoomBy (3.0f, wave.getWidth() * 0.3f); }
    if (which == 0) wave.zoomFit();
}

juce::String TalkEditor::testHitB()
{
    auto c = slotB.getBounds().getCentre();
    auto* hit = getComponentAt (c);
    juce::String who = hit == &slotB ? "slotB" : (hit == nullptr ? "nulla" : hit->getName() + " / " + juce::String (typeid (*hit).name()));
    return who + "  visibile=" + juce::String ((int) slotB.isShowing()) + "  bounds=" + slotB.getBounds().toString();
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
