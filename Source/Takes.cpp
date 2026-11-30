#include "Takes.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace ttm
{
//======================================================================================
static bool isSentenceMark (juce::juce_wchar c) { return c == '.' || c == '!' || c == '?' || c == 0x2026; }
static bool isClauseMark   (juce::juce_wchar c) { return c == ',' || c == ';' || c == ':' || c == 0x2014 || c == 0x2013; }
static bool isWordChar     (juce::juce_wchar c) { return juce::CharacterFunctions::isLetterOrDigit (c) || c > 0x7f; }

juce::String stripTags (const juce::String& text)
{
    juce::String out;
    int depth = 0;
    for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
    {
        auto c = *p;
        if (c == '[') { ++depth; continue; }
        if (c == ']') { depth = juce::jmax (0, depth - 1); continue; }
        if (depth == 0) out << juce::String::charToString (c);
    }
    juce::StringArray lines;
    lines.addLines (out);
    for (auto& l : lines)
    {
        l = l.trim();
        if (l.length() >= 2 && l[1] == ':' && juce::CharacterFunctions::isLetter (l[0])) l = l.substring (2).trim();
    }
    lines.removeEmptyStrings();
    return lines.joinIntoString (" ").replace ("  ", " ").trim();
}

//======================================================================================
void Take::buildPhrases()
{
    phrases.clear();
    if (words.empty()) return;
    Phrase cur; cur.firstWord = 0;
    for (int i = 0; i < (int) words.size(); ++i)
    {
        const int n = i - cur.firstWord + 1;
        const bool last = (i == (int) words.size() - 1);
        if (last || words[(size_t) i].sentenceEnd || (words[(size_t) i].clauseEnd && n >= 3))
        {
            cur.lastWord = i;
            cur.start = words[(size_t) cur.firstWord].start;
            cur.end   = words[(size_t) i].end;
            phrases.push_back (cur);
            cur = Phrase(); cur.firstWord = i + 1;
        }
    }
}

juce::var Take::toJson() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("id", id);          o->setProperty ("name", name);
    o->setProperty ("text", text);      o->setProperty ("voice", voiceName);
    o->setProperty ("model", model);    o->setProperty ("style", style);
    o->setProperty ("created", createdMs);
    o->setProperty ("aligned", wordsFromAlignment);
    juce::Array<juce::var> ws;
    for (auto& w : words)
    {
        auto* wo = new juce::DynamicObject();
        wo->setProperty ("s", w.start); wo->setProperty ("e", w.end); wo->setProperty ("t", w.text);
        wo->setProperty ("f", (w.sentenceEnd ? 1 : 0) | (w.clauseEnd ? 2 : 0));
        ws.add (juce::var (wo));
    }
    o->setProperty ("words", ws);
    return juce::var (o);
}

void Take::fromJson (const juce::var& v)
{
    id = v["id"].toString();            name = v["name"].toString();
    text = v["text"].toString();        voiceName = v["voice"].toString();
    model = v["model"].toString();      style = v["style"].toString();
    createdMs = (juce::int64) v["created"];
    wordsFromAlignment = (bool) v["aligned"];
    words.clear();
    if (auto* arr = v["words"].getArray())
        for (auto& wv : *arr)
        {
            Word w; w.start = (int) wv["s"]; w.end = (int) wv["e"]; w.text = wv["t"].toString();
            const int f = (int) wv["f"]; w.sentenceEnd = (f & 1) != 0; w.clauseEnd = (f & 2) != 0;
            if (w.end > w.start) words.push_back (w);
        }
}

//======================================================================================
namespace audio
{
bool decode (const juce::MemoryBlock& data, const juce::String& hint, juce::AudioBuffer<float>& mono, double& sampleRate, juce::String& error)
{
    if (data.getSize() < 64) { error = "The audio came back empty."; return false; }

    if (hint.startsWith ("pcm_"))
    {
        sampleRate = (double) hint.fromFirstOccurrenceOf ("_", false, false).getIntValue();
        if (sampleRate < 8000.0) sampleRate = 44100.0;
        const int n = (int) (data.getSize() / 2);
        mono.setSize (1, n);
        auto* src = static_cast<const juce::uint8*> (data.getData());
        auto* dst = mono.getWritePointer (0);
        for (int i = 0; i < n; ++i)
            dst[i] = (float) (juce::int16) (src[2 * i] | (src[2 * i + 1] << 8)) / 32768.0f;
        return true;
    }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (data, false)));
    if (reader == nullptr || reader->lengthInSamples <= 0)
    {
        error = "Could not read the audio that came back (" + juce::String ((int) data.getSize()) + " bytes).";
        return false;
    }
    const int n = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600.0));
    const int ch = (int) juce::jlimit<unsigned int> (1, 2, reader->numChannels);
    juce::AudioBuffer<float> tmp (ch, n);
    reader->read (&tmp, 0, n, 0, true, ch > 1);
    mono.setSize (1, n);
    mono.copyFrom (0, 0, tmp, 0, 0, n);
    if (ch > 1) { mono.addFrom (0, 0, tmp, 1, 0, n); mono.applyGain (0.5f); }
    sampleRate = reader->sampleRate;
    return true;
}

void resample (juce::AudioBuffer<float>& mono, double fromRate, double toRate)
{
    if (std::abs (fromRate - toRate) < 0.5 || mono.getNumSamples() == 0) return;
    const double ratio = fromRate / toRate;
    const int nIn  = mono.getNumSamples();
    const int nOut = (int) std::ceil ((double) nIn / ratio);
    const int pad  = 512;
    const int lat  = (int) std::ceil ((double) juce::Interpolators::WindowedSinc::getBaseLatency() / ratio);

    juce::AudioBuffer<float> in (1, nIn + pad * 2);
    in.clear();
    in.copyFrom (0, 0, mono, 0, 0, nIn);
    juce::AudioBuffer<float> out (1, nOut + lat + 8);
    out.clear();
    juce::Interpolators::WindowedSinc interp;
    const int wanted = juce::jmin (out.getNumSamples(), (int) std::floor ((double) (nIn + pad) / ratio));
    interp.process (ratio, in.getReadPointer (0), out.getWritePointer (0), wanted);
    mono.setSize (1, nOut);
    mono.clear();
    mono.copyFrom (0, 0, out, 0, lat, juce::jmin (nOut, wanted - lat));
}

std::vector<float> envelope (const juce::AudioBuffer<float>& mono, int hop)
{
    std::vector<float> env;
    const int n = mono.getNumSamples();
    if (n == 0 || hop <= 0) return env;
    env.reserve ((size_t) (n / hop + 1));
    auto* d = mono.getReadPointer (0);
    for (int i = 0; i < n; i += hop)
    {
        const int m = juce::jmin (hop, n - i);
        double s = 0; for (int k = 0; k < m; ++k) s += (double) d[i + k] * d[i + k];
        env.push_back ((float) std::sqrt (s / (double) m));
    }
    return env;
}
}

//======================================================================================
std::vector<Word> wordsFromAlignment (const Alignment& al, double sr, int numSamples)
{
    std::vector<Word> out;
    if (! al.isValid()) return out;

    int depth = 0;
    bool open = false;
    Word cur; double t0 = 0, t1 = 0; bool hasChar = false;

    auto flush = [&]
    {
        if (open && hasChar && t1 > t0 + 0.012)
        {
            cur.start = juce::jlimit (0, numSamples, (int) std::lround (t0 * sr));
            cur.end   = juce::jlimit (0, numSamples, (int) std::lround (t1 * sr));
            if (cur.end > cur.start + 32) out.push_back (cur);
        }
        open = false; hasChar = false; cur = Word();
    };

    for (int i = 0; i < al.chars.size(); ++i)
    {
        const auto& s = al.chars[i];
        const double a = al.starts[(size_t) i], b = al.ends[(size_t) i];
        for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            if (c == '[') { flush(); ++depth; continue; }
            if (c == ']') { depth = juce::jmax (0, depth - 1); continue; }
            if (depth > 0) continue;

            if (juce::CharacterFunctions::isWhitespace (c)) { flush(); continue; }

            const bool wc = isWordChar (c);
            const bool joiner = (c == '\'' || c == 0x2019 || c == '-');
            if (wc || (joiner && hasChar))
            {
                open = true;
                if (! hasChar) { hasChar = true; t0 = a; t1 = b; }
                else           t1 = juce::jmax (t1, b);
                cur.text << juce::String::charToString (c);
            }
            else if (joiner)
            {
                // apostrofo o trattino in testa alla parola: si ignora
            }
            else
            {
                // punteggiatura: chiude la parola e segna la pausa su quella appena chiusa
                const bool sent = isSentenceMark (c), clause = isClauseMark (c);
                if (open && hasChar) { cur.sentenceEnd = sent; cur.clauseEnd = clause && ! sent; flush(); }
                else if (! out.empty())
                {
                    if (sent)        { out.back().sentenceEnd = true; out.back().clauseEnd = false; }
                    else if (clause && ! out.back().sentenceEnd) out.back().clauseEnd = true;
                }
            }
        }
    }
    flush();

    // in ordine e senza sovrapposizioni
    std::sort (out.begin(), out.end(), [] (const Word& x, const Word& y) { return x.start < y.start; });
    for (size_t i = 1; i < out.size(); ++i)
        if (out[i].start < out[i - 1].end) out[i - 1].end = juce::jmax (out[i - 1].start + 32, out[i].start);
    if (! out.empty()) out.back().sentenceEnd = true;
    return out;
}

static std::vector<Word> tokensOf (const juce::String& text)
{
    std::vector<Word> toks;
    juce::StringArray raw;
    raw.addTokens (stripTags (text), " \t\r\n", "");
    for (auto& r : raw)
    {
        Word w;
        for (auto p = r.getCharPointer(); ! p.isEmpty(); ++p)
        {
            auto c = *p;
            if (isWordChar (c) || ((c == '\'' || c == 0x2019 || c == '-') && w.text.isNotEmpty())) w.text << juce::String::charToString (c);
            else if (isSentenceMark (c)) { if (w.text.isNotEmpty()) { w.sentenceEnd = true; w.clauseEnd = false; } else if (! toks.empty()) toks.back().sentenceEnd = true; }
            else if (isClauseMark (c))   { if (w.text.isNotEmpty()) { if (! w.sentenceEnd) w.clauseEnd = true; } else if (! toks.empty() && ! toks.back().sentenceEnd) toks.back().clauseEnd = true; }
        }
        if (w.text.isNotEmpty()) toks.push_back (w);
    }
    return toks;
}

std::vector<Word> wordsFromEnergy (const juce::AudioBuffer<float>& mono, double sr, const juce::String& text)
{
    std::vector<Word> out;
    const int n = mono.getNumSamples();
    if (n < 256) return out;
    const int hop = juce::jmax (16, (int) (sr * 0.005));
    auto env = audio::envelope (mono, hop);
    float peak = 0; for (auto e : env) peak = juce::jmax (peak, e);
    if (peak < 1.0e-5f) return out;
    const float thr = peak * 0.05f;

    // tratti parlati, separati da silenzi di almeno 110 ms
    struct Seg { int a, b; };
    std::vector<Seg> segs;
    const int minGap = juce::jmax (2, (int) (0.110 * sr / hop));
    int a = -1, lastVoiced = -1;
    for (int i = 0; i < (int) env.size(); ++i)
    {
        if (env[(size_t) i] > thr)
        {
            if (a < 0) a = i;
            lastVoiced = i;
        }
        else if (a >= 0 && i - lastVoiced >= minGap) { segs.push_back ({ a, lastVoiced + 1 }); a = -1; }
    }
    if (a >= 0) segs.push_back ({ a, lastVoiced + 1 });
    if (segs.empty()) return out;

    auto toks = tokensOf (text);
    if (toks.empty())
    {
        // nessun testo: ogni tratto parlato è una "parola"
        int k = 1;
        for (auto& s : segs)
        {
            Word w; w.start = s.a * hop; w.end = juce::jmin (n, s.b * hop); w.text = juce::String (k++); w.sentenceEnd = true;
            out.push_back (w);
        }
        return out;
    }

    double voiced = 0; for (auto& s : segs) voiced += (double) (s.b - s.a);
    double totalChars = 0; for (auto& t : toks) totalChars += (double) t.text.length() + 1.5;

    auto voicedToFrame = [&] (double v)
    {
        for (auto& s : segs)
        {
            const double len = (double) (s.b - s.a);
            if (v <= len) return (double) s.a + v;
            v -= len;
        }
        return (double) segs.back().b;
    };

    double acc = 0;
    for (auto& t : toks)
    {
        const double w0 = acc / totalChars * voiced;
        acc += (double) t.text.length() + 1.5;
        const double w1 = acc / totalChars * voiced;
        Word w = t;
        w.start = juce::jlimit (0, n, (int) (voicedToFrame (w0) * hop));
        w.end   = juce::jlimit (0, n, (int) (voicedToFrame (w1) * hop));
        if (w.end > w.start + 32) out.push_back (w);
    }
    if (! out.empty()) out.back().sentenceEnd = true;
    return out;
}

void snapWordsToValleys (std::vector<Word>& words, const juce::AudioBuffer<float>& mono, double sr)
{
    if (words.empty()) return;
    const int n = mono.getNumSamples();
    const int hop = juce::jmax (8, (int) (sr * 0.0025));
    auto env = audio::envelope (mono, hop);
    if (env.empty()) return;
    // un filo di media per non agganciarsi a un singolo buco
    std::vector<float> sm (env.size());
    for (size_t i = 0; i < env.size(); ++i)
    {
        float s = 0; int c = 0;
        for (int k = -2; k <= 2; ++k) { auto j = (int) i + k; if (j >= 0 && j < (int) env.size()) { s += env[(size_t) j]; ++c; } }
        sm[i] = s / (float) c;
    }
    auto valleyNear = [&] (int sample, int backMs, int fwdMs, int lo, int hi)
    {
        int f0 = juce::jmax (lo / hop, (sample - (int) (sr * backMs / 1000.0)) / hop);
        int f1 = juce::jmin (hi / hop, (sample + (int) (sr * fwdMs / 1000.0)) / hop);
        f0 = juce::jlimit (0, (int) sm.size() - 1, f0); f1 = juce::jlimit (0, (int) sm.size() - 1, f1);
        int best = juce::jlimit (f0, juce::jmax (f0, f1), sample / hop); float bv = 1.0e9f;
        for (int f = f0; f <= f1; ++f)
        {
            // preferisce i punti vicini a quello dichiarato
            const float pen = 1.0f + 0.05f * (float) std::abs (f - sample / hop);
            const float v = (sm[(size_t) f] + 1.0e-6f) * pen;
            if (v < bv) { bv = v; best = f; }
        }
        return juce::jlimit (0, n, best * hop);
    };

    for (size_t i = 0; i < words.size(); ++i)
    {
        const int lo = (i == 0) ? 0 : words[i - 1].start + 64;
        const int hi = words[i].end - 64;
        if (hi > lo) words[i].start = juce::jlimit (lo, hi, valleyNear (words[i].start, 30, 24, lo, hi));
    }
    // dal punto più silenzioso si avanza fino a dove il suono parte davvero: così, messa su un passo
    // della griglia, la parola si sente esattamente lì (e non qualche decina di ms dopo)
    {
        float peakAll = 0; for (auto e : sm) peakAll = juce::jmax (peakAll, e);
        const int pre = (int) (0.004 * sr);
        for (auto& w : words)
        {
            const int f0 = juce::jlimit (0, (int) sm.size() - 1, w.start / hop);
            const int f1 = juce::jlimit (f0, (int) sm.size() - 1, juce::jmin (w.end - 64, w.start + (int) (0.14 * sr)) / hop);
            float localPeak = 0; for (int f = f0; f <= juce::jlimit (f0, (int) sm.size() - 1, w.end / hop); ++f) localPeak = juce::jmax (localPeak, sm[(size_t) f]);
            const float thr = juce::jmax (localPeak * 0.012f, peakAll * 0.006f);
            int f = f0;
            while (f < f1 && sm[(size_t) f] < thr) ++f;
            if (f > f0 && f < f1) w.start = juce::jmax (w.start, f * hop - pre);
        }
    }
    words[0].start = juce::jmax (0, words[0].start - (int) (0.002 * sr));

    const int smallGap = (int) (0.090 * sr);
    const int tailPad  = (int) (0.045 * sr);
    for (size_t i = 0; i < words.size(); ++i)
    {
        const int next = (i + 1 < words.size()) ? words[i + 1].start : n;
        if (next - words[i].end <= smallGap) words[i].end = next;                 // parole legate: fino all'attacco della successiva
        else                                 words[i].end = juce::jmin (next, words[i].end + tailPad);
        if (words[i].end <= words[i].start + 32) words[i].end = juce::jmin (n, words[i].start + 64);
    }
    // l'ultima parola prende tutta la sua coda
    {
        auto& w = words.back();
        float peak = 0; for (auto e : sm) peak = juce::jmax (peak, e);
        int f = juce::jlimit (0, (int) sm.size() - 1, w.end / hop);
        while (f < (int) sm.size() - 1 && sm[(size_t) f] > peak * 0.01f) ++f;
        w.end = juce::jlimit (w.start + 64, n, juce::jmin (n, f * hop + (int) (0.06 * sr)));
    }
}

/** Di quanto (in secondi) i tempi dichiarati sono in anticipo o in ritardo rispetto all'audio.
    Si confronta "dove dovrebbe esserci voce" con "dove c'è davvero": le pause fra le frasi fanno da riferimento. */
static double alignmentOffset (const Alignment& al, const juce::AudioBuffer<float>& mono, double sr)
{
    const int hop = juce::jmax (8, (int) (sr * 0.0025));
    auto env = audio::envelope (mono, hop);
    if (env.size() < 40 || ! al.isValid()) return 0.0;
    float peak = 0; for (auto e : env) peak = juce::jmax (peak, e);
    if (peak < 1.0e-5f) return 0.0;
    const int n = (int) env.size();
    std::vector<float> voiced ((size_t) n), mask ((size_t) n, -1.0f);
    for (int i = 0; i < n; ++i) voiced[(size_t) i] = env[(size_t) i] > peak * 0.04f ? 1.0f : -1.0f;

    // maschera dai tempi: +1 dentro le parole (i tag fra parentesi non contano)
    int depth = 0; bool any = false;
    for (int i = 0; i < al.chars.size(); ++i)
    {
        const auto c = al.chars[i].isEmpty() ? (juce::juce_wchar) ' ' : al.chars[i][0];
        if (c == '[') { ++depth; continue; }
        if (c == ']') { depth = juce::jmax (0, depth - 1); continue; }
        if (depth > 0 || ! isWordChar (c)) continue;
        const int a = (int) (al.starts[(size_t) i] * sr / hop), b = (int) (al.ends[(size_t) i] * sr / hop);
        for (int f = juce::jmax (0, a); f <= b && f < n; ++f) { mask[(size_t) f] = 1.0f; any = true; }
    }
    if (! any) return 0.0;
    // le pause brevi fra parole legate restano "voce": si chiudono i buchi sotto i 60 ms
    {
        const int close = (int) (0.06 * sr / hop);
        int lastOn = -1000;
        for (int f = 0; f < n; ++f)
            if (mask[(size_t) f] > 0) { if (f - lastOn <= close) for (int k = lastOn + 1; k < f; ++k) mask[(size_t) k] = 1.0f; lastOn = f; }
    }
    const int minLag = (int) (-0.06 * sr / hop), maxLag = (int) (0.16 * sr / hop);
    double best = -1.0e18; int bestLag = 0;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double sc = 0;
        for (int f = 0; f < n; ++f) { const int m = f - lag; sc += (double) voiced[(size_t) f] * (m >= 0 && m < n ? mask[(size_t) m] : -1.0f); }
        sc -= 0.0005 * std::abs (lag) * n;       // a parità, lo scarto più piccolo
        if (sc > best) { best = sc; bestLag = lag; }
    }
    return (double) bestLag * hop / sr;
}

//======================================================================================
Take::Ptr buildTake (const juce::MemoryBlock& data, const juce::String& hint, const Alignment* al,
                     const juce::String& text, juce::String& error)
{
    Take::Ptr t = new Take();
    double sr = 44100.0;
    if (! audio::decode (data, hint, t->audio, sr, error)) return nullptr;

    audio::resample (t->audio, sr, 48000.0);
    t->sampleRate = 48000.0;
    const double tsr = 48000.0;
    int n = t->audio.getNumSamples();
    const double codecShift = (al != nullptr && al->isValid()) ? alignmentOffset (*al, t->audio, tsr) : 0.0;
    auto* d = t->audio.getWritePointer (0);

    // via la continua
    { double m = 0; for (int i = 0; i < n; ++i) m += d[i]; m /= juce::jmax (1, n); for (int i = 0; i < n; ++i) d[i] -= (float) m; }

    float peak = t->audio.getMagnitude (0, 0, n);
    if (peak < 1.0e-4f) { error = "The voice came back silent. Try again."; return nullptr; }

    // taglio dei silenzi in testa e in coda
    const float thr = peak * 0.012f;
    int first = 0, last = n - 1;
    while (first < n && std::abs (d[first]) < thr) ++first;
    while (last > first && std::abs (d[last]) < thr) --last;
    const int lead = juce::jmax (0, first - (int) (0.012 * tsr));
    const int tail = juce::jmin (n, last + (int) (0.180 * tsr));
    const int len  = juce::jmax (256, tail - lead);
    juce::AudioBuffer<float> cut (1, len);
    cut.copyFrom (0, 0, t->audio, 0, lead, juce::jmin (len, n - lead));
    cut.applyGainRamp (0, 0, juce::jmin (len, 96), 0.0f, 1.0f);
    const int fo = juce::jmin (len, (int) (0.030 * tsr));
    cut.applyGainRamp (0, len - fo, fo, 1.0f, 0.0f);
    cut.applyGain (0.84f / peak);                                    // picco a circa -1.5 dBFS
    t->audio = std::move (cut);
    n = len;

    t->text = text;
    if (al != nullptr && al->isValid())
    {
        Alignment shifted = *al;
        const double off = (double) lead / tsr - codecShift;
        for (auto& s : shifted.starts) s -= off;
        for (auto& e : shifted.ends)   e -= off;
        t->words = wordsFromAlignment (shifted, tsr, n);
        t->wordsFromAlignment = t->words.size() >= 1;
    }
    if (t->words.empty())
    {
        t->words = wordsFromEnergy (t->audio, tsr, text);
        t->wordsFromAlignment = false;
    }
    snapWordsToValleys (t->words, t->audio, tsr);
    t->buildPhrases();
    t->createdMs = juce::Time::currentTimeMillis();
    t->id = juce::String::toHexString (juce::Random::getSystemRandom().nextInt (0x7fffffff)).paddedLeft ('0', 8);
    return t;
}

//======================================================================================
juce::File TakeStore::defaultFolder()
{
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("Black Loops").getChildFile ("TALKTOME").getChildFile ("Takes");
}

juce::String TakeStore::safeName (const juce::String& s)
{
    juce::String o;
    for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
    {
        auto c = *p;
        if (juce::CharacterFunctions::isLetterOrDigit (c) && c < 0x80) o << juce::String::charToString (c);
        else if ((c == ' ' || c == '-' || c == '_') && o.isNotEmpty() && ! o.endsWithChar ('_')) o << "_";
    }
    while (o.endsWithChar ('_')) o = o.dropLastCharacters (1);
    return o.isEmpty() ? juce::String ("take") : o.substring (0, 40);
}

bool TakeStore::writeWav (const juce::File& f, const juce::AudioBuffer<float>& buffer, double sr, juce::String& error)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
    if (auto* fos = dynamic_cast<juce::FileOutputStream*> (os.get()); fos == nullptr || fos->failedToOpen())
    {
        error = "Could not write to " + f.getParentDirectory().getFullPathName();
        return false;
    }
    juce::WavAudioFormat wav;
    auto opts = juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (buffer.getNumChannels()).withBitsPerSample (24);
    auto writer = wav.createWriterFor (os, opts);
    if (writer == nullptr) { error = "Could not create the WAV file."; return false; }
    const bool ok = writer->writeFromAudioSampleBuffer (buffer, 0, buffer.getNumSamples());
    writer.reset();
    if (! ok) error = "Could not write the WAV file (disk full?).";
    return ok;
}

bool TakeStore::save (Take& take, const juce::File& folder, juce::String& error)
{
    if (! folder.createDirectory()) { error = "Could not create the takes folder: " + folder.getFullPathName(); return false; }
    auto base = safeName (take.name) + "_" + take.id;
    auto f = folder.getChildFile (base + ".wav");
    if (! writeWav (f, take.audio, take.sampleRate, error)) return false;
    take.file = f;
    f.withFileExtension ("json").replaceWithText (juce::JSON::toString (take.toJson()));
    return true;
}

Take::Ptr TakeStore::load (const juce::File& wavFile)
{
    if (! wavFile.existsAsFile()) return nullptr;
    juce::MemoryBlock mb;
    if (! wavFile.loadFileAsData (mb)) return nullptr;
    Take::Ptr t = new Take();
    double sr = 48000.0; juce::String err;
    if (! audio::decode (mb, "wav", t->audio, sr, err)) return nullptr;
    audio::resample (t->audio, sr, 48000.0);
    t->sampleRate = 48000.0;
    t->file = wavFile;
    auto side = wavFile.withFileExtension ("json");
    if (side.existsAsFile())
        t->fromJson (juce::JSON::parse (side.loadFileAsString()));
    if (t->name.isEmpty()) t->name = wavFile.getFileNameWithoutExtension();
    if (t->id.isEmpty())   t->id = juce::String::toHexString (wavFile.getFullPathName().hashCode()).paddedLeft ('0', 8);
    for (auto& w : t->words) { w.start = juce::jlimit (0, t->length(), w.start); w.end = juce::jlimit (0, t->length(), w.end); }
    t->words.erase (std::remove_if (t->words.begin(), t->words.end(), [] (const Word& w) { return w.end <= w.start; }), t->words.end());
    if (t->words.empty())
    {
        t->words = wordsFromEnergy (t->audio, 48000.0, t->text);
        snapWordsToValleys (t->words, t->audio, 48000.0);
    }
    t->buildPhrases();
    return t;
}
}
