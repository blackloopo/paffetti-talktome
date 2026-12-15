#include "Takes.h"
#include <juce_audio_basics/juce_audio_basics.h>

namespace ttm
{
//======================================================================================
static bool isSentenceMark (juce::juce_wchar c) { return c == '.' || c == '!' || c == '?' || c == 0x2026 || c == 0x3002 || c == 0xFF01 || c == 0xFF1F || c == 0xFF0E; }
static bool isClauseMark   (juce::juce_wchar c) { return c == ',' || c == ';' || c == ':' || c == 0x2014 || c == 0x2013 || c == 0x3001 || c == 0xFF0C || c == 0xFF1B || c == 0xFF1A; }
/** punteggiatura e simboli "larghi" (giapponese, cinese) e virgolette tipografiche: non sono lettere */
static bool isWidePunct    (juce::juce_wchar c)
{
    if (c == 0x3005) return false;                                    // 々 (ripetizione) è una lettera
    return (c >= 0x3000 && c <= 0x303F) || (c >= 0xFF01 && c <= 0xFF0F) || (c >= 0xFF1A && c <= 0xFF20)
        || (c >= 0xFF3B && c <= 0xFF40) || (c >= 0xFF5B && c <= 0xFF65) || c == 0x2018 || (c >= 0x201A && c <= 0x201F)
        || c == 0x00AB || c == 0x00BB || c == 0x00BF || c == 0x00A1;   // « » ¿ ¡
}
/** ideogrammi e sillabari: lingue senza spazi fra le parole */
static bool isCJK          (juce::juce_wchar c)
{
    return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x3040 && c <= 0x30FF)
        || (c >= 0xFF66 && c <= 0xFF9F) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xAC00 && c <= 0xD7AF) || c == 0x3005;
}
static bool isWordChar     (juce::juce_wchar c) { return juce::CharacterFunctions::isLetterOrDigit (c) || (c > 0x7f && ! isWidePunct (c)); }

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
    auto pack = [] (const std::vector<Word>& src)
    {
        juce::Array<juce::var> ws;
        for (auto& w : src)
        {
            auto* wo = new juce::DynamicObject();
            wo->setProperty ("s", w.start); wo->setProperty ("e", w.end); wo->setProperty ("a", w.anchor); wo->setProperty ("t", w.text);
            wo->setProperty ("f", (w.sentenceEnd ? 1 : 0) | (w.clauseEnd ? 2 : 0) | (w.clear ? 4 : 0));
            if (w.line != 0) wo->setProperty ("l", w.line);
            if (speed::on (w.rate)) wo->setProperty ("r", (double) w.rate);
            ws.add (juce::var (wo));
        }
        return ws;
    };
    o->setProperty ("words", pack (words));
    if (! autoWords.empty()) o->setProperty ("autoWords", pack (autoWords));
    if (mixed())
    {
        juce::String sung;
        for (auto v : lineSung) sung << (v != 0 ? "1" : "0");
        o->setProperty ("sung", sung);
    }
    if (adlib) o->setProperty ("adlib", true);
    return juce::var (o);
}

void Take::fromJson (const juce::var& v)
{
    id = v["id"].toString();            name = v["name"].toString();
    text = v["text"].toString();        voiceName = v["voice"].toString();
    model = v["model"].toString();      style = v["style"].toString();
    createdMs = (juce::int64) v["created"];
    wordsFromAlignment = (bool) v["aligned"];
    auto unpack = [] (const juce::var& arrVar, std::vector<Word>& dst)
    {
        dst.clear();
        if (auto* arr = arrVar.getArray())
            for (auto& wv : *arr)
            {
                Word w; w.start = (int) wv["s"]; w.end = (int) wv["e"]; w.text = wv["t"].toString();
                const int f = (int) wv["f"]; w.sentenceEnd = (f & 1) != 0; w.clauseEnd = (f & 2) != 0; w.clear = (f & 4) != 0;
                w.anchor = wv.hasProperty ("a") ? juce::jlimit (w.start, juce::jmax (w.start, w.end - 1), (int) wv["a"]) : -1;
                w.line = wv.hasProperty ("l") ? juce::jmax (0, (int) wv["l"]) : 0;
                w.rate = wv.hasProperty ("r") ? speed::word ((float) (double) wv["r"]) : 1.0f;
                if (w.end > w.start) dst.push_back (w);
            }
    };
    unpack (v["words"], words);
    unpack (v["autoWords"], autoWords);
    lineSung.clear();
    { const auto sung = v["sung"].toString(); for (int i = 0; i < sung.length(); ++i) lineSung.push_back (sung[i] == '1' ? 1 : 0); }
    adlib = (bool) v["adlib"];
    updateRated();
}

//======================================================================================
// A QUALE RIGA APPARTIENE OGNI PAROLA
// Le parole del take e le righe del copione si accoppiano contando le lettere (e i caratteri giapponesi / cinesi):
// la parola sta sulla riga in cui cade la sua prima lettera. I suoni dei tag ("(laughs)") restano sulla riga in corso.
//======================================================================================
static int lettersIn (const juce::String& s)
{
    int n = 0, depth = 0;
    for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        if (c == '[') { ++depth; continue; }
        if (c == ']') { depth = juce::jmax (0, depth - 1); continue; }
        if (depth == 0 && isWordChar (c)) ++n;
    }
    return n;
}

void assignLines (Take& t, const juce::StringArray& lines)
{
    for (auto& w : t.words) w.line = 0;
    if (lines.size() < 2 || t.words.empty()) return;
    std::vector<int> upTo;                      // lettere fino alla fine di ogni riga
    int total = 0;
    for (auto& l : lines) { total += lettersIn (l); upTo.push_back (total); }
    if (total <= 0) return;
    int wordLetters = 0;
    for (auto& w : t.words) if (! w.text.startsWithChar ('(')) wordLetters += lettersIn (w.text);
    // se il take ha perso o aggiunto qualche lettera rispetto al testo, si va in proporzione
    const double k = wordLetters > 0 ? (double) total / (double) wordLetters : 1.0;
    int seen = 0, line = 0;
    for (auto& w : t.words)
    {
        const bool sound = w.text.startsWithChar ('(');
        const double at = ((double) seen + 0.5) * k;          // dove cade la prima lettera della parola
        if (! sound) while (line + 1 < (int) upTo.size() && at >= (double) upTo[(size_t) line]) ++line;
        w.line = line;
        if (! sound) seen += lettersIn (w.text);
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

    std::unique_ptr<juce::AudioFormatReader> reader;
   #if JUCE_USE_MP3AUDIOFORMAT
    if (hint.startsWith ("mp3"))
    {
        // l'mp3 di ElevenLabs si legge sempre con lo stesso decoder (quello di JUCE), su ogni sistema: così il suo
        // ritardo è noto e fisso (1105 campioni) e i tempi delle parole tornano. Il decoder del Mac ne avrebbe un altro.
        juce::MP3AudioFormat mp3;
        reader.reset (mp3.createReaderFor (new juce::MemoryInputStream (data, false), true));
    }
   #endif
    if (reader == nullptr)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        reader.reset (fm.createReaderFor (std::make_unique<juce::MemoryInputStream> (data, false)));
    }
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
/** Un tag fra parentesi che produce un suono (una risata, un sospiro) e non uno stile di lettura. */
static bool isSoundTag (const juce::String& tagText)
{
    static const char* const stems[] = { "laugh", "chuckl", "giggl", "snicker", "sigh", "exhal", "inhal", "gasp", "cough", "throat", "sob",
                                         "moan", "groan", "grunt", "snort", "sniff", "yawn", "gulp", "whistl", "applau", "clap", "scoff", "tsk" };
    static const char* const whole[] = { "cry", "cries", "crying", "hum", "hums", "humming" };
    juce::StringArray toks;
    toks.addTokens (tagText.toLowerCase(), " ,.;:-_/", "");
    for (auto& t : toks)
    {
        if (t.isEmpty()) continue;
        for (auto* st : stems) if (t.startsWith (st)) return true;
        for (auto* w : whole)  if (t == w) return true;
        if (t.startsWith ("breath") && t != "breathy") return true;
    }
    return false;
}

std::vector<DeclaredWord> declaredWords (const Alignment& al)
{
    std::vector<DeclaredWord> out;
    if (! al.isValid()) return out;

    int depth = 0;
    bool open = false, hasChar = false;
    DeclaredWord cur;
    juce::String tagText; double tagStart = 0;

    auto flush = [&]
    {
        if (open && hasChar && cur.end > cur.start + 0.012) out.push_back (cur);
        open = false; hasChar = false; cur = DeclaredWord();
    };

    for (int i = 0; i < al.chars.size(); ++i)
    {
        const auto& s = al.chars[i];
        const double a = al.starts[(size_t) i], b = al.ends[(size_t) i];

        // nei dialoghi: qui comincia la battuta di un'altra voce
        if (i > 0 && std::find (al.lineStarts.begin(), al.lineStarts.end(), i) != al.lineStarts.end())
        {
            flush();
            if (! out.empty()) { out.back().sentenceEnd = true; out.back().clauseEnd = false; }
        }

        for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            if (c == '[') { flush(); if (++depth == 1) { tagText.clear(); tagStart = a; } continue; }
            if (c == ']')
            {
                depth = juce::jmax (0, depth - 1);
                if (depth == 0 && isSoundTag (tagText) && b > tagStart + 0.05)
                {
                    DeclaredWord w; w.text = "(" + tagText.trim() + ")"; w.start = tagStart; w.end = b; w.sound = true;
                    out.push_back (w);
                }
                continue;
            }
            if (depth > 0) { tagText << juce::String::charToString (c); continue; }

            if (juce::CharacterFunctions::isWhitespace (c)) { flush(); continue; }

            if (isCJK (c))
            {
                // giapponese, cinese, coreano: ogni carattere è un pezzo, poi i pezzi corti si uniscono (sotto)
                flush();
                open = true; hasChar = true; cur.start = a; cur.end = b; cur.cjk = true;
                cur.text = juce::String::charToString (c);
                flush();
                continue;
            }

            const bool wc = isWordChar (c);
            const bool joiner = (c == '\'' || c == 0x2019 || c == '-');
            if (wc || (joiner && hasChar))
            {
                open = true;
                if (! hasChar) { hasChar = true; cur.start = a; cur.end = b; }
                else           cur.end = juce::jmax (cur.end, b);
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

    // i caratteri CJK vicini si uniscono finché il pezzo dura almeno 170 ms (circa una sillaba piena, due more in
    // giapponese); mai oltre una pausa o un segno di punteggiatura
    std::vector<DeclaredWord> merged;
    for (auto& w : out)
    {
        if (! merged.empty())
        {
            auto& m = merged.back();
            if (m.cjk && w.cjk && ! m.sentenceEnd && ! m.clauseEnd && (m.end - m.start) < 0.17 && (w.start - m.end) < 0.08)
            {
                m.text << w.text; m.end = juce::jmax (m.end, w.end);
                m.sentenceEnd = w.sentenceEnd; m.clauseEnd = w.clauseEnd;
                continue;
            }
        }
        merged.push_back (w);
    }
    out.swap (merged);

    if (! out.empty()) out.back().sentenceEnd = true;
    return out;
}

std::vector<Word> wordsFromAlignment (const Alignment& al, double sr, int numSamples)
{
    std::vector<Word> out;
    for (auto& d : declaredWords (al))
    {
        if (d.sound) continue;
        Word w; w.text = d.text; w.sentenceEnd = d.sentenceEnd; w.clauseEnd = d.clauseEnd;
        w.start = juce::jlimit (0, numSamples, (int) std::lround (d.start * sr));
        w.end   = juce::jlimit (0, numSamples, (int) std::lround (d.end * sr));
        w.anchor = w.start;
        if (w.end > w.start + 32) out.push_back (w);
    }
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
        int cjkInToken = 0;
        for (auto p = r.getCharPointer(); ! p.isEmpty(); ++p)
        {
            auto c = *p;
            if (isCJK (c))
            {
                // senza tempi: due caratteri per pezzo
                if (w.text.isNotEmpty() && (cjkInToken == 0 || cjkInToken >= 2)) { toks.push_back (w); w = Word(); cjkInToken = 0; }
                w.text << juce::String::charToString (c); ++cjkInToken;
                continue;
            }
            if (cjkInToken > 0 && isWordChar (c)) { toks.push_back (w); w = Word(); cjkInToken = 0; }
            if (isWordChar (c) || ((c == '\'' || c == 0x2019 || c == '-') && w.text.isNotEmpty())) w.text << juce::String::charToString (c);
            else if (isSentenceMark (c)) { if (w.text.isNotEmpty()) { w.sentenceEnd = true; w.clauseEnd = false; } else if (! toks.empty()) toks.back().sentenceEnd = true; }
            else if (isClauseMark (c))   { if (w.text.isNotEmpty()) { if (! w.sentenceEnd) w.clauseEnd = true; } else if (! toks.empty() && ! toks.back().sentenceEnd) toks.back().clauseEnd = true; }
            if (cjkInToken > 0 && (isSentenceMark (c) || isClauseMark (c))) { toks.push_back (w); w = Word(); cjkInToken = 0; }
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

//======================================================================================
// LA MAPPA DELLE PAROLE
//
// I tempi che ElevenLabs dichiara sono approssimativi: stanno vicino all'attacco della vocale, non
// all'inizio vero della parola (una "s" lunga può cominciare due decimi prima), e nei dialoghi le
// pause fra le voci non tornano. Qui si parte dal suono: dove c'è voce e dove c'è silenzio (le
// "isole"), quali parole stanno in quale isola, e per ogni parola tre punti:
//   inizio   – dove comincia davvero a suonare (consonante compresa)
//   appoggio – dove attacca la voce piena: è il punto che va messo sul beat
//   fine
//======================================================================================
Profile makeProfile (const juce::AudioBuffer<float>& mono, double sr)
{
    Profile p;
    const int n = mono.getNumSamples();
    const int hop = juce::jmax (16, (int) std::lround (sr * 0.005));
    p.hop = (double) hop / sr;
    if (n < hop) return p;
    auto* d = mono.getReadPointer (0);
    const double a = 1.0 - std::exp (-2.0 * juce::MathConstants<double>::pi * 900.0 / sr);
    double y1 = 0, y2 = 0;
    p.bb.reserve ((size_t) (n / hop)); p.lo.reserve ((size_t) (n / hop));
    for (int i = 0; i + hop <= n; i += hop)
    {
        double s = 0, sl = 0;
        for (int k = 0; k < hop; ++k)
        {
            const double x = d[i + k];
            y1 += a * (x - y1); y2 += a * (y1 - y2);
            s += x * x; sl += y2 * y2;
        }
        p.bb.push_back ((float) std::sqrt (s / hop));
        p.lo.push_back ((float) std::sqrt (sl / hop));
    }
    return p;
}

namespace
{
struct Island { int a = 0, b = 0; };
struct Group  { int j0 = 0, j1 = 0, w0 = 0, w1 = 0; };

std::vector<float> smooth3 (const std::vector<float>& x)
{
    const int n = (int) x.size();
    std::vector<float> o ((size_t) n);
    for (int i = 0; i < n; ++i)
        o[(size_t) i] = (x[(size_t) juce::jmax (0, i - 1)] + x[(size_t) i] + x[(size_t) juce::jmin (n - 1, i + 1)]) / 3.0f;
    return o;
}

float percentile (std::vector<float> v, double p)
{
    if (v.empty()) return 0.0f;
    std::sort (v.begin(), v.end());
    return v[(size_t) juce::jlimit (0, (int) v.size() - 1, (int) (p * (double) (v.size() - 1)))];
}

float maxOf (const std::vector<float>& v, int a, int b)      // [a, b)
{
    float m = 0.0f;
    a = juce::jmax (0, a); b = juce::jmin ((int) v.size(), b);
    for (int i = a; i < b; ++i) m = juce::jmax (m, v[(size_t) i]);
    return m;
}

int argMin (const std::vector<float>& v, int a, int b)       // [a, b]
{
    a = juce::jlimit (0, (int) v.size() - 1, a); b = juce::jlimit (a, (int) v.size() - 1, b);
    int best = a;
    for (int i = a; i <= b; ++i) if (v[(size_t) i] < v[(size_t) best]) best = i;
    return best;
}

std::vector<Island> findIslands (const std::vector<float>& bb, double hop, float& thr, float& ref)
{
    std::vector<Island> isl;
    thr = 0; ref = 0;
    const float peak = maxOf (bb, 0, (int) bb.size());
    if (peak <= 0.0f) return isl;
    std::vector<float> loud;
    for (auto v : bb) if (v > peak * 0.02f) loud.push_back (v);
    ref = loud.empty() ? peak : percentile (loud, 0.9);
    const float floor = percentile (bb, 0.10);
    thr = juce::jmin (juce::jmax (ref * 0.0125f, floor * 2.2f), ref * 0.06f);
    const int gap = (int) std::lround (0.130 / hop);
    int a = -1, last = -1;
    for (int i = 0; i < (int) bb.size(); ++i)
    {
        if (bb[(size_t) i] > thr) { if (a < 0) a = i; last = i; }
        else if (a >= 0 && i - last >= gap) { isl.push_back ({ a, last + 1 }); a = -1; }
    }
    if (a >= 0) isl.push_back ({ a, last + 1 });
    std::vector<Island> keep;
    for (auto& x : isl)
        if ((double) (x.b - x.a) * hop >= 0.04 || maxOf (bb, x.a, x.b) > ref * 0.25f) keep.push_back (x);
    return keep;
}

/** A ogni isola un gruppo di parole consecutive (anche nessuna: un respiro, un rumore). */
std::vector<Group> assignWords (const std::vector<DeclaredWord>& words, const std::vector<Island>& isl, double hop)
{
    const int N = (int) words.size(), M = (int) isl.size();
    std::vector<Group> groups;
    if (N == 0 || M == 0) return groups;
    const double INF = 1.0e18;
    std::vector<double> A ((size_t) M), B ((size_t) M);
    for (int j = 0; j < M; ++j) { A[(size_t) j] = isl[(size_t) j].a * hop; B[(size_t) j] = isl[(size_t) j].b * hop; }
    const int W = N + 1;
    std::vector<double> dp ((size_t) ((M + 1) * W), INF), off ((size_t) ((M + 1) * W), 0.0);
    std::vector<int> backJ ((size_t) ((M + 1) * W), -1), backI ((size_t) ((M + 1) * W), -1);
    auto at = [W] (int j, int i) { return (size_t) (j * W + i); };
    dp[at (0, 0)] = 0.0;

    auto splitCost = [&] (int k)        // un confine di isola dopo la parola k (1..N)
    {
        if (k >= N) return 0.0;
        const auto& w = words[(size_t) (k - 1)];
        if (w.sentenceEnd) return 0.0;
        if (w.clauseEnd)   return 0.03;
        return (words[(size_t) k].start - w.end) > 0.25 ? 0.02 : 0.16;
    };

    for (int j = 0; j <= M; ++j)
        for (int i = 0; i <= N; ++i)
        {
            const double cur = dp[at (j, i)];
            if (cur >= INF) continue;
            if (j < M)
            {
                const double c = cur + 0.05 + 0.6 * (B[(size_t) j] - A[(size_t) j]);
                if (c < dp[at (j + 1, i)]) { dp[at (j + 1, i)] = c; off[at (j + 1, i)] = off[at (j, i)]; backJ[at (j + 1, i)] = j; backI[at (j + 1, i)] = i; }
            }
            for (int m = 1; m <= 2; ++m)
            {
                if (j + m > M) break;
                double extra = 0.0;
                if (m == 2)
                {
                    const double g = A[(size_t) (j + 1)] - B[(size_t) j];
                    if (g > 0.35) break;
                    extra = 0.03 + 0.5 * g;
                }
                const double a = A[(size_t) j], b = B[(size_t) (j + m - 1)], D = b - a;
                double join = 0.0;
                for (int k = i + 1; k <= N; ++k)
                {
                    if (k - 2 >= i)
                    {
                        // la pausa dichiarata fra le parole k-2 e k-1 (dentro il gruppo) che l'audio non mostra
                        const auto& w = words[(size_t) (k - 2)];
                        const double gapd = words[(size_t) (k - 1)].start - w.end;
                        if (w.sentenceEnd) join += 0.04;
                        if (gapd > 0.30)   join += 0.5 * (gapd - 0.30);
                    }
                    const double S = words[(size_t) (k - 1)].end - words[(size_t) i].start;
                    if (S > D + 1.5) break;
                    const double cd = S > D + 0.08 ? 2.5 * (S - D - 0.08) : 0.35 * juce::jmax (0.0, D - S - 0.30);
                    const double no = a - words[(size_t) i].start;
                    const double co = 0.4 * juce::jmin (1.0, juce::jmax (0.0, std::abs (no - off[at (j, i)]) - 0.12));
                    const double c = cur + extra + cd + co + splitCost (k) + join;
                    if (c < dp[at (j + m, k)]) { dp[at (j + m, k)] = c; off[at (j + m, k)] = no; backJ[at (j + m, k)] = j; backI[at (j + m, k)] = i; }
                }
            }
        }

    if (dp[at (M, N)] >= INF) { groups.push_back ({ 0, M - 1, 0, N - 1 }); return groups; }
    int j = M, i = N;
    while (! (j == 0 && i == 0))
    {
        const int pj = backJ[at (j, i)], pi = backI[at (j, i)];
        if (pj < 0) break;
        if (pi < i) groups.push_back ({ pj, j - 1, pi, i - 1 });
        j = pj; i = pi;
    }
    std::reverse (groups.begin(), groups.end());
    return groups;
}

juce::String lettersOf (const juce::String& word)
{
    juce::String o;
    const auto lower = word.toLowerCase();
    for (auto p = lower.getCharPointer(); ! p.isEmpty(); ++p)
        if (juce::CharacterFunctions::isLetter (*p)) o << juce::String::charToString (*p);
    return o;
}
bool startsUnvoiced (const juce::String& w) { return w.isNotEmpty() && juce::String ("sfhckptqxjzv").containsChar (w[0]); }      // comincia con un soffio o uno scoppio
bool endsUnvoiced (const juce::String& w)
{
    if (w.isEmpty()) return false;
    if (juce::String ("sfkptxz").containsChar (w.getLastCharacter())) return true;
    for (auto* e : { "ce", "se", "fe", "ke", "pe", "te", "th", "sh", "ch", "ge", "ze" }) if (w.endsWith (e)) return true;
    return false;
}
bool startsSCluster (const juce::String& w) { return w.length() >= 2 && w[0] == 's' && juce::String ("tpkcq").containsChar (w[1]); }

/** Gli attacchi di voce fra i frame a e b: la banda bassa sale di almeno 6 dB in 30 ms e arriva
    a un quarto del suo massimo lì vicino (una vocale, o una consonante sonora). */
std::vector<int> voiceOnsets (const std::vector<float>& bb, const std::vector<float>& lo, int a, int b, double hop, float ref)
{
    std::vector<int> ev;
    const int n = (int) bb.size();
    auto F = [hop] (double t) { return (int) std::lround (t / hop); };
    const int k150 = F (0.15), k40 = F (0.04), k25 = F (0.025), k60 = F (0.06);
    for (int f = juce::jmax (0, a); f < juce::jmin (n, b); ++f)
    {
        const float pk = maxOf (lo, f, f + k150);
        const float before = maxOf (lo, juce::jmax (0, f - k40), juce::jmax (1, f - k25 + 1));
        float ratio = 0.0f;
        for (int g = f; g < juce::jmin (n, f + 3); ++g) ratio = juce::jmax (ratio, lo[(size_t) g] / juce::jmax (bb[(size_t) g], 1.0e-9f));
        if (pk > 0.0f && lo[(size_t) f] >= 0.25f * pk && pk > 0.03f * ref && before < 0.5f * lo[(size_t) f] && ratio >= 0.4f)
            if (ev.empty() || f - ev.back() > k60) ev.push_back (f);
    }
    return ev;
}
}

std::vector<Word> mapWords (const std::vector<DeclaredWord>& words, const Profile& prof, double sr, int numSamples)
{
    std::vector<Word> out;
    const int n = (int) prof.bb.size();
    if (words.empty() || n < 8 || prof.lo.size() != prof.bb.size()) return out;
    const double hop = prof.hop;
    const auto bb = smooth3 (prof.bb), lo = smooth3 (prof.lo);
    float thr = 0, ref = 0;
    const auto isl = findIslands (bb, hop, thr, ref);
    const auto groups = assignWords (words, isl, hop);
    if (groups.empty()) return out;
    auto F = [hop] (double t) { return (int) std::lround (t / hop); };
    const int hopS = juce::jmax (1, (int) std::lround (hop * sr));

    for (auto& g : groups)
    {
        const int a = isl[(size_t) g.j0].a, b = isl[(size_t) g.j1].b;
        const double A = a * hop, Bt = b * hop;
        const int nxt = g.j1 + 1 < (int) isl.size() ? isl[(size_t) (g.j1 + 1)].a : n;
        const int K = g.w1 - g.w0 + 1;
        auto W = [&] (int q) -> const DeclaredWord& { return words[(size_t) (g.w0 + q)]; };

        // i tempi dichiarati, portati dentro l'isola (si correggono solo gli scarti grossi)
        const double s0 = W (0).start;
        const double e1 = W (K - 1).start + juce::jmin (0.25, W (K - 1).end - W (K - 1).start);
        const double shift = s0 < A - 0.15 ? (A - s0) : (s0 > A + 0.45 ? (A + 0.30) - s0 : 0.0);
        double scale = 1.0;
        if (e1 + shift > Bt + 0.15 && e1 > s0) scale = juce::jmax (0.5, (Bt + 0.05 - (s0 + shift)) / (e1 - s0));
        std::vector<double> ds ((size_t) K), de ((size_t) K);
        for (int q = 0; q < K; ++q)
        {
            ds[(size_t) q] = s0 + shift + (W (q).start - s0) * scale;
            de[(size_t) q] = s0 + shift + (W (q).end - s0) * scale;
        }

        const auto ev = voiceOnsets (bb, lo, a, b, hop, ref);

        // l'appoggio di ogni parola: l'attacco di voce più vicino al tempo dichiarato
        std::vector<int> anchors ((size_t) K), starts ((size_t) K);
        std::vector<bool> clear ((size_t) K, false);
        int prevAnchor = a - 100;
        for (int q = 0; q < K; ++q)
        {
            int best = -1;
            if (! W (q).sound)
            {
                if (q == 0 && std::abs (shift) > 1.0e-9)
                {
                    for (auto f : ev) if (f <= F (A + 0.30)) { best = f; break; }
                }
                else
                {
                    // un attacco che cade dentro la parola prima (per come è dichiarata) è una sua sillaba, non questa parola
                    const int f0 = q == 0 ? a : juce::jmax (F (ds[(size_t) q] - 0.20), F (de[(size_t) (q - 1)] - 0.03), prevAnchor + F (0.06));
                    const int f1 = q == 0 ? F (juce::jmax (ds[(size_t) q], A) + 0.14) : F (ds[(size_t) q] + 0.14);
                    double bd = 1.0e9;
                    for (auto f : ev)
                        if (f >= f0 && f <= f1)
                        {
                            const double d = std::abs (f * hop - (ds[(size_t) q] + 0.03));
                            if (d < bd) { bd = d; best = f; }
                        }
                }
            }
            if (best >= 0) { anchors[(size_t) q] = best; clear[(size_t) q] = true; }
            else           anchors[(size_t) q] = juce::jmin (juce::jmax (F (ds[(size_t) q]), juce::jmax (a, prevAnchor + F (0.04))), b - 1);
            prevAnchor = anchors[(size_t) q];
        }

        // la prima parola del gruppo: dall'attacco dell'isola. Tornando indietro dall'appoggio ci si ferma
        // al primo silenzio di almeno 50 ms (un colpo di labbra o un respiro staccato restano fuori)
        int first = juce::jmax (0, a - 1);
        if (anchors[0] > a)
        {
            int f = anchors[0], quiet = 0;
            while (f > a)
            {
                --f;
                quiet = bb[(size_t) f] <= thr ? quiet + 1 : 0;
                if (quiet * hop >= 0.05) { first = f + quiet - 1; break; }
            }
            if ((anchors[0] - first) * hop > 0.35) first = argMin (bb, anchors[0] - F (0.35), anchors[0] - 1);
        }
        starts[0] = first;

        for (int q = 1; q < K; ++q)
        {
            const int pa = anchors[(size_t) (q - 1)], ca = anchors[(size_t) q];
            // i tempi dichiarati sono quasi sempre in ritardo sull'inizio vero (fino a 2 decimi), quasi mai in anticipo:
            // si cerca indietro fino a 220 ms; avanti solo se manca un appoggio chiaro, e di poco
            const int r0 = juce::jmax (pa + F (0.04), F (ds[(size_t) q] - 0.22));
            const int r1 = clear[(size_t) q] ? ca - 1 : juce::jmin (b - 2, F (ds[(size_t) q] + 0.04));
            int bound = -1;
            const auto cw = lettersOf (W (q).text), pw = lettersOf (W (q - 1).text);
            const bool lexical = ! W (q).sound && ! W (q - 1).sound;

            if (r1 > r0)
            {
                // 1) un silenzio vero fra le due parole (la chiusura di una t, di una p, di una k)
                int cand = -1; double cs = -1.0e9;
                for (int f = juce::jmax (1, r0); f <= r1; ++f)
                    if (bb[(size_t) f] <= bb[(size_t) (f - 1)] && bb[(size_t) f] <= bb[(size_t) juce::jmin (n - 1, f + 1)])
                    {
                        const float side = juce::jmin (maxOf (bb, pa, f + 1), maxOf (bb, f, juce::jmax (ca, f) + F (0.06)));
                        if (side > 0.0f && bb[(size_t) f] <= 0.30f * side)
                        {
                            const double depth = juce::jmin (30.0, 20.0 * std::log10 ((double) side / juce::jmax ((double) bb[(size_t) f], 1.0e-6)));   // oltre i 30 dB un silenzio vale l'altro
                            const double sc = depth - 40.0 * std::abs (f * hop - ds[(size_t) q]);
                            if (sc > cs) { cs = sc; cand = f; }
                        }
                    }
                if (cand >= 0)
                {
                    const float lim = juce::jmax (2.0f * bb[(size_t) cand], thr);
                    int f = cand;
                    while (f < r1 && bb[(size_t) (f + 1)] <= lim) ++f;
                    bound = f;
                    if (lexical && startsSCluster (cw) && (ca - cand) * hop < 0.14)
                    {
                        // "st", "sp", "sk": quel silenzio sta dentro la parola, si torna all'inizio della s
                        int e = cand;
                        while (e > pa + 1 && bb[(size_t) e] <= lim) --e;
                        int h = e;
                        while (h > pa + 1 && bb[(size_t) (h - 1)] > thr && lo[(size_t) (h - 1)] < 0.30f * bb[(size_t) (h - 1)] && (e - h) * hop < 0.30) --h;
                        if ((e - h) * hop >= 0.03) bound = h;
                    }
                    else if (lexical && endsUnvoiced (pw) && ! startsUnvoiced (cw))
                    {
                        // "it's not", "bass in": dopo quel silenzio c'è ancora il soffio forte che chiude la parola prima
                        // (una s, il rilascio di una t); la parola nuova, che attacca con la voce, comincia dove il soffio finisce
                        auto hiss = [&] (int k) { return bb[(size_t) k] > 3.0f * thr && lo[(size_t) k] < 0.126f * bb[(size_t) k]; };
                        int runEnd = -1, runLen = 0, cur = 0;
                        for (int k = bound + 1; k < ca; ++k)
                        {
                            if (hiss (k)) { ++cur; if (cur * hop >= 0.04) { runEnd = k; runLen = cur; } }
                            else cur = 0;
                        }
                        juce::ignoreUnused (runLen);
                        if (runEnd >= 0 && (ca - runEnd) * hop <= 0.09) bound = juce::jmin (ca, runEnd + 1);
                    }
                }
            }
            if (bound < 0)
            {
                // 2) parlato legato: il soffio (s, f, t...) che precede l'appoggio di chi è?
                auto unv = [&] (int f) { return bb[(size_t) f] > thr && lo[(size_t) f] < 0.30f * bb[(size_t) f]; };
                int e = ca - 1, skipped = 0;
                while (e > pa + 1 && ! unv (e) && skipped < 3) { --e; ++skipped; }
                if (lexical && e > 0 && unv (e))
                {
                    int h = e;
                    while (h > pa + 1 && unv (h - 1) && (e - h) * hop < 0.30) --h;
                    const bool us = startsUnvoiced (cw), ue = endsUnvoiced (pw);
                    if ((e - h + 1) * hop >= 0.025)
                    {
                        if (us && ! ue)      bound = h;
                        else if (ue && ! us) bound = e + 1;
                        else if (us && ue)
                        {
                            const double mid = 0.5 * (h + e); double bv = 1.0e18;
                            for (int f = h; f <= e; ++f)
                            {
                                const double v = (double) bb[(size_t) f] * (1.0 + 0.5 * std::abs (f - mid) / juce::jmax (1, e - h));
                                if (v < bv) { bv = v; bound = f; }
                            }
                        }
                    }
                }
                if (bound < 0)
                {
                    // 3) nessun appiglio: il tempo dichiarato, nel punto più quieto lì attorno
                    int f = F (ds[(size_t) q]);
                    if (clear[(size_t) q]) f = juce::jmin (juce::jmax (f, ca - F (0.09)), ca - F (0.02));
                    f = juce::jmin (juce::jmax (f, pa + F (0.04)), ca - 1);
                    const int w = F (0.02);
                    bound = argMin (bb, juce::jmax (pa + 1, f - w), juce::jmin (ca, f + w));
                }
            }
            if (! clear[(size_t) q]) anchors[(size_t) q] = juce::jmax (ca, juce::jmin (bound, b - 1));
            starts[(size_t) q] = juce::jmin (juce::jmax (bound, starts[(size_t) (q - 1)] + 2), juce::jmax (starts[(size_t) (q - 1)] + 2, anchors[(size_t) q]));
        }

        for (int q = 0; q < K; ++q)
        {
            const int end = q + 1 < K ? starts[(size_t) (q + 1)] : juce::jmin (b + F (0.06), juce::jmax (b, (b + nxt) / 2), n);
            Word w;
            w.text = W (q).text; w.sentenceEnd = W (q).sentenceEnd; w.clauseEnd = W (q).clauseEnd;
            w.start  = juce::jlimit (0, numSamples, starts[(size_t) q] * hopS);
            w.end    = juce::jlimit (0, numSamples, end * hopS);
            w.anchor = juce::jlimit (w.start, juce::jmax (w.start, w.end - 1), juce::jmax (anchors[(size_t) q], starts[(size_t) q]) * hopS);
            w.clear  = clear[(size_t) q];
            if (w.end > w.start + 32) out.push_back (w);
        }
    }
    if (! out.empty()) out.back().sentenceEnd = true;
    return out;
}

void findAnchors (std::vector<Word>& words, const Profile& prof, double sr)
{
    const int n = (int) prof.bb.size();
    for (auto& w : words) { w.anchor = w.start; w.clear = false; }
    if (words.empty() || n < 8 || prof.lo.size() != prof.bb.size()) return;
    const double hop = prof.hop;
    const auto bb = smooth3 (prof.bb), lo = smooth3 (prof.lo);
    float thr = 0, ref = 0;
    findIslands (bb, hop, thr, ref);
    const int hopS = juce::jmax (1, (int) std::lround (hop * sr));
    for (auto& w : words)
    {
        const int a = w.start / hopS, b = juce::jmin (w.end / hopS, a + (int) std::lround (0.30 / hop));
        const auto ev = voiceOnsets (bb, lo, a, b, hop, ref);
        if (! ev.empty()) { w.anchor = juce::jlimit (w.start, juce::jmax (w.start, w.end - 1), ev.front() * hopS); w.clear = true; }
    }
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
    // l'mp3 di ElevenLabs (LAME) esce dal decoder 1105 campioni dopo: i tempi dichiarati vanno spostati di altrettanto
    const double codecDelay = hint.startsWith ("mp3") ? 1105.0 / juce::jmax (8000.0, sr) : 0.0;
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
    const auto profile = makeProfile (t->audio, tsr);
    if (al != nullptr && al->isValid())
    {
        auto decl = declaredWords (*al);
        const double off = (double) lead / tsr - codecDelay;
        for (auto& dw : decl) { dw.start -= off; dw.end -= off; }
        t->words = mapWords (decl, profile, tsr, n);
        t->wordsFromAlignment = t->words.size() >= 1;
    }
    if (t->words.empty())
    {
        t->words = wordsFromEnergy (t->audio, tsr, text);
        t->wordsFromAlignment = false;
        snapWordsToValleys (t->words, t->audio, tsr);
        findAnchors (t->words, profile, tsr);
    }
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
    bool needAnchors = false;
    for (auto& w : t->words) needAnchors = needAnchors || w.anchor < 0;          // take salvati da una versione senza appoggi
    if (t->words.empty())
    {
        t->words = wordsFromEnergy (t->audio, 48000.0, t->text);
        snapWordsToValleys (t->words, t->audio, 48000.0);
        needAnchors = true;
    }
    if (needAnchors) findAnchors (t->words, makeProfile (t->audio, 48000.0), 48000.0);
    for (auto& w : t->words) w.anchor = juce::jlimit (w.start, juce::jmax (w.start, w.end - 1), w.anchor);
    t->buildPhrases();
    return t;
}
}
