// Banco di prova (solo per le verifiche, non entra nel plugin):
//   TTMTest <cartella-uscita> [--mock]     con --mock usa il finto server avviato su TALKTOME_API_BASE
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/Melody.h"
#include "../Source/Styles.h"
#include "../Source/VoiceTypes.h"

using namespace ttm;

static int fails = 0;
static void check (bool cond, const juce::String& msg)
{
    if (! cond) ++fails;
    std::cout << (cond ? "  ok   " : "  FAIL ") << msg << std::endl;
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

/** Lo stato salvato nel progetto di Live, come testo. MemoryBlock::toString() non va bene: si ferma al primo byte a
    zero dell'intestazione binaria, e un controllo "non contiene" fatto lì sopra passerebbe sempre. */
static juce::String stateText (const juce::MemoryBlock& mb)
{
    auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
    return xml != nullptr ? xml->toString() : juce::String();
}
/** true se nello stato c'è un attributo che vale esattamente s (per le chiavi corte, che come parola possono capitare altrove). */
static bool stateHasValue (const juce::XmlElement& e, const juce::String& s)
{
    for (int i = 0; i < e.getNumAttributes(); ++i) if (e.getAttributeValue (i) == s) return true;
    for (auto* c : e.getChildIterator()) if (stateHasValue (*c, s)) return true;
    return false;
}
static bool stateHasValue (const juce::MemoryBlock& mb, const juce::String& s)
{
    auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
    return xml != nullptr && stateHasValue (*xml, s);
}

static bool waitIdle (TalkProcessor& p, int maxMs = 30000)
{
    pump (60);
    int t = 0;
    while (p.isWorking() && t < maxMs) { pump (40); t += 40; }
    pump (200);
    return ! p.isWorking();
}

struct FakePlayHead : juce::AudioPlayHead
{
    double bpm = 120, ppq = 0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
        return p;
    }
};

/** attacchi nell'audio: istanti (s) in cui l'energia risale dopo almeno 12 ms di quiete */
static std::vector<double> onsetsOf (const juce::AudioBuffer<float>& b, double sr, float thr = 0.02f)
{
    std::vector<double> out;
    const int hop = (int) (sr * 0.001);
    int quiet = 1000;
    for (int i = 0; i + hop <= b.getNumSamples(); i += hop)
    {
        const float pk = b.getMagnitude (0, i, hop);
        if (pk > thr) { if (quiet >= 12) out.push_back ((double) i / sr); quiet = 0; }
        else ++quiet;
    }
    return out;
}

/** take finto: n "parole" = colpi di tono, posizioni esatte note */
static Take::Ptr makeTake (int nWords, double wordSec = 0.20, double gapSec = 0.04, int sentenceEvery = 4)
{
    Take::Ptr t = new Take();
    const double sr = 48000.0;
    const int wl = (int) (wordSec * sr), gl = (int) (gapSec * sr);
    t->audio.setSize (1, nWords * (wl + gl) + 4800);
    t->audio.clear();
    auto* d = t->audio.getWritePointer (0);
    for (int w = 0; w < nWords; ++w)
    {
        const int a = w * (wl + gl);
        for (int i = 0; i < wl; ++i)
        {
            const double x = (double) i / sr;
            const double env = juce::jmin (1.0, x / 0.004) * juce::jmin (1.0, (wordSec - x) / 0.02);
            d[a + i] = (float) (0.6 * env * std::sin (juce::MathConstants<double>::twoPi * (180.0 + 40.0 * w) * x));
        }
        Word wd; wd.start = a; wd.end = a + wl + gl; wd.text = "w" + juce::String (w + 1);
        wd.sentenceEnd = ((w + 1) % sentenceEvery == 0) || w == nWords - 1;
        t->words.push_back (wd);
    }
    t->name = "synthetic"; t->id = "test0001";
    t->buildPhrases();
    return t;
}

static juce::AudioBuffer<float> runEngine (const Take& take, PlaySettings ps, double bpm, double seconds, int note,
                                           double noteOnSec = 0.0, double noteOffSec = -1.0, bool playing = true, double startPpq = 0.0)
{
    const double sr = 48000.0; const int block = 256;
    Engine e; e.prepare (sr); e.setTake (&take);
    Transport tr; tr.bpm = bpm; tr.playing = playing;
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total); out.clear();
    juce::AudioBuffer<float> buf (2, block);
    const int onAt = (int) (noteOnSec * sr), offAt = noteOffSec < 0 ? -1 : (int) (noteOffSec * sr);
    for (int pos = 0; pos + block <= total; pos += block)
    {
        buf.clear();
        juce::MidiBuffer midi;
        if (onAt >= pos && onAt < pos + block)                midi.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), onAt - pos);
        if (offAt >= pos && offAt < pos + block)              midi.addEvent (juce::MidiMessage::noteOff (1, note), offAt - pos);
        tr.ppq = startPpq + (double) pos / sr * bpm / 60.0;
        e.process (buf, midi, tr, ps);
        out.copyFrom (0, pos, buf, 0, 0, block); out.copyFrom (1, pos, buf, 1, 0, block);
    }
    return out;
}

static double maxGridError (const std::vector<double>& on, const std::vector<double>& expected)
{
    double worst = 0;
    for (size_t i = 0; i < juce::jmin (on.size(), expected.size()); ++i) worst = juce::jmax (worst, std::abs (on[i] - expected[i]));
    return worst;
}


//======================================================================================
// SING: aiuti per le prove
//======================================================================================
struct MidiEv { double sec; int note; bool on; };

/** come runEngine, ma con più tasti, una partitura e la registrazione della testina */
static juce::AudioBuffer<float> runEngineEvents (const Take& take, PlaySettings ps, double bpm, double seconds, const std::vector<MidiEv>& evs,
                                                 const SingScore* score = nullptr, std::vector<float>* heads = nullptr)
{
    const double sr = 48000.0; const int block = 256;
    Engine e; e.prepare (sr); e.setTake (&take); e.setScore (score);
    Transport tr; tr.bpm = bpm; tr.playing = true;
    const int total = (int) (seconds * sr);
    juce::AudioBuffer<float> out (2, total); out.clear();
    juce::AudioBuffer<float> buf (2, block);
    for (int pos = 0; pos + block <= total; pos += block)
    {
        buf.clear();
        juce::MidiBuffer midi;
        for (auto& ev : evs)
        {
            const int at = (int) (ev.sec * sr);
            if (at >= pos && at < pos + block)
                midi.addEvent (ev.on ? juce::MidiMessage::noteOn (1, ev.note, 1.0f) : juce::MidiMessage::noteOff (1, ev.note), at - pos);
        }
        tr.ppq = (double) pos / sr * bpm / 60.0;
        e.process (buf, midi, tr, ps);
        out.copyFrom (0, pos, buf, 0, 0, block); out.copyFrom (1, pos, buf, 1, 0, block);
        if (heads != nullptr) heads->push_back (e.playhead.load());
    }
    return out;
}

/** voce finta: ogni parola è un soffio piano (la consonante) e poi una o più sillabe intonate (impulsi con due formanti).
    wordsHz[parola][sillaba] = altezza in Hz. vowelStarts: dove attacca ogni vocale (campioni). */
static Take::Ptr makeVoiceTake (const std::vector<std::vector<double>>& wordsHz, double sylSec = 0.16, double consSec = 0.05, double gapSec = 0.05,
                                int sentenceEvery = 4, std::vector<int>* vowelStarts = nullptr)
{
    Take::Ptr t = new Take();
    const double sr = 48000.0;
    const int cl = (int) (consSec * sr), sl = (int) (sylSec * sr), gl = (int) (gapSec * sr);
    int total = 9600;
    for (auto& w : wordsHz) total += cl + sl * (int) w.size() + gl;
    t->audio.setSize (1, total); t->audio.clear();
    auto* d = t->audio.getWritePointer (0);
    juce::Random rng (11);
    int a = 0, wi = 0;
    for (auto& w : wordsHz)
    {
        for (int i = 0; i < cl; ++i) d[a + i] = 0.02f * (rng.nextFloat() * 2.0f - 1.0f);
        double phase = 0.0;
        for (size_t sy = 0; sy < w.size(); ++sy)
        {
            const double hz = w[sy];
            const int K = juce::jmax (1, (int) (3500.0 / hz));
            std::vector<double> wk ((size_t) K + 1, 0.0); double sum = 0.0;
            for (int k = 1; k <= K; ++k)
            {
                const double f = k * hz;
                wk[(size_t) k] = (0.3 + std::exp (-std::pow ((f - 700.0) / 250.0, 2.0)) + 0.7 * std::exp (-std::pow ((f - 1200.0) / 300.0, 2.0))) / (double) k;
                sum += wk[(size_t) k];
            }
            const int b = a + cl + (int) sy * sl;
            if (vowelStarts != nullptr) vowelStarts->push_back (b);
            const double lo = sy == 0 ? 0.6 : 0.12, hiEnd = sy + 1 == w.size() ? 0.0 : 0.12;      // la prima vocale attacca netta: si misura meglio
            for (int i = 0; i < sl; ++i)
            {
                const double x = (double) i / sr;
                const double env = juce::jmin (lo + (1.0 - lo) * juce::jmin (1.0, x / 0.012), hiEnd + (1.0 - hiEnd) * juce::jmin (1.0, (sylSec - x) / 0.025));
                double v = 0.0;
                for (int k = 1; k <= K; ++k) v += wk[(size_t) k] * std::cos ((double) k * phase);
                d[b + i] = (float) (0.6 * env * v / sum);
                phase += juce::MathConstants<double>::twoPi * hz / sr;
            }
        }
        Word wd; wd.start = a; wd.anchor = a + cl; wd.end = a + cl + sl * (int) w.size() + gl;
        wd.text = juce::String::repeatedString ("da", (int) w.size());
        wd.sentenceEnd = ((wi + 1) % sentenceEvery == 0) || wi + 1 == (int) wordsHz.size();
        t->words.push_back (wd);
        a = wd.end; ++wi;
    }
    t->name = "voce finta"; t->id = "sing0001";
    t->buildPhrases();
    ensureSing (*t);
    return t;
}

/** l'altezza di un audio, istante per istante (la stessa analisi dei take, usata qui come strumento di misura) */
struct PitchRead
{
    PitchMap::Ptr pm; double sr = 48000.0;
    PitchRead (const juce::AudioBuffer<float>& b, double rate, double maxHz = 500.0) : sr (rate)
    {
        juce::AudioBuffer<float> mono (1, b.getNumSamples());
        mono.copyFrom (0, 0, b, 0, 0, b.getNumSamples());
        pm = analysePitch (mono, rate, 60.0, maxHz);
    }
    /** la nota (mediana) fra due istanti; 0 se non c'è voce */
    float midi (double t0, double t1) const
    {
        std::vector<float> v;
        for (int f = (int) (t0 * sr / pm->hop); f <= (int) (t1 * sr / pm->hop) && f < (int) pm->f0.size(); ++f)
            if (f >= 0 && pm->f0[(size_t) f] > 0.0f) v.push_back (scale::midiOf (pm->f0[(size_t) f]));
        if (v.empty()) return 0.0f;
        std::sort (v.begin(), v.end());
        return v[v.size() / 2];
    }
};

static float hzToMidi (double hz) { return scale::midiOf ((float) hz); }
/** distanza (in semitoni) dalla nota con quel nome, in qualunque ottava */
static float pitchClassError (float midi, int pc)
{
    float d = std::fmod (midi - (float) pc, 12.0f); if (d < 0) d += 12.0f;
    return juce::jmin (d, 12.0f - d);
}
static double lastLoud (const juce::AudioBuffer<float>& b, double sr, float thr = 0.02f)
{
    const float* d = b.getReadPointer (0);
    for (int i = b.getNumSamples() - 1; i >= 0; --i) if (std::abs (d[i]) > thr) return (double) i / sr;
    return 0.0;
}
/** quanto è "chiaro" un suono: energia delle differenze / energia */
static double brightness (const juce::AudioBuffer<float>& b)
{
    const float* d = b.getReadPointer (0); double a = 0, e = 0;
    for (int i = 1; i < b.getNumSamples(); ++i) { a += (double) (d[i] - d[i - 1]) * (d[i] - d[i - 1]); e += (double) d[i] * d[i]; }
    return e > 0 ? a / e : 0.0;
}
/** una melodia canticchiata finta: "da da da" con le note e i tempi dati (battiti a quel bpm) */
static juce::AudioBuffer<float> makeHum (const std::vector<MelNote>& notes, double bpm, double sr = 48000.0, double cents = 0.0)
{
    double endBeat = 0; for (auto& n : notes) endBeat = juce::jmax (endBeat, n.beat + n.len);
    const double spb = 60.0 / bpm;
    juce::AudioBuffer<float> b (1, (int) ((endBeat * spb + 0.6) * sr)); b.clear();
    auto* d = b.getWritePointer (0);
    juce::Random rng (3);
    const int lead = (int) (0.2 * sr);
    for (auto& n : notes)
    {
        const double hz = 440.0 * std::pow (2.0, ((double) n.midi - 69.0 + cents / 100.0) / 12.0);
        const int a = lead + (int) (n.beat * spb * sr), len = (int) (juce::jmax (0.08, n.len * spb - 0.03) * sr);
        const int cons = (int) (0.018 * sr);
        double phase = 0.0;
        const int K = juce::jmax (1, (int) (3000.0 / hz));
        for (int i = 0; i < len; ++i)
        {
            const double x = (double) i / sr, dur = (double) len / sr;
            if (i < cons) { d[a + i] += 0.015f * (rng.nextFloat() * 2.0f - 1.0f); continue; }       // la "d"
            const double xv = x - 0.018;
            const double scoop = -0.6 * std::exp (-xv / 0.03);                                       // si arriva alla nota da sotto
            const double vib = 0.15 * std::sin (juce::MathConstants<double>::twoPi * 5.2 * xv) * juce::jmin (1.0, xv / 0.2);
            const double f = hz * std::pow (2.0, (scoop + vib) / 12.0);
            const double env = juce::jmin (1.0, xv / 0.02) * juce::jmin (1.0, (dur - x) / 0.04);
            double v = 0.0;
            for (int k = 1; k <= K; ++k) v += std::cos ((double) k * phase) / (double) (k * k) * (k == 1 ? 1.0 : 1.6);
            d[a + i] += (float) (0.35 * env * v);
            phase += juce::MathConstants<double>::twoPi * f / sr;
        }
    }
    return b;
}

/** quanta energia c'è a una certa frequenza (un solo canale, fra due istanti) */
static double toneEnergy (const juce::AudioBuffer<float>& b, int ch, double hz, double sr, double t0, double t1)
{
    const int a = juce::jlimit (0, b.getNumSamples(), (int) (t0 * sr)), e = juce::jlimit (a, b.getNumSamples(), (int) (t1 * sr));
    const float* d = b.getReadPointer (ch);
    double re = 0, im = 0;
    const double w = juce::MathConstants<double>::twoPi * hz / sr;
    for (int i = a; i < e; ++i)
    {
        const double win = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (double) (i - a) / juce::jmax (1, e - a - 1));
        re += win * d[i] * std::cos (w * i); im += win * d[i] * std::sin (w * i);
    }
    return (re * re + im * im) / juce::jmax (1.0, (double) (e - a) * (double) (e - a));
}

static void savePng (juce::Component& c, const juce::File& f)
{
    auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
    f.deleteFile();
    juce::FileOutputStream os (f);
    juce::PNGImageFormat png; png.writeImageToStream (img, os);
    std::cout << "  immagine: " << f.getFullPathName() << "  " << img.getWidth() << "x" << img.getHeight() << std::endl;
}

//======================================================================================
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    juce::File outDir (argc > 1 ? argv[1] : "/tmp/ttm_test");
    outDir.createDirectory();
    outDir.getChildFile ("prove.settings").deleteFile();
    ::setenv ("TALKTOME_SETTINGS", outDir.getChildFile ("prove.settings").getFullPathName().toRawUTF8(), 1);     // le prove non toccano le impostazioni vere
    bool mock = false, shots = false, printTexts = false, real = false;
    for (int i = 2; i < argc; ++i) { juce::String a (argv[i]); mock = mock || a == "--mock"; shots = shots || a == "--shots"; printTexts = printTexts || a == "--texts"; real = real || a == "--real"; }

    if (argc > 3 && juce::String (argv[2]) == "--decode")
    {
        // misura del ritardo del decoder mp3: dove cade, dopo la decodifica, un colpo messo a un istante noto
        juce::MemoryBlock mb; juce::File (argv[3]).loadFileAsData (mb);
        juce::AudioBuffer<float> mono; double sr = 0; juce::String err;
        if (! audio::decode (mb, "mp3", mono, sr, err)) { std::cout << "errore: " << err << std::endl; return 1; }
        const float pk = mono.getMagnitude (0, 0, mono.getNumSamples());
        int first = 0; while (first < mono.getNumSamples() && std::abs (mono.getSample (0, first)) < pk * 0.5f) ++first;
        std::cout << "sr " << sr << "  campioni " << mono.getNumSamples() << "  colpo a " << first << " (" << juce::String (first / sr * 1000.0, 2) << " ms)" << std::endl;
        return 0;
    }

    if (argc > 10 && juce::String (argv[2]) == "--flow")
    {
        // FLOW su una voce vera, per vedere dove cade ogni pezzo e sentire com'è:
        //   --flow voce.wav testo.txt out.wav <bpm> <metrica: nome, o disegno X.x.> <0 WORD | 1 PHRASE | 2 SYLLABLE>
        //          <breath 0 OFF | 1 BEAT | 2 BAR> <stretch 0|1> <whole words 0|1> [battute] [gate] [fluid] [swing]
        // TTM_ALIGN=file: i tempi delle parole ("inizio fine parola" per riga), come in --stretch.
        juce::MemoryBlock mb; juce::File (argv[3]).loadFileAsData (mb);
        juce::String err;
        Alignment al;
        if (auto* af = std::getenv ("TTM_ALIGN"))
        {
            juce::StringArray lines; lines.addLines (juce::File (af).loadFileAsString());
            double prevEnd = -1.0;
            for (auto& ln : lines)
            {
                auto tk = juce::StringArray::fromTokens (ln.trim(), " \t", "");
                if (tk.size() < 3) continue;
                const double a = tk[0].getDoubleValue(), b = tk[1].getDoubleValue();
                const auto word = tk[2];
                if (prevEnd >= 0.0) { al.chars.add (" "); al.starts.push_back (prevEnd); al.ends.push_back (a); }
                const int nc = juce::jmax (1, word.length());
                for (int i = 0; i < word.length(); ++i)
                {
                    al.chars.add (word.substring (i, i + 1));
                    al.starts.push_back (a + (b - a) * i / nc); al.ends.push_back (a + (b - a) * (i + 1) / nc);
                }
                prevEnd = b;
            }
        }
        const auto script = juce::File (argv[4]).loadFileAsString();
        auto t = buildTake (mb, "wav", al.isValid() ? &al : nullptr, script, err);
        if (t == nullptr) { std::cout << "errore: " << err << std::endl; return 1; }
        ensureSing (*t);
        const double bpm = juce::String (argv[6]).getDoubleValue();
        PlaySettings ps; ps.mode = modeFlow; ps.human = 0.0f; ps.attackMs = 1.5f;
        static juce::String steps;
        const juce::String pat (argv[7]);
        int pi = patternNames().indexOf (pat);
        if (pi < 0) { steps = normaliseSteps (pat); ps.stepsOverride = steps.toRawUTF8(); pi = customPatternIndex(); }
        ps.pattern = pi;
        ps.unit = juce::String (argv[8]).getIntValue();
        ps.breath = juce::String (argv[9]).getIntValue();
        ps.stretch = juce::String (argv[10]).getIntValue() != 0;
        ps.fit = argc > 11 && juce::String (argv[11]).getIntValue() != 0;
        const int bars = argc > 12 ? juce::String (argv[12]).getIntValue() : 20;
        if (argc > 13) ps.gate = (float) juce::String (argv[13]).getDoubleValue();
        if (argc > 14) ps.fluid = (float) juce::String (argv[14]).getDoubleValue();
        if (argc > 15) ps.swing = (float) juce::String (argv[15]).getDoubleValue();
        if (auto* tk = std::getenv ("TTM_TUNE")) { ps.tune = true; ps.scale = 0; ps.lock = (float) juce::String (tk).getDoubleValue(); }     // PLAYED KEY
        ps.loop = std::getenv ("TTM_LOOP") != nullptr;
        std::vector<Engine::FlowHit> trace; Engine::flowTrace = &trace;
        auto out = runEngine (*t, ps, bpm, bars * 4.0 * 60.0 / bpm, 60);
        Engine::flowTrace = nullptr;
        juce::String e2;
        TakeStore::writeWav (juce::File (argv[5]), out, 48000.0, e2);
        std::cout << "take: " << juce::String (t->seconds(), 2) << " s, " << t->words.size() << " parole, " << t->pitch->syllCount.load() << " sillabe, "
                  << t->phrases.size() << " frasi; metrica " << pattern (pi).name << (ps.stepsOverride != nullptr ? " " + steps : juce::String()) << std::endl;
        // le sillabe trovate, parola per parola
        {
            juce::String line; const int ns = t->pitch->syllCount.load();
            for (size_t w = 0; w < t->words.size(); ++w)
            {
                int k = 0; for (int s = 0; s < ns; ++s) if (t->pitch->sylls[(size_t) s].word == (int) w) ++k;
                line << t->words[w].text << (k != 1 ? "(" + juce::String (k) + ")" : juce::String()) << (t->words[w].sentenceEnd ? " | " : " ");
            }
            std::cout << "sillabe per parola (fra parentesi se non è una): " << line << std::endl;
        }
        int lastBar = -1; juce::String row;
        for (auto& h : trace)
        {
            const int bar = (int) std::floor (h.beat / 4.0 + 1.0e-6);
            const double stepF = (h.beat - bar * 4.0) * 4.0;
            if (bar != lastBar) { if (row.isNotEmpty()) std::cout << row << std::endl; row = "battuta " + juce::String (bar + 1).paddedLeft (' ', 2) + ": "; lastBar = bar; }
            juce::String label = "?";
            if (ps.unit == 2)
            {
                const int ns = t->pitch->syllCount.load();
                for (int s = 0; s < ns; ++s)
                {
                    const auto& sy = t->pitch->sylls[(size_t) s];
                    if (sy.start == h.start && sy.word >= 0 && sy.word < (int) t->words.size())
                    {
                        int k = 0, n = 0; for (int q = 0; q < ns; ++q) if (t->pitch->sylls[(size_t) q].word == sy.word) { if (q < s) ++k; ++n; }
                        label = t->words[(size_t) sy.word].text + (n > 1 ? "·" + juce::String (k + 1) : juce::String());
                        break;
                    }
                }
            }
            else
                for (auto& w : t->words) if (w.start == h.start) { label = w.text; break; }
            row << juce::String (stepF, 1) << (h.accent ? "*" : "") << " " << label << "   ";
        }
        if (row.isNotEmpty()) std::cout << row << std::endl;
        return 0;
    }

    if (argc > 6 && juce::String (argv[2]) == "--stretch")
    {
        // lo stretch su una voce vera, da ascoltare e da misurare:
        //   --stretch voce.wav "testo detto" out.wav <speed> <plain 0|1> [indice parola] [velocità di quella parola]
        // Scrive il take suonato in 1-SHOT a quella velocità, e stampa le parole trovate con i loro tempi.
        juce::MemoryBlock mb; juce::File (argv[3]).loadFileAsData (mb);
        juce::String err;
        // TTM_ALIGN=file: i tempi delle parole, come li dà ElevenLabs. Una riga per parola: "inizio fine parola" (secondi
        // nel file). Senza, le parole sono stimate dal suono (meno precise: per provare WORD servono i tempi).
        Alignment al;
        if (auto* af = std::getenv ("TTM_ALIGN"))
        {
            juce::StringArray lines; lines.addLines (juce::File (af).loadFileAsString());
            double prevEnd = -1.0;
            for (auto& ln : lines)
            {
                auto tk = juce::StringArray::fromTokens (ln.trim(), " \t", "");
                if (tk.size() < 3) continue;
                const double a = tk[0].getDoubleValue(), b = tk[1].getDoubleValue();
                const auto word = tk[2];
                if (prevEnd >= 0.0) { al.chars.add (" "); al.starts.push_back (prevEnd); al.ends.push_back (a); }
                const int nc = juce::jmax (1, word.length());
                for (int i = 0; i < word.length(); ++i)
                {
                    al.chars.add (word.substring (i, i + 1));
                    al.starts.push_back (a + (b - a) * i / nc); al.ends.push_back (a + (b - a) * (i + 1) / nc);
                }
                prevEnd = b;
            }
        }
        auto t = buildTake (mb, "wav", al.isValid() ? &al : nullptr, juce::String (argv[4]), err);
        if (t == nullptr) { std::cout << "errore: " << err << std::endl; return 1; }
        ensureSing (*t);
        const float sp = (float) juce::String (argv[6]).getDoubleValue();
        Engine::plainStretch = argc > 7 && juce::String (argv[7]).getIntValue() != 0;
        if (argc > 9)
        {
            const int wi = juce::String (argv[8]).getIntValue();
            if (juce::isPositiveAndBelow (wi, (int) t->words.size())) t->words[(size_t) wi].rate = (float) juce::String (argv[9]).getDoubleValue();
            t->updateRated();
        }
        PlaySettings ps; ps.mode = modeOneShot; ps.speed = sp; ps.human = 0.0f; ps.attackMs = 1.5f;
        if (std::getenv ("TTM_FORCE_SING") != nullptr) ps.stretch = true;       // la voce ricostruita anche a velocità naturale
        auto out = renderOffline (*t, ps, nullptr, 120.0, 48000.0);
        juce::String e2;
        TakeStore::writeWav (juce::File (argv[5]), out, 48000.0, e2);
        int nv = 0, nh = 0, nn = 0, nq = 0; double steadySec = 0, voicedSec = 0;
        const auto& M = t->pitch->marks;
        for (size_t k = 0; k < M.size(); ++k)
        {
            const auto& m = M[k];
            nv += m.cls == clsVoiced; nh += m.cls == clsHit; nn += m.cls == clsNoise; nq += m.cls == clsQuiet;
            if (m.voiced && k + 1 < M.size()) { const double d = (M[k + 1].pos - m.pos) / t->sampleRate; voicedSec += d; if (m.e >= 200) steadySec += d; }
        }
        std::cout << "take: " << juce::String (t->seconds(), 3) << " s, " << t->words.size() << " parole; uscita " << juce::String (out.getNumSamples() / 48000.0, 3) << " s" << std::endl;
        std::cout << "segni: voce " << nv << ", colpi " << nh << ", soffio " << nn << ", silenzio " << nq << "; voce ferma " << juce::String (steadySec, 2) << " s su " << juce::String (voicedSec, 2) << " s" << std::endl;
        for (auto& w : t->words) std::cout << "  " << w.text << " " << juce::String (w.start / t->sampleRate, 3) << " " << juce::String (w.anchor / t->sampleRate, 3) << " " << juce::String (w.end / t->sampleRate, 3) << " x" << w.rate << std::endl;
        if (argc > 10)
        {
            // i segni, uno per riga: posizione (s), classe, elasticità (per guardarli)
            juce::String dump;
            for (auto& m : M) dump << juce::String (m.pos / t->sampleRate, 4) << " " << (int) m.cls << " " << (int) m.e << " " << juce::String (m.period, 1) << "\n";
            juce::File (argv[10]).replaceWithText (dump);
        }
        return 0;
    }

    if (argc > 4 && juce::String (argv[2]) == "--rapdemo")
    {
        // il plugin intero su una voce sintetica vera (finto server avviato con MOCK_REAL=1):
        //   --rapdemo testo.txt out.wav [bpm] [stile, es. R1] [human 0..1]
        // Dice riga per riga dove cadono le parole e di quanto la riga è stata stretta, e scrive il flow stampato.
        const double bpm = argc > 5 ? juce::String (argv[5]).getDoubleValue() : 122.0;
        auto fresh = std::make_unique<TalkProcessor>();
        auto& p = *fresh;
        p.takesFolder = outDir.getChildFile ("rapdemo").getFullPathName();
        outDir.getChildFile ("rapdemo").deleteRecursively();
        FakePlayHead ph; ph.bpm = bpm; p.setPlayHead (&ph);
        p.setPlayConfigDetails (0, 2, 48000.0, 256);
        p.prepareToPlay (48000.0, 256);
        { juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; p.processBlock (b, m); }
        p.elevenKey = "good"; p.refreshAccount(); p.refreshVoices(); waitIdle (p);
        if (p.myVoices.empty()) { std::cout << "il finto server non risponde" << std::endl; return 1; }
        p.voiceA = p.myVoices[0];
        p.setStyle (styles::first + juce::jmax (0, styles::indexOfCode (argc > 6 ? argv[6] : "R1")));
        if (argc > 7) p.setParam (id::human, (float) juce::String (argv[7]).getDoubleValue());
        p.script.chant = false;                               // (la voce sintetica di prova leggerebbe il tag ad alta voce)
        p.script.text = juce::File (argv[3]).loadFileAsString().trim();
        p.script.takesPerGo = 1;
        p.talk(); waitIdle (p, 120000);
        auto t = p.currentTake();
        if (t == nullptr) { std::cout << "nessun take: " << p.getStatus() << std::endl; return 1; }
        const double stepSec = 60.0 / bpm / 4.0;
        std::cout << "tempo " << bpm << " BPM, un sedicesimo " << juce::String (stepSec * 1000.0, 1) << " ms, una battuta " << juce::String (stepSec * 16.0, 2)
                  << " s; a questo tempo una battuta tiene circa " << Writer::rapBarSyllables (bpm, 4.0, 1) << " sillabe" << std::endl;
        int barsUsed = 0;
        std::vector<double> spans;
        for (int line = 0; ; ++line)
        {
            std::vector<double> on;
            for (auto& w : t->words) if (w.line == line) on.push_back ((double) juce::jlimit (w.start, juce::jmax (w.start, w.end - 1), w.anchor) / t->sampleRate);
            if (on.empty()) break;
            if (on.size() >= 3) spans.push_back (on.back() - on.front());
        }
        std::sort (spans.begin(), spans.end());
        const int perLine = spans.empty() ? 1 : Engine::barsPerLine (spans[spans.size() / 2], stepSec);
        std::cout << "riga di mezzo: " << (spans.empty() ? 0.0 : spans[spans.size() / 2]) << " s dalla prima all'ultima parola -> " << perLine << (perLine == 1 ? " battuta" : " battute") << " per riga" << std::endl;
        for (int line = 0; ; ++line)
        {
            std::vector<double> on; juce::StringArray txt;
            for (auto& w : t->words) if (w.line == line) { on.push_back ((double) juce::jlimit (w.start, juce::jmax (w.start, w.end - 1), w.anchor) / t->sampleRate); txt.add (w.text); }
            if (on.empty()) break;
            std::vector<juce::int64> steps (on.size()); std::vector<float> resid (on.size());
            const auto f = Engine::fitLine (on.data(), (int) on.size(), stepSec, steps.data(), resid.data(), perLine);
            juce::String row; for (size_t k = 0; k < on.size(); ++k) row << txt[(int) k] << "@" << juce::String (steps[k]) << " ";
            std::cout << "  riga " << (line + 1) << ": " << on.size() << " parole, " << countSyllables (txt.joinIntoString (" "), 0) << " sillabe, nel parlato "
                      << juce::String (on.back() - on.front(), 2) << " s dalla prima all'ultima; adattata x" << juce::String (f.scale, 2) << ", battute " << f.bars << "\n      " << row.trim() << std::endl;
            barsUsed += f.bars;
        }
        juce::String err;
        auto f = p.makeDragFile (err);
        if (! f.existsAsFile()) { std::cout << "stampa non riuscita: " << err << std::endl; return 1; }
        f.copyFileTo (juce::File (argv[4]));
        std::cout << "battute in tutto: " << barsUsed << "; stampato in " << argv[4] << std::endl;
        p.setPlayHead (nullptr);
        return 0;
    }

    if (argc > 3 && juce::String (argv[2]) == "--prompt")
    {
        // stampa quello che arriva a Claude per uno stile: --prompt C2 [lingua 0-7] [meter 0/1] [parola] [file con le note] [bpm] [lunghezza 0-2]
        const int prof = styles::indexOfCode (argv[3]);
        WriterRequest rq; rq.word = argc > 6 ? juce::String (argv[6]) : juce::String ("night"); rq.length = argc > 9 ? juce::String (argv[9]).getIntValue() : 1;
        rq.language = argc > 4 ? juce::String (argv[4]).getIntValue() : 0;
        rq.brief = "deep house, 122 BPM, si torna a casa all'alba"; rq.bpm = argc > 8 ? juce::String (argv[8]).getDoubleValue() : 122.0;
        rq.myWords = "Piazza Tasso\nil 23 barrato"; rq.alternates = true;
        if (argc > 7) { rq.brief = juce::File (argv[7]).loadFileAsString(); rq.myWords = {}; }
        rq.seed = 7;
        if (prof >= 0)
        {
            const auto& sp = styles::get (prof);
            rq.styleCode = sp.code; rq.styleName = sp.name; rq.styleBrief = sp.brief; rq.rhyme = sp.rhyme; rq.family = sp.family;
            if (pattern (patternNames().indexOf (sp.pattern)).bars) { rq.meterRange = true; rq.meter = { Writer::rapBarSyllables (rq.bpm, 4.0, 1) }; rq.unit = sp.unit; }
            rq.mood = Writer::moodNames().indexOf (sp.mood); rq.style = Writer::styleNames().indexOf (sp.textType);
            rq.sung = sp.tune || sp.stretch; rq.patternName = sp.pattern;
            const auto& pat = pattern (patternNames().indexOf (sp.pattern));
            if (! pat.natural)
            {
                const juce::String st (pat.steps);
                for (int b = 0; b * 16 < st.length(); ++b)
                {
                    juce::String bar; for (int i = b * 16; i < juce::jmin (st.length(), b * 16 + 16); ++i) if (st[i] == 'X') bar << "S "; else if (st[i] == 'x') bar << "w ";
                    if (bar.isNotEmpty()) { rq.patternShape.add (bar.trim()); if (argc > 5 && juce::String (argv[5]).getIntValue() > 0) rq.meter.push_back (juce::StringArray::fromTokens (bar.trim(), " ", "").size()); }
                }
            }
        }
        std::cout << "===== SYSTEM (effort " << Writer::aiEffort (rq) << ") =====\n" << Writer::aiSystemPrompt (rq) << "\n\n===== USER =====\n" << Writer::aiUserPrompt (rq, true, rq.patternName)
                  << "\n===== AUTO =====\n" << styles::chooserPrompt (rq.word, rq.brief, rq.bpm, "A MINOR PENTA", Writer::languageNames()[rq.language], false) << std::endl;
        return 0;
    }

    if (argc > 4 && juce::String (argv[2]) == "--melody")
    {
        // riconosce una melodia canticchiata: --melody in.wav bpmDelProgetto  -> una riga per nota: battito, durata, nota
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[3])));
        if (rd == nullptr) { std::cout << "file non letto" << std::endl; return 1; }
        juce::AudioBuffer<float> mono (1, (int) rd->lengthInSamples);
        rd->read (&mono, 0, (int) rd->lengthInSamples, 0, true, false);
        juce::String rep;
        auto mel = melodyFromAudio (mono, rd->sampleRate, juce::String (argv[4]).getDoubleValue(), argc > 5 ? juce::String (argv[5]).getIntValue() : 0, rep);
        std::cout << "# " << rep << std::endl;
        if (mel != nullptr) for (auto& n : mel->notes) std::cout << n.beat << " " << n.len << " " << n.midi << " " << (n.phraseStart ? 1 : 0) << std::endl;
        return 0;
    }

    if (argc > 4 && juce::String (argv[2]) == "--render")
    {
        // suona un wav attraverso il motore e scrive il risultato: --render in.wav out.wav chiave=valore ...
        juce::MemoryBlock mb; juce::File (argv[3]).loadFileAsData (mb);
        juce::String err, text;
        std::map<juce::String, double> a;
        for (int i = 5; i < argc; ++i)
        {
            const juce::String kv (argv[i]);
            if (kv.startsWith ("text=")) text = kv.fromFirstOccurrenceOf ("=", false, false);
            else a[kv.upToFirstOccurrenceOf ("=", false, false)] = kv.fromFirstOccurrenceOf ("=", false, false).getDoubleValue();
        }
        auto t = buildTake (mb, "wav", nullptr, text, err);
        if (t == nullptr) { std::cout << "take non costruito: " << err << std::endl; return 1; }
        ensureSing (*t);
        auto get = [&] (const char* k, double def) { auto it = a.find (k); return it == a.end() ? def : it->second; };
        PlaySettings ps;
        ps.mode = (int) get ("mode", 1); ps.pitch = (float) get ("pitch", 0); ps.stretch = get ("stretch", 0) > 0.5; ps.tune = get ("tune", 0) > 0.5;
        ps.key = (int) get ("key", 9); ps.scale = (int) get ("scale", 6); ps.lock = (float) get ("lock", 1.0); ps.formant = (float) get ("formant", 0);
        ps.pattern = (int) get ("pattern", 3); ps.unit = (int) get ("unit", 0); ps.gate = (float) get ("gate", 1.0); ps.fluid = (float) get ("fluid", 0);
        ps.accent = 0.0f; ps.fit = get ("fit", 0) > 0.5;
        ps.human = (float) get ("human", 0); ps.feelMs = (float) get ("feel", 0); ps.harmony = (int) get ("harmony", 0);
        ps.harmonyLevel = (float) get ("hlevel", 0.45); ps.dub = get ("dub", 0) > 0.5;
        SingScore::Ptr score;
        for (int i = 5; i < argc; ++i)
            if (juce::String (argv[i]).startsWith ("melody="))
            {
                // melody=file.wav: le sillabe vanno sulla melodia canticchiata (fit=0..3, rhythm=0..2)
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (juce::String (argv[i]).fromFirstOccurrenceOf ("=", false, false))));
                if (rd == nullptr) { std::cout << "melodia non letta" << std::endl; return 1; }
                juce::AudioBuffer<float> mono (1, (int) rd->lengthInSamples);
                rd->read (&mono, 0, (int) rd->lengthInSamples, 0, true, false);
                juce::String rep;
                auto mel = melodyFromAudio (mono, rd->sampleRate, get ("bpm", 120), (int) get ("rhythm", 0), rep);
                std::cout << "melodia: " << rep << std::endl;
                if (mel == nullptr) return 1;
                score = buildScore (*t, *mel, (int) get ("fit", 1));
                juce::String ev;
                for (auto& e : score->events) ev << juce::String (e.beat, 3) << "," << juce::String (e.len, 3) << "," << e.syl << "," << (e.midi + score->transpose) << "\n";
                juce::File (juce::String (argv[4]) + ".score.csv").replaceWithText (ev);
                ps.mode = modeFlow; ps.melody = true; ps.fit = false;
            }
        auto out = renderOffline (*t, ps, nullptr, get ("bpm", 120), 48000.0, score.get());
        juce::File of (argv[4]); of.deleteFile();
        juce::WavAudioFormat wav;
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (of), 48000.0, ps.harmony > 0 ? 2u : 1u, 16, {}, 0)))
            w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        juce::File tk (juce::String (argv[4]) + ".take.wav"); tk.deleteFile();
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (tk), 48000.0, 1, 16, {}, 0)))
            w->writeFromAudioSampleBuffer (t->audio, 0, t->audio.getNumSamples());
        juce::String sy;
        const int sc = t->pitch->syllCount.load();
        for (int i = 0; i < sc; ++i)
        {
            const auto& q = t->pitch->sylls[(size_t) i];
            sy << q.word << "," << q.start << "," << q.anchor << "," << q.end << "," << juce::String (q.midi, 2) << "\n";
        }
        juce::File (juce::String (argv[4]) + ".syll.csv").replaceWithText (sy);
        juce::String ws; for (auto& w : t->words) ws << w.text << "," << w.start << "," << w.anchor << "," << w.end << "\n";
        juce::File (juce::String (argv[4]) + ".words.csv").replaceWithText (ws);
        std::cout << "take " << juce::String (t->seconds(), 2) << " s, " << t->words.size() << " parole, " << sc << " sillabe, nota media " << juce::String (t->pitch->medianMidi, 1)
                  << "; uscita " << juce::String (out.getNumSamples() / 48000.0, 2) << " s, picco " << juce::String (out.getMagnitude (0, 0, out.getNumSamples()), 3) << std::endl;
        return 0;
    }

    if (argc > 4 && juce::String (argv[2]) == "--pitch")
    {
        // analisi dell'altezza di un file wav: scrive tempo e Hz (per il confronto con un riferimento esterno)
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (juce::File (argv[3])));
        if (rd == nullptr) { std::cout << "file non letto" << std::endl; return 1; }
        juce::AudioBuffer<float> mono (1, (int) rd->lengthInSamples);
        rd->read (&mono, 0, (int) rd->lengthInSamples, 0, true, false);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto pm = analysePitch (mono, rd->sampleRate);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        juce::String csv;
        for (size_t i = 0; i < pm->f0.size(); ++i) csv << juce::String ((double) i * pm->hop / rd->sampleRate, 3) << "," << juce::String (pm->f0[i], 2) << "\n";
        juce::File (argv[4]).replaceWithText (csv);
        int voiced = 0; for (auto& m : pm->marks) voiced += m.voiced ? 1 : 0;
        std::cout << "analisi in " << juce::String (ms, 0) << " ms per " << juce::String (mono.getNumSamples() / rd->sampleRate, 1) << " s; nota media "
                  << juce::String (pm->medianMidi, 1) << " (" << juce::String (scale::hzOf (pm->medianMidi), 0) << " Hz); segni " << pm->marks.size() << " di cui con voce " << voiced
                  << "; periodo massimo " << pm->maxPeriod << std::endl;
        return 0;
    }

    if (argc > 4 && juce::String (argv[2]) == "--seg")
    {
        // il taglio delle parole su profili veri (registrati da ElevenLabs): stampa inizio / appoggio / fine
        auto all = juce::JSON::parse (juce::File (argv[3]).loadFileAsString());
        auto c = all[juce::Identifier (argv[4])];
        if (! c.isObject()) { std::cout << "clip non trovata" << std::endl; return 1; }
        static const juce::String b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        Profile pr; pr.hop = (double) c["hop"] / 1000.0;
        auto cv = [] (const juce::String& str, std::vector<float>& out)
        {
            for (auto p = str.getCharPointer(); ! p.isEmpty(); ++p)
                out.push_back (*p == '/' ? 0.0f : (float) std::pow (10.0, -(double) b64.indexOfChar (*p) / 20.0));
        };
        cv (c["bb"].toString(), pr.bb); cv (c["lo"].toString(), pr.lo);
        Alignment al;
        const auto chars = c["c"].toString();
        for (int i = 0; i < chars.length(); ++i)
        {
            al.chars.add (chars.substring (i, i + 1));
            al.starts.push_back ((double) (*c["s"].getArray())[i] / 1000.0);
            al.ends.push_back ((double) (*c["e"].getArray())[i] / 1000.0);
        }
        if (auto* seg = c["seg"].getArray()) for (auto& g : *seg) al.lineStarts.push_back ((int) (*g.getArray())[0]);
        const double sr = 48000.0;
        auto words = mapWords (declaredWords (al), pr, sr, (int) (pr.bb.size() * pr.hop * sr));
        for (auto& w : words)
            std::cout << w.text << "|" << (int) std::lround (w.start / sr * 1000.0) << "|" << (int) std::lround (w.anchor / sr * 1000.0) << "|"
                      << (int) std::lround (w.end / sr * 1000.0) << "|" << (w.clear ? 1 : 0) << std::endl;
        return 0;
    }

    if (real)
    {
        // parlato vero dal finto server (eSpeak): un take, poi qualche stampa a tempo da ascoltare e misurare
        auto proc = std::make_unique<TalkProcessor>();
        auto& p = *proc;
        p.takesFolder = outDir.getChildFile ("real").getFullPathName();
        outDir.getChildFile ("real").deleteRecursively();
        p.elevenKey = "good"; p.refreshAccount(); p.refreshVoices(); waitIdle (p);
        p.script.text = argc > 3 && juce::String (argv[3]) != "--real" ? juce::String (argv[3])
                        : juce::String ("[low] I want to talk to you tonight about freedom.\nYou can't buy it. You can't borrow it. You can't download it.\nNobody in here is a stranger. Not tonight. Not on this floor.\nNow say it with me. Freedom.");
        p.talk(); waitIdle (p);
        auto t = p.currentTake();
        if (t == nullptr) { std::cout << "nessun take: " << p.getStatus() << std::endl; return 1; }
        std::cout << "take " << t->file.getFullPathName() << "  " << t->words.size() << " parole, " << t->phrases.size() << " frasi, tempi=" << (int) t->wordsFromAlignment << std::endl;
        for (auto name : { "NATURAL 1/16", "STRAIGHT 8", "PREACHER", "TRESILLO", "THE ONE" })
        {
            PlaySettings ps; ps.mode = modeFlow; ps.pattern = patternNames().indexOf (name); ps.gate = 1.0f;
            if (juce::String (name) == "THE ONE") { ps.unit = 1; ps.gate = 2.0f; }
            auto buf = renderOffline (*t, ps, nullptr, 122.0, 48000.0);
            juce::String err;
            TakeStore::writeWav (outDir.getChildFile ("real").getChildFile (juce::String ("flow_") + TakeStore::safeName (name) + ".wav"), buf, 48000.0, err);
            std::cout << "  " << name << ": " << juce::String (buf.getNumSamples() / 48000.0, 2) << " s" << std::endl;
        }
        return 0;
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== SCRITTORE ==" << std::endl;
    {
        const auto styles = Writer::styleNames();
        int bad = 0, lineWithout = 0;
        for (int s = 0; s < styles.size(); ++s)
            for (int len = 0; len < 3; ++len)
                for (int seed = 1; seed <= 40; ++seed)
                {
                    auto t = Writer::write ({ "freedom", s, seed % 8, len, seed * 7919 + s });
                    if (t.isEmpty() || t.contains ("{") || t.contains ("!")) ++bad;
                    if (len == 0 && ! t.containsIgnoreCase ("freedom")) ++lineWithout;
                    if (len > 0 && ! t.containsIgnoreCase ("freedom")) ++bad;
                }
        check (bad == 0, "testi validi per ogni stile/lunghezza/mood (" + juce::String (bad) + " difettosi)");
        check (lineWithout == 0, "una riga sola contiene sempre la parola");

        // le altre lingue: per ogni lingua, stile e lunghezza un testo pulito, con la parola tradotta
        {
            const auto langsN = Writer::languageNames();
            static const char* const freedomIn[] = { "freedom", "freedom", "liberdade", "\xe8\x87\xaa\xe7\x94\xb1", "\xe8\x87\xaa\xe7\x94\xb1", "libert", "libertad", "libert" };
            int badL = 0, missing = 0;
            juce::StringArray samples;
            for (int lg = 1; lg < langsN.size(); ++lg)
                for (int st = 0; st < styles.size(); ++st)
                    for (int len = 0; len < 3; ++len)
                        for (int seed = 1; seed <= 6; ++seed)
                        {
                            WriterRequest rq { "freedom", st, seed % 8, len, seed * 104729 + st * 31 + lg };
                            rq.language = lg;
                            auto t = Writer::write (rq);
                            if (t.isEmpty() || t.contains ("{") || t.contains ("di la ") || t.contains (" de le ")) ++badL;
                            if (! t.containsIgnoreCase (juce::String::fromUTF8 (freedomIn[lg]))) { if (missing++ < 3) std::cout << "  senza parola: " << langsN[lg] << " stile " << st << " lung " << len << ": " << t.replace ("\n", " / ") << std::endl; }
                            if (st == 0 && len == 1 && seed == 1) samples.add (langsN[lg] + ": " + t.replace ("\n", " / "));
                        }
            for (auto& x : samples) std::cout << "  " << x << std::endl;
            check (langsN.size() == 8 && badL == 0, "7 lingue oltre all'inglese: testi puliti (" + juce::String (badL) + " difettosi)");
            check (missing == 0, "la parola digitata in inglese arriva tradotta (freedom -> liberdade, \xe8\x87\xaa\xe7\x94\xb1...): mancante in " + juce::String (missing));
            WriterRequest it { "night", 0, 0, 1, 7 }; it.language = 5;
            bool okIt = true;
            for (int sd = 1; sd < 60; ++sd) { it.seed = sd; auto t = Writer::write (it); okIt = okIt && ! t.contains ("di la notte"); }
            check (okIt, "italiano: \"parlarti della notte\", non \"di la notte\"");
            check (Writer::aiSystemPrompt (3).contains ("Japanese") && Writer::aiSystemPrompt (1).contains ("Patwa") && Writer::aiSystemPrompt (0).contains ("Black American"),
                   "lo scrittore AI riceve la lingua giusta");
        }

        // giapponese e cinese: senza spazi, il taglio va per sillabe (non una frase intera come "parola")
        {
            auto mk = [] (const juce::String& txt, double step)
            {
                Alignment al; double t = 0.1;
                for (int i = 0; i < txt.length(); ++i)
                {
                    const auto c = txt[i];
                    al.chars.add (juce::String::charToString (c));
                    const bool punct = c == 0x3002 || c == 0x3001 || c == 0xFF1F || c == 0xFF0C;
                    al.starts.push_back (t); al.ends.push_back (punct ? t : t + step);
                    t += punct ? 0.25 : step;
                }
                return declaredWords (al);
            };
            auto ja = mk (juce::String::fromUTF8 ("\xe4\xbd\x8e\xe9\x9f\xb3\xe3\x81\xaf\xe5\x98\x98\xe3\x82\x92\xe3\x81\xa4\xe3\x81\x8b\xe3\x81\xaa\xe3\x81\x84\xe3\x80\x82"), 0.11);   // 低音は嘘をつかない。
            auto zh = mk (juce::String::fromUTF8 ("\xe4\xbd\x8e\xe9\x9f\xb3\xe4\xb8\x8d\xe4\xbc\x9a\xe8\xaf\xb4\xe8\xb0\x8e\xe3\x80\x82"), 0.21);               // 低音不会说谎。
            juce::String jt, zt; for (auto& w : ja) jt << w.text << "|"; for (auto& w : zh) zt << w.text << "|";
            std::cout << "  giapponese: " << jt << "   cinese: " << zt << std::endl;
            bool punctInside = jt.containsChar (0x3002) || zt.containsChar (0x3002);
            check (ja.size() >= 4 && ja.size() <= 6 && zh.size() == 6 && ! punctInside && ja.back().sentenceEnd && zh.back().sentenceEnd,
                   "giapponese a pezzi di due more, cinese una sillaba per fetta, punteggiatura fuori dalle fette");
        }
        if (printTexts)
        {
            const char* words[] = { "freedom", "the night", "sweat", "my mother's house", "concrete" };
            for (int s = 0; s < styles.size(); ++s)
            {
                std::cout << "\n--- " << styles[s] << " ---\n";
                for (int k = 0; k < 2; ++k)
                    std::cout << Writer::write ({ words[(s + k) % 5], s, (s + k * 3) % 8, k == 0 ? 1 : 2, 1000 + s * 31 + k }) << "\n\n";
                std::cout << "[LINE] " << Writer::write ({ words[(s + 2) % 5], s, 2, 0, 77 + s }) << "\n";
            }
        }
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== PAROLE DAI TEMPI ==" << std::endl;
    {
        const juce::String text = "[low, unhurried] Hello, world. It's late-night radio!";
        Alignment al; double t = 0.1; int depth = 0;
        for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
        {
            const auto c = *p;
            if (c == '[') ++depth;
            const bool silent = depth > 0 || ! (juce::CharacterFunctions::isLetterOrDigit (c) || c == '\'' || c == '-');
            al.chars.add (juce::String::charToString (c)); al.starts.push_back (t); al.ends.push_back (silent ? t : t + 0.05);
            if (! silent) t += 0.05; else if (c == ' ' || c == ',' || c == '.') t += 0.03;
            if (c == ']') --depth;
        }
        auto w = wordsFromAlignment (al, 48000.0, 48000 * 5);
        juce::String got; for (auto& x : w) got << x.text << (x.sentenceEnd ? "." : (x.clauseEnd ? "," : "")) << " ";
        std::cout << "  parole: " << got << std::endl;
        check (w.size() == 5, "5 parole trovate, tag ignorati");
        check (w.size() == 5 && w[0].text == "Hello" && w[0].clauseEnd && w[1].sentenceEnd && w[2].text == "It's" && w[3].text == "late-night" && w[4].sentenceEnd,
               "testo e punteggiatura delle parole corretti");
        check (stripTags ("A: [whispering] Say it.\nB: No.") == "Say it. No.", "pulizia di tag e prefissi A:/B:");
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== LA MAPPA DELLE PAROLE SU VOCI VERE ==" << std::endl;
    {
        // profili sonori di quattro frasi generate davvero da ElevenLabs (eleven_v4), con i tempi che ha dichiarato
        auto all = juce::JSON::parse (juce::File (__FILE__).getSiblingFile ("real_profiles.json").loadFileAsString());
        auto mapClip = [&] (const char* name)
        {
            std::vector<Word> words;
            auto c = all[juce::Identifier (name)];
            if (! c.isObject()) return words;
            static const juce::String b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            Profile pr; pr.hop = (double) c["hop"] / 1000.0;
            auto cv = [] (const juce::String& str, std::vector<float>& out)
            {
                for (auto q = str.getCharPointer(); ! q.isEmpty(); ++q)
                    out.push_back (*q == '/' ? 0.0f : (float) std::pow (10.0, -(double) b64.indexOfChar (*q) / 20.0));
            };
            cv (c["bb"].toString(), pr.bb); cv (c["lo"].toString(), pr.lo);
            Alignment al;
            const auto chars = c["c"].toString();
            for (int i = 0; i < chars.length(); ++i)
            {
                al.chars.add (chars.substring (i, i + 1));
                al.starts.push_back ((double) (*c["s"].getArray())[i] / 1000.0);
                al.ends.push_back ((double) (*c["e"].getArray())[i] / 1000.0);
            }
            if (auto* seg = c["seg"].getArray()) for (auto& g : *seg) al.lineStarts.push_back ((int) (*g.getArray())[0]);
            return mapWords (declaredWords (al), pr, 48000.0, (int) ((double) pr.bb.size() * pr.hop * 48000.0));
        };
        auto ms = [] (int samples) { return (int) std::lround (samples / 48.0); };
        auto near = [] (int a, int b, int tol = 12) { return std::abs (a - b) <= tol; };
        auto find = [] (const std::vector<Word>& w, const char* text, int nth = 0) -> const Word*
        {
            for (auto& x : w) if (x.text == text && nth-- == 0) return &x;
            return nullptr;
        };

        auto r1 = mapClip ("r1");      // "[low, unhurried] Say it slow. Freedom."
        auto* say = find (r1, "Say"); auto* slow = find (r1, "slow"); auto* fre = find (r1, "Freedom");
        check (r1.size() == 4 && say && slow && fre, "voce vera: 4 parole trovate");
        if (say && slow && fre)
        {
            std::cout << "  Say: inizio " << ms (say->start) << " ms, appoggio " << ms (say->anchor) << " ms (ElevenLabs dichiarava 320)   slow: " << ms (slow->start) << " / " << ms (slow->anchor)
                      << " (dichiarato 720)   Freedom: " << ms (fre->start) << " / " << ms (fre->anchor) << " (dichiarato 2080)" << std::endl;
            check (near (ms (say->start), 135) && near (ms (say->anchor), 360), "\"Say\": la S lunga parte 2 decimi prima del tempo dichiarato e non viene tagliata; l'appoggio e' sulla vocale");
            check (near (ms (slow->start), 565) && near (ms (slow->anchor), 810), "\"slow\": inizio sulla S, appoggio sulla vocale");
            check (near (ms (fre->start), 1875) && near (ms (fre->anchor), 2180), "\"Freedom\" dopo la pausa: inizio sulla F, appoggio sulla vocale");
        }
        auto r2 = mapClip ("r2");      // dialogo: la seconda voce e' dichiarata quasi mezzo secondo prima di dove suona
        auto* im = find (r2, "I'm"); auto* still = find (r2, "still");
        check (r2.size() == 6 && im && still, "dialogo vero: 6 parole, le due battute non si incollano");
        if (im && still)
        {
            std::cout << "  I'm: inizio " << ms (im->start) << " ms (ElevenLabs dichiarava 1120)   still: " << ms (still->start) << " / " << ms (still->anchor) << std::endl;
            check (near (ms (im->start), 1580), "dialogo vero: la seconda voce viene trovata dove suona davvero, non dove era dichiarata");
            check (near (ms (still->start), 435) && near (ms (still->anchor), 590), "\"still\": la S prima della T resta con la parola");
        }
        auto c3 = mapClip ("c3");      // dialogo a 4 battute con [laughs]
        auto* laugh = find (c3, "(laughs)"); auto* thats = find (c3, "That's"); auto* stop = find (c3, "stop"); auto* kick = find (c3, "kick");
        check (c3.size() == 17 && laugh && thats && stop && kick, "dialogo vero a 4 battute: 16 parole + la risata come fetta a se'");
        if (laugh && thats && stop && kick)
        {
            check (near (ms (laugh->start), 970) && near (ms (thats->start), 1820), "la risata finisce dove comincia \"That's\"");
            check (near (ms (kick->start), 2265) && near (ms (kick->anchor), 2315), "\"kick\": inizio sullo scoppio della K");
            check (near (ms (stop->start), 5855) && near (ms (stop->anchor), 6035), "\"stop\" (dichiarato 3 decimi dopo): ritrovato con la sua S");
        }
        auto c1 = mapClip ("c1");      // voce roca da predicatore
        auto* some = find (c1, "Somebody"); auto* where = find (c1, "where");
        check (c1.size() == 18 && some && where && near (ms (some->start), 125) && near (ms (some->anchor), 350) && near (ms (where->anchor), 2260),
               "voce roca da predicatore: 18 parole, attacchi giusti");
        bool ordered = true;
        for (auto* v : { &r1, &r2, &c1, &c3 })
            for (size_t i = 0; i < v->size(); ++i)
            {
                const auto& w = (*v)[i];
                ordered = ordered && w.start <= w.anchor && w.anchor < w.end && (i == 0 || w.start >= (*v)[i - 1].end - 1);
            }
        check (ordered, "parole in ordine, senza sovrapposizioni, appoggio sempre dentro la parola");
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== MOTORE: FLUID ==" << std::endl;
    {
        // parlato continuo: un tono che non si ferma mai, diviso in 8 parole attaccate da 250 ms (a 120 BPM = un ottavo)
        const double sr = 48000.0;
        Take::Ptr t = new Take();
        const int wl = (int) (0.25 * sr), n = 8;
        t->audio.setSize (1, wl * n + 4800); t->audio.clear();
        for (int i = 0; i < wl * n; ++i) t->audio.setSample (0, i, (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * 180.0 * i / sr)));
        for (int w = 0; w < n; ++w) { Word wd; wd.start = w * wl; wd.end = (w + 1) * wl; wd.anchor = wd.start; wd.text = "w" + juce::String (w); wd.sentenceEnd = w == n - 1; t->words.push_back (wd); }
        t->buildPhrases();
        auto dips = [&] (float fluid)
        {
            PlaySettings ps; ps.mode = modeFlow; ps.pattern = patternNames().indexOf ("STRAIGHT 8"); ps.gate = 1.0f; ps.fluid = fluid; ps.accent = 0.0f;
            auto out = runEngine (*t, ps, 120.0, 2.2, 60);
            // finestre da 2 ms: quante scendono sotto metà del livello pieno, fra 0.1 s e 1.9 s
            int d = 0; const int win = 96;
            for (int i = (int) (0.10 * sr); i + win < (int) (1.90 * sr); i += win)
                if (out.getRMSLevel (0, i, win) < 0.5f * 0.5f * 0.7071f) ++d;
            return d;
        };
        const int d0 = dips (0.0f), d1 = dips (1.0f);
        std::cout << "  buchi nel suono: FLUID 0 -> " << d0 << ", FLUID 1 -> " << d1 << std::endl;
        check (d0 > 0 && d1 == 0, "FLUID: dove il parlato era continuo resta continuo (nessuna cucitura)");
    }

    std::cout << "\n== MOTORE: L'APPOGGIO SUL BEAT ==" << std::endl;
    {
        // parole fatte di un soffio piano (la consonante, 100 ms) e poi un tono forte (la vocale): sul beat deve cadere il tono
        const double sr = 48000.0, pre = 0.100, tone = 0.12, gap = 0.03;
        Take::Ptr t = new Take();
        const int n = 8, pl = (int) (pre * sr), tl = (int) (tone * sr), gl = (int) (gap * sr);
        t->audio.setSize (1, n * (pl + tl + gl) + 4800); t->audio.clear();
        auto* d = t->audio.getWritePointer (0);
        juce::Random rng (5);
        for (int w = 0; w < n; ++w)
        {
            const int a = w * (pl + tl + gl);
            for (int i = 0; i < pl; ++i) d[a + i] = 0.02f * (rng.nextFloat() * 2.0f - 1.0f);
            for (int i = 0; i < tl; ++i)
            {
                const double x = (double) i / sr;
                d[a + pl + i] = (float) (0.6 * juce::jmin (1.0, x / 0.002) * juce::jmin (1.0, (tone - x) / 0.02) * std::sin (juce::MathConstants<double>::twoPi * 220.0 * x));
            }
            Word wd; wd.start = a; wd.anchor = a + pl; wd.end = a + pl + tl + gl; wd.text = "w" + juce::String (w + 1); wd.sentenceEnd = w == n - 1;
            t->words.push_back (wd);
        }
        t->buildPhrases();
        PlaySettings ps; ps.mode = modeFlow; ps.gate = 0.8f; ps.rate = 1; ps.accent = 0.0f;
        auto names = patternNames();

        ps.pattern = names.indexOf ("STRAIGHT 8");
        auto out = runEngine (*t, ps, 120.0, 2.4, 60);
        auto on = onsetsOf (out, sr, 0.2f);                      // solo i toni forti
        std::vector<double> got (on.begin() + (on.empty() ? 0 : 1), on.end()), exp;
        for (int i = 1; i < n; ++i) exp.push_back (0.25 * i);
        std::cout << "  STRAIGHT 8: " << on.size() << " vocali; la prima a " << juce::String (on.empty() ? -1.0 : on[0] * 1000.0, 1)
                  << " ms, le altre fuori griglia al massimo " << juce::String (maxGridError (got, exp) * 1000.0, 2) << " ms" << std::endl;
        check ((int) on.size() == n && maxGridError (got, exp) < 0.003, "FLOW: dalla seconda parola in poi la vocale cade esatta sul passo");
        check (! on.empty() && on[0] > 0.050 && on[0] < 0.068, "FLOW: la prima parola (nessun anticipo possibile) tiene 60 ms di attacco");
        // il soffio si sente prima del passo?
        bool pickup = true;
        for (int i = 1; i < n; ++i) pickup = pickup && out.getMagnitude (0, (int) ((0.25 * i - 0.06) * sr), (int) (0.04 * sr)) > 0.008f;
        check (pickup, "FLOW: la consonante suona prima del passo, per intero");

        ps.pattern = names.indexOf ("SIXTEENS");
        out = runEngine (*t, ps, 120.0, 1.4, 60);
        on = onsetsOf (out, sr, 0.2f);
        got.assign (on.begin() + (on.empty() ? 0 : 1), on.end()); exp.clear();
        for (int i = 1; i < n; ++i) exp.push_back (0.125 * i);
        std::cout << "  SIXTEENS: " << on.size() << " vocali, fuori griglia al massimo " << juce::String (maxGridError (got, exp) * 1000.0, 2) << " ms" << std::endl;
        check ((int) on.size() == n && maxGridError (got, exp) < 0.003, "FLOW fitto (sedicesimi): l'attacco si accorcia ma la vocale resta sul passo");

        ps.pattern = names.indexOf ("NATURAL 1/16");
        out = runEngine (*t, ps, 120.0, 2.6, 60);
        on = onsetsOf (out, sr, 0.2f);
        double offGrid = 0;
        for (size_t i = 1; i < on.size(); ++i) { const double q = on[i] / 0.125; offGrid = juce::jmax (offGrid, std::abs (q - std::round (q)) * 0.125); }
        check ((int) on.size() == n && offGrid < 0.003, "NATURAL: il fraseggio resta, le vocali vanno sui sedicesimi");
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== MOTORE: PAROLE A TEMPO ==" << std::endl;
    {
        auto take = makeTake (12);
        PlaySettings ps; ps.mode = modeFlow; ps.gate = 0.8f; ps.rate = 1;
        auto find = [] (const char* name) { auto n = patternNames(); return n.indexOf (name); };

        ps.pattern = find ("STRAIGHT 8");
        {
            auto out = runEngine (*take, ps, 120.0, 4.0, 60);
            auto on = onsetsOf (out, 48000.0);
            std::vector<double> exp; for (int i = 0; i < 12; ++i) exp.push_back (0.25 * i);
            std::cout << "  STRAIGHT 8: " << on.size() << " attacchi, errore massimo " << juce::String (maxGridError (on, exp) * 1000.0, 2) << " ms" << std::endl;
            check (on.size() == 12 && maxGridError (on, exp) < 0.003, "STRAIGHT 8 a 120 bpm: 12 parole sugli ottavi");
        }
        ps.pattern = find ("OFFBEAT");
        {
            auto out = runEngine (*take, ps, 124.0, 4.0, 60);
            auto on = onsetsOf (out, 48000.0);
            const double beat = 60.0 / 124.0;
            // (dalla 0.6.2 la prima parola suona sul tasto, qui sul battere; le altre in levare)
            std::vector<double> exp = { 0.0 }; for (int i = 0; i < 6; ++i) exp.push_back (beat * (0.5 + i));
            check (on.size() >= 7 && maxGridError (on, exp) < 0.003, "OFFBEAT a 124 bpm: la prima parola sul tasto, le altre in levare");
        }
        ps.pattern = find ("SIXTEENS"); ps.swing = 0.66f; ps.gate = 0.6f;
        {
            auto out = runEngine (*take, ps, 120.0, 2.0, 60);
            auto on = onsetsOf (out, 48000.0);
            std::vector<double> exp; for (int i = 0; i < 12; ++i) exp.push_back (0.125 * i + ((i & 1) ? 0.66 * 0.5 * 0.125 : 0.0));
            check (on.size() == 12 && maxGridError (on, exp) < 0.003, "SIXTEENS con swing: i sedicesimi dispari arrivano in ritardo");
        }
        ps.swing = 0; ps.gate = 0.8f;
        ps.pattern = find ("TRESILLO");
        {
            auto out = runEngine (*take, ps, 120.0, 4.0, 60);
            auto on = onsetsOf (out, 48000.0);
            const double s = 0.125; std::vector<double> exp = { 0, 3 * s, 6 * s, 8 * s, 11 * s, 14 * s, 16 * s, 19 * s };
            check (on.size() >= 8 && maxGridError (on, exp) < 0.003, "TRESILLO: 3-3-2");
        }
        ps.pattern = find ("TRIPLET");
        {
            auto out = runEngine (*take, ps, 120.0, 3.0, 60);
            auto on = onsetsOf (out, 48000.0);
            std::vector<double> exp; for (int i = 0; i < 12; ++i) exp.push_back (i * (2.0 / 12.0));
            check (on.size() == 12 && maxGridError (on, exp) < 0.003, "TRIPLET: terzine di ottavi");
        }
        ps.pattern = find ("NATURAL 1/16");
        {
            auto out = runEngine (*take, ps, 120.0, 4.0, 60);
            auto on = onsetsOf (out, 48000.0);
            double worst = 0; for (auto o : on) { const double q = o / 0.125; worst = juce::jmax (worst, std::abs (q - std::round (q)) * 0.125); }
            std::cout << "  NATURAL 1/16: " << on.size() << " attacchi, fuori griglia al massimo " << juce::String (worst * 1000.0, 2) << " ms" << std::endl;
            check (on.size() >= 10 && worst < 0.003, "NATURAL 1/16: fraseggio proprio, ma ogni parola su un sedicesimo");
        }
        ps.pattern = find ("STRAIGHT 8");
        {
            // nota suonata a metà fra due passi: la prima parola suona subito (dalla 0.6.2), la seconda è già sul passo
            auto out = runEngine (*take, ps, 120.0, 3.0, 60, 0.10);
            auto on = onsetsOf (out, 48000.0);
            if (on.size() >= 3) std::cout << "  nota a 0,10 s: attacchi a " << juce::String (on[0], 3) << ", " << juce::String (on[1], 3) << ", " << juce::String (on[2], 3) << " s" << std::endl;
            check (on.size() >= 3 && std::abs (on[0] - 0.10) < 0.004 && std::abs (on[1] - 0.25) < 0.003 && std::abs (on[2] - 0.50) < 0.003,
                   "nota fuori tempo: la prima parola suona subito, dalla seconda si è sul passo");
            // con WHOLE WORDS la prima parola (0,24 s) non sta nei 0,15 s che mancano all'ottavo dopo: la seconda va su quello successivo
            auto pw = ps; pw.fit = true;
            auto ow = onsetsOf (runEngine (*take, pw, 120.0, 3.0, 60, 0.10), 48000.0);
            check (ow.size() >= 3 && std::abs (ow[0] - 0.10) < 0.004 && std::abs (ow[1] - 0.50) < 0.003 && std::abs (ow[2] - 0.75) < 0.003,
                   "nota fuori tempo con WHOLE WORDS: la prima parola suona intera, la seconda va sul passo dopo la sua fine");
            // tasto appena prima dell'ottavo (0,20 s): la parola suona subito e vale per quel colpo, niente inciampo
            auto oe = onsetsOf (runEngine (*take, ps, 120.0, 3.0, 60, 0.20), 48000.0);
            check (oe.size() >= 3 && std::abs (oe[0] - 0.20) < 0.004 && std::abs (oe[1] - 0.50) < 0.003,
                   "tasto 50 ms prima del passo: la parola suona subito e vale per quel passo");
            // nota suonata 20 ms in ritardo: parte subito, poi resta in griglia
            auto out2 = runEngine (*take, ps, 120.0, 3.0, 60, 0.02);
            auto on2 = onsetsOf (out2, 48000.0);
            check (on2.size() > 2 && std::abs (on2[0] - 0.02) < 0.004 && std::abs (on2[1] - 0.25) < 0.003, "nota 20 ms in ritardo: parte subito e torna in griglia");
            // trasporto fermo: parte subito
            auto out3 = runEngine (*take, ps, 120.0, 3.0, 60, 0.137, -1.0, false);
            auto on3 = onsetsOf (out3, 48000.0);
            check (on3.size() > 2 && std::abs (on3[0] - 0.137) < 0.004 && std::abs ((on3[1] - on3[0]) - 0.25) < 0.003, "trasporto fermo: parte subito, a tempo col BPM");
            // rilascio della nota: le parole si fermano
            auto out4 = runEngine (*take, ps, 120.0, 3.0, 60, 0.0, 0.9);
            auto on4 = onsetsOf (out4, 48000.0);
            check (on4.size() == 4, "nota rilasciata: il flusso si ferma (" + juce::String ((int) on4.size()) + " parole)");
        }
        {
            ps.breath = 2;   // BAR: dopo ogni frase (4 parole) si riparte dalla battuta successiva
            auto out = runEngine (*take, ps, 120.0, 7.0, 60);
            auto on = onsetsOf (out, 48000.0);
            const bool ok = on.size() == 12 && std::abs (on[4] - 2.0) < 0.003 && std::abs (on[8] - 4.0) < 0.003;
            check (ok, "BREATH = BAR: ogni frase riparte dall'inizio della battuta");
            ps.breath = 0;
        }
        {
            ps.loop = true;
            auto out = runEngine (*take, ps, 120.0, 9.0, 60);
            auto on = onsetsOf (out, 48000.0);
            check (on.size() > 12 && std::abs (on[12] - 4.0) < 0.003, "LOOP: finita la frase, riparte dalla battuta successiva");
            ps.loop = false;
        }
        {
            ps.unit = 1; ps.pattern = find ("THE ONE"); ps.gate = 2.0f;
            auto out = runEngine (*take, ps, 120.0, 7.0, 60);
            auto on = onsetsOf (out, 48000.0, 0.02f);
            // ogni frase (4 parole) parte sull'uno: gli attacchi 0, 4, 8 devono essere a 0 s, 2 s, 4 s
            const bool ok = on.size() == 12 && std::abs (on[0]) < 0.003 && std::abs (on[4] - 2.0) < 0.003 && std::abs (on[8] - 4.0) < 0.003;
            check (ok, "THE ONE con unità PHRASES: una frase intera su ogni battuta");
            ps.unit = 0; ps.gate = 0.8f;
        }
        {
            // trasporto che salta (loop di Live): niente raffica di parole, si riaggancia alla griglia
            const double sr = 48000.0; const int block = 256;
            Engine e; e.prepare (sr); e.setTake (take.get());
            ps.pattern = find ("STRAIGHT 8"); ps.loop = true;
            Transport tr; tr.bpm = 120.0; tr.playing = true;
            juce::AudioBuffer<float> out (2, (int) (sr * 4)); out.clear();
            juce::AudioBuffer<float> buf (2, block);
            for (int pos = 0; pos + block <= out.getNumSamples(); pos += block)
            {
                buf.clear(); juce::MidiBuffer midi;
                if (pos == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
                const double tSec = (double) pos / sr;
                tr.ppq = std::fmod (tSec * 2.0, 2.0);          // loop di 2 quarti
                e.process (buf, midi, tr, ps);
                out.copyFrom (0, pos, buf, 0, 0, block);
            }
            auto on = onsetsOf (out, sr);
            double worst = 0; for (auto o : on) { const double q = o / 0.25; worst = juce::jmax (worst, std::abs (q - std::round (q)) * 0.25); }
            check (on.size() >= 14 && on.size() <= 17 && worst < 0.008, "trasporto in loop: " + juce::String ((int) on.size()) + " parole in 4 s, sempre in griglia");
            ps.loop = false;
        }
        {
            PlaySettings pk; pk.mode = modeOneShot;
            auto a = runEngine (*take, pk, 120.0, 4.0, 60);
            auto b = runEngine (*take, pk, 120.0, 4.0, 72);
            auto lastLoud = [] (const juce::AudioBuffer<float>& x) { int l = 0; for (int i = 0; i < x.getNumSamples(); i += 48) if (x.getMagnitude (0, i, 48) > 0.01f) l = i; return l / 48000.0; };
            std::cout << "  TAKE: C3 dura " << juce::String (lastLoud (a), 2) << " s, C4 dura " << juce::String (lastLoud (b), 2) << " s" << std::endl;
            check (std::abs (lastLoud (a) - 2.84) < 0.05 && std::abs (lastLoud (b) - 1.42) < 0.05, "1-SHOT: C3 = originale, C4 = un'ottava sopra (metà durata)");
            auto a2 = runEngine (*take, pk, 120.0, 4.0, 60, 0.0, 0.5);
            check (std::abs (lastLoud (a2) - 2.84) < 0.05, "1-SHOT: va fino in fondo anche se lasci il tasto");
            {
                // 1-SHOT è a una voce: la nota nuova taglia la precedente
                const double sr = 48000.0; const int block = 256;
                Engine e; e.prepare (sr); e.setTake (take.get());
                juce::AudioBuffer<float> out (2, (int) (sr * 4)); out.clear(); juce::AudioBuffer<float> buf (2, block);
                Transport tr; tr.playing = false;
                for (int pos = 0; pos + block <= out.getNumSamples(); pos += block)
                {
                    buf.clear(); juce::MidiBuffer midi;
                    if (pos == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
                    if (pos == 256 * 188) midi.addEvent (juce::MidiMessage::noteOn (1, 72, 1.0f), 0);    // a circa 1 s
                    e.process (buf, midi, tr, pk);
                    out.copyFrom (0, pos, buf, 0, 0, block);
                }
                check (std::abs (lastLoud (out) - (188.0 * 256.0 / 48000.0 + 1.42)) < 0.05, "1-SHOT: una voce sola, la nota nuova taglia la precedente");
            }
            pk.mode = modeClassic; pk.releaseMs = 30.0f;
            auto g = runEngine (*take, pk, 120.0, 2.0, 60, 0.0, 0.5);
            check (std::abs (lastLoud (g) - 0.53) < 0.04, "CLASSIC: rilasciando il tasto la voce si ferma (con il release)");
            pk.mode = modeSlice; pk.unit = 0; pk.slicePlay = 0;
            auto c = runEngine (*take, pk, 120.0, 1.0, Engine::baseNote + 3, 0.0, 0.05);
            auto on = onsetsOf (c, 48000.0);
            check (on.size() == 1 && std::abs (lastLoud (c) - 0.2) < 0.03, "SLICE a parole, TRIGGER: un tasto = una parola intera");
            pk.slicePlay = 1;
            auto c2 = runEngine (*take, pk, 120.0, 1.0, Engine::baseNote + 3, 0.0, 0.08);
            check (lastLoud (c2) < 0.14, "SLICE, GATE: la parola si ferma quando lasci il tasto");
            pk.slicePlay = 2;
            auto c3 = runEngine (*take, pk, 120.0, 4.0, Engine::baseNote + 3);
            check (onsetsOf (c3, 48000.0).size() == 9, "SLICE, THRU: da quella parola prosegue fino alla fine");
            auto c4 = runEngine (*take, pk, 120.0, 4.0, Engine::baseNote + 3, 0.0, 0.6);
            check (std::abs (lastLoud (c4) - 0.63) < 0.05, "SLICE, THRU: si ferma quando lasci il tasto");
            pk.slicePlay = 0; pk.unit = 1;
            auto d2 = runEngine (*take, pk, 120.0, 2.0, Engine::baseNote + 1);
            check (onsetsOf (d2, 48000.0).size() == 4, "SLICE a frasi: un tasto = una frase (4 parole)");
            bool finite = true; for (auto* buf : { &a, &b, &c, &c3, &d2, &g }) for (int i = 0; i < buf->getNumSamples(); ++i) finite = finite && std::isfinite (buf->getSample (0, i));
            check (finite, "nessun valore non valido in uscita dal motore");
        }
        {
            // WHOLE WORDS: sui sedicesimi (125 ms) una parola da 240 ms occupa due passi invece di essere tagliata
            PlaySettings pw; pw.mode = modeFlow; pw.pattern = find ("SIXTEENS"); pw.gate = 1.0f; pw.fit = true;
            auto out = runEngine (*take, pw, 120.0, 4.0, 60);
            auto on = onsetsOf (out, 48000.0);
            double worst = 0, minGap = 10; for (size_t i = 0; i < on.size(); ++i) { const double q = on[i] / 0.125; worst = juce::jmax (worst, std::abs (q - std::round (q)) * 0.125); if (i > 0) minGap = juce::jmin (minGap, on[i] - on[i - 1]); }
            check (on.size() == 12 && worst < 0.003 && minGap > 0.24, "WHOLE WORDS: nessuna parola tagliata, attacchi sempre in griglia (distanza minima " + juce::String (minGap * 1000.0, 0) + " ms)");
        }
        {
            // stampa offline del flow: battute intere
            PlaySettings pf; pf.mode = modeFlow; pf.pattern = find ("STRAIGHT 8"); pf.gate = 0.8f;
            auto r = renderOffline (*take, pf, nullptr, 124.0, 48000.0);
            const double bar = 4.0 * 60.0 / 124.0 * 48000.0;
            const double bars = (double) r.getNumSamples() / bar;
            std::cout << "  stampa flow: " << juce::String (bars, 4) << " battute" << std::endl;
            check (std::abs (bars - std::round (bars)) < 0.0005 && bars >= 1.99, "flow stampato: lunghezza a battute intere");
        }
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== SING: ANALISI DELLA VOCE ==" << std::endl;
    {
        const double sr = 48000.0;
        std::vector<std::vector<double>> spec = { { 110 }, { 147, 165 }, { 196 }, { 220, 196, 175 }, { 131 }, { 262 } };
        std::vector<int> vs;
        auto t = makeVoiceTake (spec, 0.16, 0.05, 0.05, 3, &vs);
        std::vector<double> truth; for (auto& w : spec) for (double h : w) truth.push_back (h);
        const auto& pm = *t->pitch;
        const int S = pm.syllCount.load();
        float worst = 0.0f; double worstAnchor = 0.0;
        for (int i = 0; i < juce::jmin (S, (int) truth.size()); ++i)
        {
            worst = juce::jmax (worst, std::abs (pm.sylls[(size_t) i].midi - hzToMidi (truth[(size_t) i])));
            worstAnchor = juce::jmax (worstAnchor, std::abs ((double) (pm.sylls[(size_t) i].anchor - vs[(size_t) i]) / sr));
        }
        std::cout << "  sillabe trovate " << S << " su " << truth.size() << "; nota sbagliata al massimo di " << juce::String (worst, 2)
                  << " semitoni; attacco della vocale fuori al massimo di " << juce::String (worstAnchor * 1000.0, 1) << " ms" << std::endl;
        check (S == (int) truth.size(), "analisi: tutte le sillabe trovate (9), né una di più né una di meno");
        check (worst < 0.35f, "analisi: la nota di ogni sillaba è giusta entro un terzo di semitono");
        check (worstAnchor < 0.030, "analisi: l'attacco di ogni vocale è trovato entro 30 ms");
        check (std::abs (pm.medianMidi - hzToMidi (175.0)) < 4.0f, "analisi: il registro della voce è quello giusto");

        //---- senza cambiare niente, quello che esce è quello che c'era
        PlaySettings ps; ps.mode = modeClassic; ps.stretch = true; ps.attackMs = 0.5f;
        const double len = (double) t->length() / sr;
        auto out = runEngine (*t, ps, 120.0, len + 0.4, 60);
        double best = 0.0; int bestLag = 0;
        {
            const float* a = t->audio.getReadPointer (0); const float* b = out.getReadPointer (0);
            const int n = t->length();
            double ea = 0; for (int i = 0; i < n; ++i) ea += (double) a[i] * a[i];
            for (int lag = 0; lag < 1400; lag += 1)
            {
                double c = 0, eb = 0;
                for (int i = 0; i < n; i += 3) { c += (double) a[i] * b[i + lag]; eb += (double) b[i + lag] * b[i + lag]; }
                const double r = c / std::sqrt (juce::jmax (1.0e-12, (ea / 3.0) * eb));
                if (r > best) { best = r; bestLag = lag; }
            }
        }
        std::cout << "  SING senza cambi: somiglianza con l'originale " << juce::String (best, 4) << " (ritardo " << juce::String (bestLag / 48.0, 1) << " ms)" << std::endl;
        check (best > 0.97, "SING a riposo: la voce esce uguale a prima (somiglianza > 0.97)");
        check (bestLag / 48.0 < 22.0, "SING: il ritardo interno resta sotto i 22 ms");

        //---- il tasto cambia la nota, non la durata
        auto up = runEngine (*t, ps, 120.0, len + 0.4, 65);
        PitchRead pr (up, sr);
        const double lat = bestLag / sr;
        float worstUp = 0.0f; int k = 0;
        for (auto& w : spec) for (double h : w)
        {
            const double a = (double) vs[(size_t) k] / sr + lat;
            worstUp = juce::jmax (worstUp, std::abs (pr.midi (a + 0.04, a + 0.12) - (hzToMidi (h) + 5.0f)));
            ++k;
        }
        const double endSame = lastLoud (out, sr), endUp = lastLoud (up, sr);
        PlaySettings old = ps; old.stretch = false;
        const double endOld = lastLoud (runEngine (*t, old, 120.0, len + 0.4, 65), sr);
        std::cout << "  tasto 5 semitoni sopra: errore massimo " << juce::String (worstUp, 2) << " semitoni; durata " << juce::String (endUp, 3) << " s (a riposo "
                  << juce::String (endSame, 3) << " s, col motore di prima " << juce::String (endOld, 3) << " s)" << std::endl;
        check (worstUp < 0.3f, "STRETCH sui tasti: +5 semitoni giusti su ogni sillaba");
        check (std::abs (endUp - endSame) < 0.02, "STRETCH sui tasti: la durata non cambia con la nota");
        check (endOld < endSame * 0.80, "senza STRETCH resta tutto com'era: più acuto = più corto");

        //---- TIMBRE sposta il colore, non la nota
        PlaySettings pf = ps; pf.formant = 4.0f;
        auto bright = runEngine (*t, pf, 120.0, len + 0.4, 60);
        pf.formant = -4.0f;
        auto dark = runEngine (*t, pf, 120.0, len + 0.4, 60);
        PitchRead pb (bright, sr), pd (dark, sr);
        float worstF = 0.0f; k = 0;
        for (auto& w : spec) for (double h : w)
        {
            const double a = (double) vs[(size_t) k] / sr + lat;
            worstF = juce::jmax (worstF, std::abs (pb.midi (a + 0.04, a + 0.12) - hzToMidi (h)));
            worstF = juce::jmax (worstF, std::abs (pd.midi (a + 0.04, a + 0.12) - hzToMidi (h)));
            ++k;
        }
        const double b0 = brightness (out), b1 = brightness (bright), b2 = brightness (dark);
        std::cout << "  TIMBRE: chiarezza " << juce::String (b2, 4) << " (scuro)  " << juce::String (b0, 4) << " (naturale)  " << juce::String (b1, 4)
                  << " (chiaro); la nota si sposta al massimo di " << juce::String (worstF, 2) << " semitoni" << std::endl;
        check (b1 > b0 * 1.15 && b2 < b0 * 0.87, "TIMBRE: a destra più chiaro, a sinistra più scuro");
        check (worstF < 0.3f, "TIMBRE: la nota non si muove");

        //---- TUNE
        auto scales = scale::names();
        PlaySettings pt = ps; pt.tune = true; pt.lock = 1.0f; pt.key = 9; pt.scale = scales.indexOf ("ROOT ONLY");
        PitchRead p1 (runEngine (*t, pt, 120.0, len + 0.4, 60), sr);
        float worstRoot = 0.0f; k = 0;
        for (auto& w : spec) for (size_t q = 0; q < w.size(); ++q)
        {
            const double a = (double) vs[(size_t) k] / sr + lat;
            worstRoot = juce::jmax (worstRoot, pitchClassError (p1.midi (a + 0.05, a + 0.13), 9));
            ++k;
        }
        pt.scale = scales.indexOf ("MINOR PENTA");
        PitchRead p2 (runEngine (*t, pt, 120.0, len + 0.4, 60), sr);
        float worstPenta = 0.0f; k = 0;
        for (auto& w : spec) for (double h : w)
        {
            const double a = (double) vs[(size_t) k] / sr + lat;
            worstPenta = juce::jmax (worstPenta, std::abs (p2.midi (a + 0.05, a + 0.13) - scale::snap (hzToMidi (h), 9, pt.scale)));
            ++k;
        }
        pt.scale = 0;                                             // PLAYED KEY
        PitchRead p3 (runEngine (*t, pt, 120.0, len + 0.4, 64), sr);
        float worstKey = 0.0f, farthest = 0.0f; k = 0;
        for (auto& w : spec) for (size_t q = 0; q < w.size(); ++q)
        {
            const double a = (double) vs[(size_t) k] / sr + lat;
            const float m = p3.midi (a + 0.05, a + 0.13);
            worstKey = juce::jmax (worstKey, pitchClassError (m, 4));
            farthest = juce::jmax (farthest, std::abs (m - pm.medianMidi));
            ++k;
        }
        std::cout << "  TUNE (LOCK al massimo): fuori dalla nota al massimo " << juce::String (worstRoot * 100.0f, 0) << " cent (ROOT ONLY, LA), "
                  << juce::String (worstPenta * 100.0f, 0) << " cent (MINOR PENTA), " << juce::String (worstKey * 100.0f, 0) << " cent (PLAYED KEY, MI)" << std::endl;
        check (worstRoot < 0.25f, "TUNE su ROOT ONLY: ogni sillaba canta un LA");
        check (worstPenta < 0.25f, "TUNE su MINOR PENTA: ogni sillaba va sulla nota della scala più vicina alla sua");
        check (worstKey < 0.25f && farthest < 7.0f, "TUNE su PLAYED KEY: il tasto MI fa cantare MI, nel registro della voce");

        // LOCK basso: resta la cantilena del parlato (le note non sono tutte uguali), ma il centro è sulla scala
        pt.scale = scales.indexOf ("ROOT ONLY"); pt.lock = 0.0f;
        PitchRead p4 (runEngine (*t, pt, 120.0, len + 0.4, 60), sr);
        check (p4.midi (0.0, len) > 0.0f, "TUNE con LOCK a zero: la voce c'è");

        //---- SLICE a sillabe: un tasto per sillaba
        PlaySettings pl; pl.mode = modeSlice; pl.unit = 2;
        bool allRight = true;
        for (int i = 0; i < S; ++i)
        {
            auto o = runEngine (*t, pl, 120.0, 0.5, Engine::baseNote + i);
            PitchRead q (o, sr);
            const float m = q.midi (0.0, 0.5);
            if (std::abs (m - hzToMidi (truth[(size_t) i])) > 0.4f) { allRight = false; std::cout << "    sillaba " << i << ": nota " << m << " invece di " << hzToMidi (truth[(size_t) i]) << std::endl; }
        }
        check (allRight, "SLICE a sillabe: ogni tasto da C1 suona la sua sillaba");
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== SING: PAROLE CHE RIEMPIONO IL TEMPO (FLOW + STRETCH) ==" << std::endl;
    {
        const double sr = 48000.0;
        std::vector<std::vector<double>> spec = { { 150 }, { 165 }, { 185 }, { 140 }, { 175 }, { 196 }, { 160 }, { 130 } };
        auto t = makeVoiceTake (spec, 0.14, 0.05, 0.04, 4);
        auto names = patternNames();
        PlaySettings ps; ps.mode = modeFlow; ps.gate = 1.0f; ps.accent = 0.0f; ps.pattern = names.indexOf ("STRAIGHT 8");
        const int n = (int) spec.size();

        auto measure = [&] (const juce::AudioBuffer<float>& out, double step, double& grid, double& fill)
        {
            auto on = onsetsOf (out, sr, 0.15f);
            std::vector<double> got (on.begin() + (on.empty() ? 0 : 1), on.end()), exp;
            for (int i = 1; i < n; ++i) exp.push_back (step * i);
            grid = (int) on.size() == n ? maxGridError (got, exp) : 9.0;
            if (std::getenv ("TTM_DEBUG") != nullptr) { std::cout << "    attacchi:"; for (double o : on) std::cout << " " << juce::String (o * 1000.0, 1); std::cout << std::endl;
                std::cout << "    livello a +155..185 ms:"; for (int i = 0; i + 1 < n; ++i) std::cout << " " << juce::String (out.getMagnitude (0, (int) ((step * i + step - 0.095) * sr), (int) (0.03 * sr)), 2); std::cout << std::endl; }
            if (std::getenv ("TTM_DEBUG") != nullptr) { std::cout << "    profilo 240..500 ms:"; for (int q = 0; q < 26; ++q) std::cout << " " << juce::String (out.getMagnitude (0, (int) ((0.24 + 0.01 * q) * sr), (int) (0.01 * sr)), 2); std::cout << std::endl; }
            fill = 1.0;                                            // quanto suono c'è poco prima della parola dopo
            for (int i = 1; i + 1 < n; ++i) fill = juce::jmin (fill, (double) out.getMagnitude (0, (int) ((step * i + step - 0.095) * sr), (int) (0.03 * sr)));
            return (int) on.size();
        };
        double g0, f0, g1, f1;
        ps.stretch = false;
        const int c0 = measure (runEngine (*t, ps, 120.0, 2.4, 60), 0.25, g0, f0);
        ps.stretch = true;
        const int c1 = measure (runEngine (*t, ps, 120.0, 2.4, 60), 0.25, g1, f1);
        std::cout << "  ottavi a 120: senza STRETCH " << c0 << " parole, fuori griglia " << juce::String (g0 * 1000.0, 2) << " ms, suono prima della parola dopo "
                  << juce::String (f0, 3) << "; con STRETCH " << c1 << " parole, fuori griglia " << juce::String (g1 * 1000.0, 2) << " ms, suono " << juce::String (f1, 3) << std::endl;
        check (c1 == n && g1 < 0.004, "FLOW + STRETCH: la vocale di ogni parola cade sul passo (entro 4 ms)");
        check (f1 > 0.12 && f0 < 0.03, "FLOW + STRETCH: la parola si allunga fino alla successiva (senza STRETCH lì c'è silenzio)");

        // la nota non cambia mentre la parola si allunga
        {
            auto out = runEngine (*t, ps, 120.0, 2.4, 60);
            PitchRead pr (out, sr);
            float worst = 0.0f;
            for (int i = 1; i < n; ++i) worst = juce::jmax (worst, std::abs (pr.midi (0.25 * i + 0.03, 0.25 * i + 0.17) - hzToMidi (spec[(size_t) i][0])));
            std::cout << "  parole allungate: la nota resta la loro, errore massimo " << juce::String (worst, 2) << " semitoni" << std::endl;
            check (worst < 0.3f, "FLOW + STRETCH: allungare non cambia la nota");
        }

        // a ritmo fitto le parole si stringono
        ps.pattern = names.indexOf ("SIXTEENS");
        double g2, f2;
        const int c2 = measure (runEngine (*t, ps, 120.0, 1.4, 60), 0.125, g2, f2);
        std::cout << "  sedicesimi a 120 (parole più lunghe del passo): " << c2 << " parole, fuori griglia " << juce::String (g2 * 1000.0, 2) << " ms" << std::endl;
        check (c2 == n && g2 < 0.004, "FLOW + STRETCH fitto: le parole si stringono e restano sul passo");

        // FLOW a sillabe: una sillaba per passo, in ordine
        std::vector<std::vector<double>> spec2 = { { 130, 165 }, { 196, 147 }, { 175, 220 }, { 139, 185 } };
        auto t2 = makeVoiceTake (spec2, 0.15, 0.05, 0.05, 2);
        std::vector<double> truth; for (auto& w : spec2) for (double h : w) truth.push_back (h);
        ps.pattern = names.indexOf ("STRAIGHT 8"); ps.unit = 2;
        auto out = runEngine (*t2, ps, 120.0, 2.4, 60);
        PitchRead pr (out, sr);
        float worst = 0.0f;
        for (int i = 0; i < 8; ++i)
        {
            const float m = pr.midi (0.25 * i + 0.07, 0.25 * i + 0.17);
            worst = juce::jmax (worst, std::abs (m - hzToMidi (truth[(size_t) i])));
        }
        std::cout << "  FLOW a sillabe: su ogni ottavo la sillaba giusta, errore di nota massimo " << juce::String (worst, 2) << " semitoni" << std::endl;
        check (t2->pitch->syllCount.load() == 8 && worst < 0.4f, "FLOW BY SYLLABLE: una sillaba per passo, nell'ordine giusto");

        // legato: con TUNE un altro tasto cambia la nota senza far ripartire la frase
        ps.unit = 0; ps.tune = true; ps.scale = 0; ps.lock = 1.0f;
        std::vector<float> heads;
        auto leg = runEngineEvents (*t, ps, 120.0, 2.2, { { 0.0, 60, true }, { 0.9, 67, true }, { 1.6, 67, false } }, nullptr, &heads);
        PitchRead pl (leg, sr);
        const float a = pl.midi (0.30, 0.80), b = pl.midi (1.05, 1.50), c = pl.midi (1.78, 1.95);
        auto headAt = [&] (double sec) { return heads[(size_t) juce::jlimit (0, (int) heads.size() - 1, (int) (sec * sr / 256.0))]; };
        std::cout << "  legato: nota " << juce::String (a, 2) << " -> " << juce::String (b, 2) << " -> " << juce::String (c, 2) << "; posizione nel take a 0.8 s "
                  << juce::String (headAt (0.8), 2) << ", a 1.3 s " << juce::String (headAt (1.3), 2) << std::endl;
        check (pitchClassError (a, 0) < 0.25f && pitchClassError (b, 7) < 0.25f && pitchClassError (c, 0) < 0.25f, "FLOW + TUNE: DO, poi SOL col secondo tasto, poi di nuovo DO quando lo si lascia");
        check (headAt (1.3) > headAt (0.8) + 0.1f, "FLOW + TUNE: il secondo tasto non fa ripartire la frase");
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== MELODY: LE SILLABE SULLE NOTE ==" << std::endl;
    {
        const double sr = 48000.0;
        // quattro parole di due sillabe, due frasi
        std::vector<std::vector<double>> spec = { { 150, 150 }, { 150, 150 }, { 150, 150 }, { 150, 150 } };
        auto t = makeVoiceTake (spec, 0.15, 0.05, 0.05, 2);
        check (t->pitch->syllCount.load() == 8 && t->phrases.size() == 2, "take di prova: 8 sillabe in 2 frasi");
        auto mk = [] (std::initializer_list<int> perPhrase, double len)
        {
            Melody::Ptr m = new Melody();
            double beat = 0.0; int note = 60;
            for (int cnt : perPhrase)
            {
                for (int i = 0; i < cnt; ++i) { m->notes.push_back ({ beat, len, note, i == 0 }); beat += len; note += (i % 2 ? -1 : 2); }
                beat = std::ceil (beat / 4.0) * 4.0;
            }
            m->lengthBeats = juce::jmax (4.0, beat);
            return m;
        };
        auto order = [] (const SingScore& sc)
        {
            int next = 0; double last = -1.0; bool ok = true;
            for (auto& e : sc.events) { if (e.beat < last - 1.0e-9) ok = false; last = e.beat; if (e.syl >= 0) { if (e.syl != next) ok = false; ++next; } }
            return ok ? next : -1;
        };
        auto holds = [] (const SingScore& sc) { int n = 0; for (auto& e : sc.events) if (e.syl < 0) ++n; return n; };

        auto m44 = mk ({ 4, 4 }, 1.0);
        auto s0 = buildScore (*t, *m44, 0);
        check ((int) s0->events.size() == 8 && order (*s0) == 8 && holds (*s0) == 0, "NOTE BY NOTE: otto sillabe su otto note, una per nota");

        auto m66 = mk ({ 6, 6 }, 0.5);
        auto s1 = buildScore (*t, *m66, 1);
        bool lastTakesAll = s1->events.size() == 12 && s1->events[3].syl == 3 && s1->events[4].syl < 0 && s1->events[5].syl < 0 && std::abs (s1->events[3].len - 1.5) < 1.0e-6;
        check ((int) s1->events.size() == 12 && order (*s1) == 8 && holds (*s1) == 4 && lastTakesAll, "PHRASES: frase su frase; con più note che sillabe l'ultima sillaba tiene le note in più");
        auto s2 = buildScore (*t, *m66, 2);
        check ((int) s2->events.size() == 12 && order (*s2) == 8 && holds (*s2) == 4, "LONG VOWELS: le note in più vanno alle vocali, tutte le sillabe una volta sola e in ordine");

        auto m33 = mk ({ 3, 3 }, 1.0);
        auto s3 = buildScore (*t, *m33, 1);
        check ((int) s3->events.size() == 8 && order (*s3) == 8 && holds (*s3) == 0, "PHRASES con più sillabe che note: una nota si divide, nessuna sillaba si perde");

        auto s4 = buildScore (*t, *m44, 3);
        bool pairs = s4->events.size() == 8;
        for (size_t i = 0; pairs && i + 1 < 8; i += 2)
            pairs = s4->events[i].midi == s4->events[i + 1].midi && std::abs (s4->events[i + 1].beat - (s4->events[i].beat + 0.5)) < 1.0e-6;
        check (pairs && order (*s4) == 8, "WORD PER NOTE: le due sillabe di ogni parola si dividono la stessa nota");

        auto m3 = mk ({ 3 }, 1.0);                                // melodia più corta del testo: ricomincia
        auto s5 = buildScore (*t, *m3, 0);
        check ((int) s5->events.size() == 8 && order (*s5) == 8 && std::abs (s5->lengthBeats - 12.0) < 1.0e-6 && std::abs (s5->events[3].beat - 4.0) < 1.0e-6,
               "melodia più corta del testo: il giro ricomincia finché ci sono sillabe");

        //---- e adesso si canta: quattro parole su DO MI SOL MI
        std::vector<std::vector<double>> one = { { 150 }, { 150 }, { 150 }, { 150 } };
        auto tv = makeVoiceTake (one, 0.14, 0.05, 0.04, 4);
        Melody::Ptr mel = new Melody();
        const int mnotes[4] = { 60, 64, 67, 64 };
        for (int i = 0; i < 4; ++i) mel->notes.push_back ({ (double) i, 1.0, mnotes[i], i == 0 });
        mel->lengthBeats = 4.0;
        auto sc = buildScore (*tv, *mel, 0);
        PlaySettings ps; ps.mode = modeFlow; ps.melody = true; ps.gate = 1.0f; ps.lock = 1.0f;
        auto out = runEngineEvents (*tv, ps, 120.0, 2.6, { { 0.0, 60, true } }, sc.get());
        auto on = onsetsOf (out, sr, 0.15f);
        std::vector<double> got (on.begin() + (on.empty() ? 0 : 1), on.end()), exp = { 0.5, 1.0, 1.5 };
        PitchRead pr (out, sr);
        float worst = 0.0f; double held = 1.0;
        for (int i = 0; i < 4; ++i)
        {
            const double a = 0.5 * i + (i == 0 ? 0.08 : 0.0);
            worst = juce::jmax (worst, std::abs (pr.midi (a + 0.08, a + 0.36) - (float) (mnotes[i] + sc->transpose)));
            if (i < 3) held = juce::jmin (held, (double) out.getMagnitude (0, (int) ((0.5 * i + 0.36) * sr), (int) (0.04 * sr)));
        }
        if (std::getenv ("TTM_DEBUG") != nullptr) { std::cout << "    attacchi:"; for (double o : on) std::cout << " " << juce::String (o * 1000.0, 1); std::cout << std::endl; }
        std::cout << "  melodia DO MI SOL MI (spostata di " << sc->transpose << " semitoni nel registro della voce): " << on.size() << " attacchi, fuori tempo al massimo "
                  << juce::String (maxGridError (got, exp) * 1000.0, 2) << " ms; nota sbagliata al massimo di " << juce::String (worst * 100.0f, 0)
                  << " cent; vocale tenuta fino a fine nota (livello " << juce::String (held, 2) << ")" << std::endl;
        check ((int) on.size() == 4 && maxGridError (got, exp) < 0.005, "MELODY: ogni sillaba attacca sulla sua nota (entro 5 ms)");
        check (worst < 0.25f, "MELODY: ogni sillaba canta la nota della melodia (entro 25 cent)");
        check (held > 0.12, "MELODY: la vocale dura quanto la nota");
        check (sc->transpose == -12, "MELODY: la melodia viene portata nell'ottava della voce");

        // il tasto traspone
        auto out2 = runEngineEvents (*tv, ps, 120.0, 2.6, { { 0.0, 62, true } }, sc.get());
        PitchRead pr2 (out2, sr);
        float worst2 = 0.0f;
        for (int i = 1; i < 4; ++i) worst2 = juce::jmax (worst2, std::abs (pr2.midi (0.5 * i + 0.08, 0.5 * i + 0.36) - (float) (mnotes[i] + sc->transpose + 2)));
        check (worst2 < 0.25f, "MELODY: il tasto RE alza tutta la melodia di un tono");

        // con TUNE su una scala la melodia viene anche agganciata alla tonalità
        auto pk = ps; pk.tune = true; pk.key = 0; pk.scale = scale::names().indexOf ("ROOT + FIFTH");
        auto out3 = runEngineEvents (*tv, pk, 120.0, 2.6, { { 0.0, 60, true } }, sc.get());
        PitchRead pr3 (out3, sr);
        const float e2 = pr3.midi (0.5 + 0.08, 0.5 + 0.36);
        check (juce::jmin (pitchClassError (e2, 0), pitchClassError (e2, 7)) < 0.25f, "MELODY + TUNE: il MI della melodia va sulla nota della scala (DO o SOL)");

        // una vocale tenuta su più note (melisma): quattro sillabe su otto ottavi, l'ultima ne tiene cinque
        Melody::Ptr mel8 = new Melody();
        const int n8[8] = { 60, 62, 64, 65, 67, 65, 64, 62 };
        for (int i = 0; i < 8; ++i) mel8->notes.push_back ({ 0.5 * i, 0.5, n8[i], i == 0 });
        mel8->lengthBeats = 4.0;
        auto sc8 = buildScore (*tv, *mel8, 1);
        auto out4 = runEngineEvents (*tv, ps, 120.0, 2.6, { { 0.0, 60, true } }, sc8.get());
        PitchRead pr4 (out4, sr);
        float worst4 = 0.0f;
        for (int i = 4; i < 8; ++i) worst4 = juce::jmax (worst4, std::abs (pr4.midi (0.25 * i + 0.07, 0.25 * i + 0.21) - (float) (n8[i] + sc8->transpose)));
        auto on4 = onsetsOf (out4, sr, 0.15f);
        std::cout << "  vocale tenuta su cinque note: errore massimo " << juce::String (worst4 * 100.0f, 0) << " cent, attacchi " << on4.size() << " (devono essere 4: le note cambiano senza riattaccare)" << std::endl;
        check (worst4 < 0.3f && (int) on4.size() == 4, "MELODY: una vocale tenuta cambia nota senza ripartire");

        // senza interruttore MELODY il FLOW torna alla metrica di prima
        auto pn = ps; pn.melody = false; pn.pattern = patternNames().indexOf ("STRAIGHT 8");
        auto out5 = runEngineEvents (*tv, pn, 120.0, 1.4, { { 0.0, 60, true } }, sc.get());
        auto on5 = onsetsOf (out5, sr, 0.15f);
        check ((int) on5.size() == 4 && std::abs (on5[1] - 0.25) < 0.004, "MELODY spento: il FLOW segue la metrica (ottavi), come prima");
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== MELODY: RICONOSCERE UNA MELODIA CANTICCHIATA ==" << std::endl;
    {
        const double sr = 48000.0;
        struct Case { const char* name; std::vector<MelNote> notes; double bpm; double cents; };
        std::vector<Case> cases = {
            { "otto note, ottavi e quarti, voce d'uomo", { { 0, 0.5, 50 }, { 0.5, 0.5, 52 }, { 1, 1, 53 }, { 2, 0.5, 57 }, { 2.5, 0.5, 55 }, { 3, 1, 53 }, { 4, 1, 52 }, { 5, 2, 50 } }, 120.0, 0.0 },
            { "con sedicesimi e una pausa, voce di donna", { { 0, 0.25, 64 }, { 0.25, 0.25, 66 }, { 0.5, 0.5, 68 }, { 1, 1, 71 }, { 2.5, 0.5, 69 }, { 3, 0.5, 68 }, { 3.5, 0.5, 66 }, { 4, 2, 64 } }, 110.0, 0.0 },
            { "cantata 30 cent calante", { { 0, 1, 55 }, { 1, 1, 58 }, { 2, 0.5, 60 }, { 2.5, 0.5, 62 }, { 3, 1, 60 }, { 4, 1.5, 58 }, { 5.5, 0.5, 57 }, { 6, 2, 55 } }, 100.0, -30.0 },
        };
        int rightNotes = 0, total = 0, rightOn = 0, rightLen = 0, rightCount = 0;
        for (auto& c : cases)
        {
            auto hum = makeHum (c.notes, c.bpm, sr, c.cents);
            juce::String report;
            auto mel = melodyFromAudio (hum, sr, c.bpm, 0, report);
            const int found = mel != nullptr ? (int) mel->notes.size() : 0;
            int rn = 0, ro = 0, rl = 0;
            if (found == (int) c.notes.size())
            {
                ++rightCount;
                for (size_t i = 0; i < c.notes.size(); ++i)
                {
                    if (mel->notes[i].midi == c.notes[i].midi) ++rn;
                    if (std::abs (mel->notes[i].beat - c.notes[i].beat) < 0.01) ++ro;
                    if (std::abs (mel->notes[i].len - c.notes[i].len) <= 0.25 + 0.01) ++rl;
                }
            }
            total += (int) c.notes.size(); rightNotes += rn; rightOn += ro; rightLen += rl;
            std::cout << "  " << c.name << ": trovate " << found << " note su " << c.notes.size() << ", giuste " << rn << ", attacchi sul sedicesimo giusto " << ro
                      << ", durate entro un sedicesimo " << rl << (mel != nullptr ? "  (accordatura " + juce::String (mel->tuningCents, 0) + " cent)" : juce::String()) << std::endl;
        }
        check (rightCount == (int) cases.size(), "melodia canticchiata (finta): il numero di note è giusto in tutti i casi");
        check (rightNotes == total, "melodia canticchiata (finta): tutte le note riconosciute");
        check (rightOn == total, "melodia canticchiata (finta): tutti gli attacchi sul sedicesimo giusto");
        check (rightLen == total, "melodia canticchiata (finta): tutte le durate entro un sedicesimo");

        // salvata e riaperta resta uguale
        auto hum = makeHum (cases[0].notes, 120.0, sr);
        juce::String report;
        auto mel = melodyFromAudio (hum, sr, 120.0, 0, report);
        auto back = mel != nullptr ? Melody::fromJson (mel->toJson()) : nullptr;
        bool same = back != nullptr && back->notes.size() == mel->notes.size();
        for (size_t i = 0; same && i < mel->notes.size(); ++i)
            same = back->notes[i].midi == mel->notes[i].midi && std::abs (back->notes[i].beat - mel->notes[i].beat) < 1.0e-6 && std::abs (back->notes[i].len - mel->notes[i].len) < 1.0e-6;
        check (same, "melodia salvata e riaperta: stesse note, stessi tempi");
        if (mel != nullptr)
        {
            // lo stesso canto a un altro tempo di progetto: AS HUMMED tiene i secondi, ON THE GRID tiene i sedicesimi
            Melody m2 (*mel);
            m2.layout (90.0, 2);
            check (! m2.notes.empty() && std::abs (m2.notes[2].beat * 60.0 / 90.0 - (mel->notes[2].beat * 0.5)) < 0.03, "AS HUMMED: a un altro tempo le note restano dove sono state cantate (in secondi)");
        }
    }

    //----------------------------------------------------------------------------------
    std::cout << "\n== METER: CONTARE LE SILLABE ==" << std::endl;
    {
        struct W { const char* w; int n; int lang; };
        const W list[] = {
            { "freedom", 2, 0 }, { "music", 2, 0 }, { "love", 1, 0 }, { "fire", 1, 0 }, { "people", 2, 0 }, { "beautiful", 3, 0 }, { "night", 1, 0 }, { "dancing", 2, 0 },
            { "rhythm", 2, 0 }, { "every", 2, 0 }, { "table", 2, 0 }, { "little", 2, 0 }, { "walked", 1, 0 }, { "wanted", 2, 0 }, { "voices", 2, 0 }, { "time", 1, 0 },
            { "remember", 3, 0 }, { "together", 3, 0 }, { "heaven", 2, 0 }, { "power", 2, 0 }, { "quiet", 2, 0 }, { "being", 2, 0 }, { "idea", 3, 0 }, { "something", 2, 0 },
            { "temperature", 4, 0 }, { "already", 3, 0 }, { "running", 2, 0 }, { "house", 1, 0 }, { "places", 2, 0 }, { "moved", 1, 0 }, { "create", 2, 0 }, { "radio", 3, 0 },
            { "libertà", 3, 5 }, { "musica", 3, 5 }, { "notte", 2, 5 }, { "cuore", 2, 5 }, { "ballare", 3, 5 }, { "silenzio", 3, 5 }, { "più", 1, 5 }, { "strada", 2, 5 },
            { "libertad", 3, 6 }, { "corazón", 3, 6 }, { "noche", 2, 6 }, { "fuego", 2, 6 }, { "música", 3, 6 },
            { "liberdade", 4, 2 }, { "coração", 3, 2 }, { "noite", 2, 2 }, { "ritmo", 2, 2 },
            { "liberté", 3, 7 }, { "musique", 2, 7 }, { "nuit", 1, 7 }, { "danse", 1, 7 }, { "ensemble", 2, 7 },
        };
        int ok = 0, tot = 0; juce::String wrong;
        for (auto& e : list)
        {
            ++tot;
            const int got = countSyllables (juce::String::fromUTF8 (e.w), e.lang);
            if (got == e.n) ++ok; else wrong << " " << juce::String::fromUTF8 (e.w) << "(" << got << " invece di " << e.n << ")";
        }
        std::cout << "  sillabe contate giuste su " << ok << " parole di " << tot << (wrong.isNotEmpty() ? "; sbagliate:" + wrong : juce::String()) << std::endl;
        check (ok >= tot - 3, "conteggio delle sillabe: giusto su quasi tutte le parole di prova (al massimo 3 errori su " + juce::String (tot) + ")");
        check (countSyllables ("[quiet, measured] Say freedom. Say it like you mean it.", 0) == 9, "conteggio: i [tag] non contano, la riga intera sì (9)");

        // lo scrittore in metrica
        int exact = 0, lines = 0, near = 0; juce::String sample;
        for (int style = 0; style < 4; ++style)
            for (int seed = 0; seed < 6; ++seed)
            {
                WriterRequest rq; rq.word = seed % 2 ? "freedom" : "night"; rq.style = style; rq.mood = seed % 3; rq.length = 1; rq.seed = 100 + seed; rq.language = 0;
                rq.meter = { 8, 6, 8, 5 };
                const auto text = Writer::write (rq);
                juce::StringArray ls; ls.addLines (text); int li = 0;
                for (auto& l : ls)
                {
                    if (l.trim().isEmpty()) continue;
                    const int want = rq.meter[(size_t) (li % 4)], got = countSyllables (l, 0);
                    ++lines; if (got == want) ++exact; if (std::abs (got - want) <= 1) ++near;
                    ++li;
                }
                if (style == 0 && seed == 1) sample = text;
            }
        std::cout << "  scrittore in metrica (8-6-8-5 sillabe): righe esatte " << exact << " su " << lines << ", entro una sillaba " << near << std::endl;
        std::cout << "  esempio:\n    " << sample.replace ("\n", "\n    ") << std::endl;
        check (lines >= 24 * 4 && exact >= (lines * 9) / 10, "METER: almeno nove righe su dieci hanno esattamente le sillabe chieste");
        check (near == lines, "METER: nessuna riga sbaglia di più di una sillaba");

        // le altre lingue
        {
            const auto langs = Writer::languageNames();
            int worstNear = 100;
            for (int lang = 1; lang < langs.size(); ++lang)
            {
                int ex = 0, ln = 0, nr = 0;
                for (int seed = 0; seed < 8; ++seed)
                {
                    WriterRequest rq; rq.word = seed % 2 ? "freedom" : "night"; rq.style = seed % 4; rq.mood = seed % 3; rq.length = 1; rq.seed = 300 + seed; rq.language = lang;
                    rq.meter = { 8, 6, 8, 5 };
                    juce::StringArray ls; ls.addLines (Writer::write (rq)); int li = 0;
                    for (auto& l : ls)
                    {
                        if (l.trim().isEmpty()) continue;
                        const int want = rq.meter[(size_t) (li % 4)], got = countSyllables (l, lang);
                        ++ln; if (got == want) ++ex; if (std::abs (got - want) <= 1) ++nr;
                        ++li;
                    }
                }
                std::cout << "  METER in " << langs[lang] << ": righe esatte " << ex << " su " << ln << ", entro una sillaba " << nr << std::endl;
                worstNear = juce::jmin (worstNear, ln > 0 ? nr * 100 / ln : 0);
            }
            check (worstNear == 100, "METER nelle altre lingue: nessuna riga sbaglia di più di una sillaba (contate dal plugin)");
        }

        // CHANT
        const auto ch = chantText ("Say freedom.\nSay it like you mean it.\n[quiet] Slow down.\nThe door was never locked.");
        juce::StringArray cl; cl.addLines (ch);
        check (cl.size() == 4 && cl[0].startsWith ("[chanting") && ! cl[1].startsWith ("[") && cl[3].startsWith ("[chanting"), "CHANT: la richiesta di cantilena va sulla prima riga e poi ogni tre");
        check (chantText ("[quiet, measured] Turn to the person next to you.").startsWith ("[quiet, measured, chanting"), "CHANT: se la riga ha già un tag, la richiesta entra nello stesso tag");
        check (chantText (ch) == ch, "CHANT: applicato due volte non raddoppia");
    }

    //----------------------------------------------------------------------------------
    //==================================================================================
    // 0.5.0
    //==================================================================================
    std::cout << "\n== 0.5.0: METRICHE NUOVE, CUSTOM, CHIUSURA PIANA ==" << std::endl;
    {
        const auto names = patternNames();
        int n; auto* tab = patternTable (n);
        bool lengthsOk = true;
        for (int i = 0; i < n; ++i) lengthsOk = lengthsOk && (int) std::strlen (tab[i].steps) % tab[i].stepsPerBar == 0 && std::strlen (tab[i].steps) > 0;
        check (lengthsOk, "ogni metrica è lunga un numero intero di battute");
        check (names.indexOf ("THE ONE") == 21 && names.indexOf ("COLD TALK") == 22 && names.indexOf ("RHYME CHAIN") == 29 && customPatternIndex() == 30 && names[30] == "CUSTOM"
               && names.indexOf ("RAP BARS") == 31 && n == 32,
               "le otto metriche nuove e CUSTOM stanno in coda: i numeri salvati nei progetti vecchi valgono ancora");
        auto hits = [] (const char* name) { const auto st = juce::String (pattern (patternNames().indexOf (name)).steps); return st.length() - st.replace ("X", "").replace ("x", "").length(); };
        check (hits ("COLD TALK") == 5 && hits ("LAZY FLOW") == 8 && hits ("HOOK") == 4 && hits ("MANTRA") == 3 && hits ("FUNK PUSH") == 7 && hits ("ONE DROP") == 5
               && hits ("BOOM BAP") == 8 + 6 && hits ("RHYME CHAIN") == 10 + 8, "le metriche nuove hanno i colpi scritti nell'Atlante");
        check (normaliseSteps (" x-x- | X... junk") == "x.x.X..........." && normaliseSteps ("") == "X..x..x.X.x....." && normaliseSteps ("X...x...X...x...X").length() == 32,
               "CUSTOM: un disegno scritto a mano viene rimesso in forma (una o due battute, almeno un colpo)");
        check (softEndSteps ("X..x..x.X.......", 16) == "X..x..x.X.x....." && softEndSteps ("X.x.X.x.X.x.X.x.", 16) == "X.x.X.x.X.x.X.x."
               && softEndSteps ("x.x.x.xxX.x.x...x.x.x.xxX.......", 16) == "x.x.x.xxX.x.x...x.x.x.xxX.x....." && softEndSteps ("X..............X", 16) == "X..............X",
               "chiusura piana: un colpo debole dopo l'ultimo forte, solo dove la battuta chiude su un forte e c'è posto");
        check (softEndFor (names.indexOf ("HOOK")) != nullptr && juce::String (softEndFor (names.indexOf ("HOOK"))) == "X..x..x.X.x....."
               && softEndFor (names.indexOf ("STRAIGHT 8")) == nullptr && softEndFor (0) == nullptr, "chiusura piana: pronta per ogni metrica della tabella, senza toccare quelle che chiudono già piano");

        // il motore suona un disegno passato da fuori
        auto take = makeTake (12);
        PlaySettings ps; ps.mode = modeFlow; ps.gate = 0.8f; ps.pattern = customPatternIndex(); ps.stepsOverride = "X.......x.......";
        {
            auto out = runEngine (*take, ps, 120.0, 6.0, 60);
            auto on = onsetsOf (out, 48000.0);
            std::vector<double> exp; for (int i = 0; i < 6; ++i) exp.push_back (1.0 * i);
            check (on.size() >= 6 && maxGridError (on, exp) < 0.003, "CUSTOM: il motore mette le parole sul disegno dell'utente (qui: due per battuta)");
        }
        ps.pattern = names.indexOf ("ON THE FOUR"); ps.stepsOverride = "X...X...X...X.x.";
        {
            auto out = runEngine (*take, ps, 120.0, 4.0, 60);
            auto on = onsetsOf (out, 48000.0);
            std::vector<double> exp = { 0.0, 0.5, 1.0, 1.5, 1.75, 2.0, 2.5, 3.0, 3.5, 3.75 };
            check (on.size() >= 10 && maxGridError (on, exp) < 0.003, "chiusura piana nel motore: ON THE FOUR con il colpo debole in più a fine battuta");
        }
    }

    std::cout << "\n== 0.6.2: LA NOTA È L'INIZIO DELLA FRASE (IN FLOW LA VOCE PARTE SUBITO) ==" << std::endl;
    {
        const double sr = 48000.0, st = 0.125;                // un sedicesimo a 120
        const auto names = patternNames();
        auto take = makeTake (12);
        PlaySettings ps; ps.mode = modeFlow; ps.gate = 0.8f; ps.accent = 0.0f;

        // quanto passa fra il tasto e il primo suono, con tutti i tipi di metrica e il tasto in punti scomodi
        double worstLag = 0.0; juce::String worstName;
        for (auto name : { "STRAIGHT 8", "OFFBEAT", "THE ONE", "BOOM BAP", "COLD TALK", "ONE DROP", "TRIPLET", "NATURAL 1/16", "NATURAL 1/8", "RAP BARS" })
        {
            ps.pattern = names.indexOf (name);
            if (ps.pattern < 0) { std::cout << "  (manca la metrica " << name << ")" << std::endl; worstLag = 9.0; continue; }
            for (double at : { 0.0, 0.07, 0.31, 0.6, 1.13, 1.99 })
            {
                auto on = onsetsOf (runEngine (*take, ps, 120.0, at + 1.0, 60, at), sr);
                const double lag = on.empty() ? 9.0 : on[0] - at;
                if (lag > worstLag) { worstLag = lag; worstName = juce::String (name) + " a " + juce::String (at, 2) + " s"; }
            }
        }
        std::cout << "  dal tasto al primo suono, nel caso peggiore: " << juce::String (worstLag * 1000.0, 1) << " ms (" << worstName << ")" << std::endl;
        check (worstLag < 0.004, "in FLOW la voce parte nell'istante della nota, con ogni metrica e in qualunque punto della battuta");

        // con STRETCH acceso (il motore che ricostruisce la voce) il ritardo resta sotto i 25 ms
        {
            std::vector<std::vector<double>> spec = { { 150 }, { 165 }, { 185 }, { 140 }, { 175 }, { 196 }, { 160 }, { 130 } };
            auto vt = makeVoiceTake (spec, 0.16, 0.05, 0.05, 100);
            for (int i = 0; i < 8; ++i) vt->words[(size_t) i].line = i / 4;
            auto pv = ps; pv.pattern = names.indexOf ("RAP BARS"); pv.unit = 0; pv.stretch = true; pv.feelMs = 22.0f; pv.human = 0.4f;
            double lagV = 0.0;
            for (double at : { 0.0, 0.31, 1.13 })
            {
                auto on = onsetsOf (runEngine (*vt, pv, 122.0, at + 1.0, 60, at), sr, 0.004f);       // soglia bassa: la consonante della voce finta è debole
                lagV = juce::jmax (lagV, on.empty() ? 9.0 : on[0] - at);
            }
            std::cout << "  con STRETCH, FEEL e HUMAN (lo stile JAZZ RAP): dal tasto al primo suono " << juce::String (lagV * 1000.0, 1) << " ms" << std::endl;
            check (lagV < 0.025, "stile rap (STRETCH, FEEL, HUMAN): la voce parte comunque entro 25 ms dal tasto");
        }

        // dopo la prima parola si è sulla griglia del progetto: THE ONE (una parola per battuta), tasto a metà battuta
        {
            ps.pattern = names.indexOf ("THE ONE");
            auto on = onsetsOf (runEngine (*take, ps, 120.0, 4.6, 60, 0.75), sr);
            check (on.size() >= 3 && std::abs (on[0] - 0.75) < 0.004 && std::abs (on[1] - 2.0) < 0.003 && std::abs (on[2] - 4.0) < 0.003,
                   "THE ONE suonato a metà battuta: la prima parola subito, le altre sull'uno delle battute dopo");
        }
        // a un passo da un colpo del disegno, la prima parola è quel colpo (niente doppio colpo)
        {
            ps.pattern = names.indexOf ("ON THE FOUR");
            auto on = onsetsOf (runEngine (*take, ps, 120.0, 2.0, 60, 0.40), sr);        // il colpo dopo è a 0,5 s
            check (on.size() >= 2 && std::abs (on[0] - 0.40) < 0.004 && std::abs (on[1] - 1.0) < 0.003,
                   "tasto appena prima di un colpo del disegno: la parola suona subito e vale per quel colpo");
        }
        // fraseggio naturale a ottavi, tasto vicino a un sedicesimo in levare: la frase resta in levare
        {
            ps.pattern = names.indexOf ("NATURAL 1/8");
            auto on = onsetsOf (runEngine (*take, ps, 120.0, 2.0, 60, 0.13), sr);
            if (on.size() >= 3) std::cout << "  NATURAL 1/8 suonato a 0,13 s: " << juce::String (on[0], 3) << ", " << juce::String (on[1], 3) << ", " << juce::String (on[2], 3) << " s" << std::endl;
            check (on.size() >= 3 && std::abs (on[0] - 0.13) < 0.004 && std::abs (on[1] - (st + 0.25)) < 0.003 && std::abs (on[2] - (st + 0.50)) < 0.003,
                   "NATURAL 1/8 suonato in levare: parte subito e la frase resta in levare, sulla griglia");
        }
        // RAP BARS: un hook corto in apertura parte sul tasto; la riga dopo arriva con la rima sul quattro della sua battuta
        {
            auto t = makeTake (9, 0.20, 0.04, 100);
            for (int i = 0; i < 9; ++i) t->words[(size_t) i].line = i < 3 ? 0 : 1;
            ps.pattern = names.indexOf ("RAP BARS"); ps.unit = 0;
            auto on = onsetsOf (runEngine (*t, ps, 120.0, 4.4, 60, 0.5), sr);            // tasto sul secondo quarto
            if (on.size() >= 9) { std::cout << "  RAP BARS, hook corto + riga:"; for (auto o : on) std::cout << " " << juce::String ((o - 0.5) / st, 2); std::cout << " (sedicesimi dal tasto)" << std::endl; }
            check (on.size() == 9 && std::abs (on[0] - 0.5) < 0.004 && on[2] - 0.5 < 9 * st && std::abs (on[8] - (0.5 + (16 + 12) * st)) < 0.004,
                   "RAP BARS: l'hook in apertura parte sul tasto, la riga dopo chiude sul quattro della battuta contata dalla nota");
        }
        // trasporto fermo: come prima, subito
        {
            ps.pattern = names.indexOf ("STRAIGHT 8");
            auto on = onsetsOf (runEngine (*take, ps, 120.0, 2.0, 60, 0.33, -1.0, false), sr);
            check (on.size() >= 2 && std::abs (on[0] - 0.33) < 0.004 && std::abs (on[1] - 0.58) < 0.004, "a trasporto fermo: subito, e il tempo si conta dalla nota");
        }
        // ogni nota fa ripartire la frase, subito, anche a raffica
        {
            ps.pattern = names.indexOf ("RAP BARS"); ps.unit = 0;
            std::vector<MidiEv> evs;
            for (int i = 0; i < 6; ++i) { evs.push_back ({ 0.2 + 0.37 * i, 60, true }); evs.push_back ({ 0.2 + 0.37 * i + 0.15, 60, false }); }
            auto on = onsetsOf (runEngineEvents (*take, ps, 120.0, 2.8, evs), sr);
            int hit = 0; for (int i = 0; i < 6; ++i) for (auto o : on) if (std::abs (o - (0.2 + 0.37 * i)) < 0.004) { ++hit; break; }
            check (hit == 6, "sei note a raffica: a ogni nota la voce riparte nell'istante della nota");
        }
    }

    std::cout << "\n== 0.5.0: FEEL, HUMAN, DUB VERSION ==" << std::endl;
    {
        auto take = makeTake (12);
        PlaySettings ps; ps.mode = modeFlow; ps.gate = 0.8f; ps.pattern = patternNames().indexOf ("STRAIGHT 8");
        const auto base = runEngine (*take, ps, 120.0, 4.0, 60);
        ps.feelMs = 20.0f;
        {
            auto on = onsetsOf (runEngine (*take, ps, 120.0, 4.0, 60), 48000.0);
            // (la parola suonata col tasto non aspetta: FEEL vale dalla seconda in poi)
            std::vector<double> exp; for (int i = 0; i < 12; ++i) exp.push_back (0.25 * i + (i == 0 ? 0.0 : 0.020));
            std::cout << "  FEEL 20 ms: errore massimo " << juce::String (maxGridError (on, exp) * 1000.0, 2) << " ms" << std::endl;
            check (on.size() == 12 && maxGridError (on, exp) < 0.003, "FEEL: dalla seconda parola in poi, tutte 20 ms dietro al beat");
        }
        ps.feelMs = 0.0f; ps.human = 1.0f;
        {
            const auto out = runEngine (*take, ps, 120.0, 4.0, 60);
            auto on = onsetsOf (out, 48000.0);
            double worst = 0, sum = 0; float lo = 10.0f, hi = 0.0f;
            for (size_t i = 0; i < on.size() && i < 12; ++i)
            {
                const double dev = on[i] - 0.25 * (double) i;
                worst = juce::jmax (worst, std::abs (dev)); sum += std::abs (dev);
                const float pk = out.getMagnitude (0, juce::jmax (0, (int) (on[i] * 48000.0)), 4800);
                lo = juce::jmin (lo, pk); hi = juce::jmax (hi, pk);
            }
            std::cout << "  HUMAN al massimo: scarto massimo " << juce::String (worst * 1000.0, 1) << " ms, medio " << juce::String (sum / 12.0 * 1000.0, 1)
                      << " ms; livelli fra " << juce::String (lo, 2) << " e " << juce::String (hi, 2) << std::endl;
            check (on.size() == 12 && worst < 0.016 && sum / 12.0 > 0.0015, "HUMAN: ogni parola un po' prima o un po' dopo (mai più di 15 ms), non tutte uguali");
            check (hi > lo * 1.04f, "HUMAN: le parole non hanno tutte la stessa forza");
            const auto again = runEngine (*take, ps, 120.0, 4.0, 60);
            bool same = true; for (int i = 0; same && i < out.getNumSamples(); i += 97) same = out.getSample (0, i) == again.getSample (0, i);
            check (same, "HUMAN: la stessa frase suonata due volte esce uguale");
            {
                // anche dopo che il motore ha già suonato altro: quello che si sente è quello che si stampa
                Engine e; e.prepare (48000.0); e.setTake (take.get());
                Transport tr; tr.bpm = 120.0; tr.playing = true;
                juce::AudioBuffer<float> buf (2, 256), second (2, out.getNumSamples()); second.clear();
                auto pass = [&] (juce::AudioBuffer<float>* keep)
                {
                    for (int pos = 0; pos + 256 <= out.getNumSamples(); pos += 256)
                    {
                        buf.clear(); juce::MidiBuffer m;
                        if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
                        tr.ppq = (double) pos / 48000.0 * 2.0; e.process (buf, m, tr, ps);
                        if (keep != nullptr) { keep->copyFrom (0, pos, buf, 0, 0, 256); keep->copyFrom (1, pos, buf, 1, 0, 256); }
                    }
                    juce::MidiBuffer off; off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
                    for (int i = 0; i < 40; ++i) { buf.clear(); tr.ppq = 0.0; e.process (buf, i == 0 ? off : juce::MidiBuffer(), tr, ps); }
                };
                pass (nullptr); pass (&second);
                bool same2 = true; for (int i = 0; same2 && i < out.getNumSamples() - 512; i += 89) same2 = std::abs (out.getSample (0, i) - second.getSample (0, i)) < 1.0e-6f;
                check (same2, "HUMAN: anche la seconda volta, sullo stesso motore, esce la stessa frase (quello che si sente è quello che si stampa)");
            }
        }
        ps.human = 0.0f;
        {
            const auto out = runEngine (*take, ps, 120.0, 4.0, 60);
            bool same = true; for (int i = 0; same && i < out.getNumSamples(); ++i) same = out.getSample (0, i) == base.getSample (0, i);
            check (same, "FEEL e HUMAN a zero: esce esattamente quello che usciva prima");
        }
        ps.dub = true;
        {
            auto on = onsetsOf (runEngine (*take, ps, 120.0, 4.0, 60), 48000.0);
            std::vector<double> exp; for (int i = 0; i < 6; ++i) exp.push_back (0.5 * i);
            std::cout << "  DUB VERSION su STRAIGHT 8: " << on.size() << " parole sentite su 12" << std::endl;
            check (on.size() == 6 && maxGridError (on, exp) < 0.003, "DUB VERSION: parlano solo i colpi forti, il testo va avanti lo stesso");
        }
        {
            // l'eco sale da solo
            FxChain fxa, fxb; fxa.prepare (48000.0, 256); fxb.prepare (48000.0, 256);
            FxParams fp; fp.echo = 0.0f; fp.bpm = 120.0; auto fd = fp; fd.dub = true;
            juce::AudioBuffer<float> a (2, 256), b (2, 256); double ea = 0, eb = 0;
            for (int blk = 0; blk < 300; ++blk)
            {
                a.clear(); b.clear();
                if (blk == 0) for (int i = 0; i < 64; ++i) { a.setSample (0, i, 0.5f); a.setSample (1, i, 0.5f); b.setSample (0, i, 0.5f); b.setSample (1, i, 0.5f); }
                fxa.process (a, fp); fxb.process (b, fd);
                if (blk > 20) { ea += a.getRMSLevel (0, 0, 256); eb += b.getRMSLevel (0, 0, 256); }
            }
            check (eb > ea * 5.0 + 1.0e-4, "DUB VERSION: l'eco sale da solo, anche con la manopola ECHO a zero");
        }
    }

    std::cout << "\n== 0.5.0: HARMONY, RIGHE CANTATE E DETTE, AD-LIB ==" << std::endl;
    {
        check (scale::size (1) == 7 && scale::size (6) == 5 && scale::size (0) == 12, "scale: quante note hanno");
        check (scale::shiftDegrees (57.0f, 9, 1, 2) == 60.0f && scale::shiftDegrees (57.0f, 9, 1, 4) == 64.0f && scale::shiftDegrees (62.0f, 9, 6, 2) == 67.0f
               && scale::shiftDegrees (60.0f, 9, 1, -2) == 57.0f, "scale: due gradi sopra LA in LA minore è DO, quattro è MI; nella pentatonica da RE si arriva a SOL");

        // una vocale lunga a 220 Hz (LA): con HARMONY escono anche le altre note
        auto take = makeVoiceTake ({ { 220.0, 220.0, 220.0, 220.0 } }, 0.20, 0.04, 0.05, 1);
        PlaySettings ps; ps.mode = modeOneShot; ps.tune = true; ps.key = 9; ps.scale = 1; ps.lock = 1.0f;
        auto run = [&] (int harmony)
        {
            auto q = ps; q.harmony = harmony; q.harmonyLevel = 0.8f;
            return runEngineEvents (*take, q, 120.0, 1.4, { { 0.0, 60, true } });
        };
        const auto solo = run (0), third = run (1), fifth = run (2), octDown = run (4), octUp = run (5), both = run (3);
        auto en = [] (const juce::AudioBuffer<float>& b, double hz, int ch = 0) { return toneEnergy (b, ch, hz, 48000.0, 0.25, 0.75); };
        const double c4 = 261.63, e4 = 329.63;
        std::cout << "  energia a DO4: sola " << juce::String (en (solo, c4) * 1.0e6, 2) << ", con la terza " << juce::String (en (third, c4) * 1.0e6, 2)
                  << "; a MI4: sola " << juce::String (en (solo, e4) * 1.0e6, 2) << ", con la quinta " << juce::String (en (fifth, e4) * 1.0e6, 2) << std::endl;
        check (en (third, c4) > 20.0 * en (solo, c4) + 1.0e-9, "HARMONY 3RD UP in LA minore: sotto il LA compare il DO");
        check (en (fifth, e4) > 20.0 * en (solo, e4) + 1.0e-9, "HARMONY 5TH UP: compare il MI");
        check (en (octDown, 110.0) > 20.0 * en (solo, 110.0) + 1.0e-9, "HARMONY OCTAVE DOWN: compare il LA un'ottava sotto");
        {
            // tolta la voce principale resta quella in più: deve stare un'ottava sopra (LA4)
            juce::AudioBuffer<float> rest (1, solo.getNumSamples());
            for (int i = 0; i < solo.getNumSamples(); ++i) rest.setSample (0, i, octUp.getSample (1, i) - 0.88f * solo.getSample (1, i));
            PitchRead pr (rest, 48000.0, 900.0);
            const float m = pr.midi (0.30, 0.70);
            std::cout << "  la voce in più di OCTAVE UP sta sulla nota " << juce::String (m, 2) << " (LA4 = 69)" << std::endl;
            check (std::abs (m - 69.0f) < 0.3f, "HARMONY OCTAVE UP: la voce in più canta un'ottava sopra");
        }
        check (en (both, c4) > 20.0 * en (solo, c4) + 1.0e-9 && en (both, e4) > 20.0 * en (solo, e4) + 1.0e-9, "HARMONY 3RD + 5TH: tutte e due");
        check (en (third, c4, 0) > 1.3 * en (third, c4, 1), "HARMONY: le voci in più stanno un po' di lato (la terza a sinistra)");
        check (std::abs (en (solo, 220.0, 0) - en (solo, 220.0, 1)) < 1.0e-12, "senza HARMONY la voce resta al centro, come prima");
        {
            // senza una scala (PLAYED KEY) la terza non parte: non si sa quale sarebbe
            auto q = ps; q.scale = 0; q.harmony = 1; q.harmonyLevel = 0.8f;
            const auto noScale = runEngineEvents (*take, q, 120.0, 1.4, { { 0.0, 60, true } });
            auto q0 = q; q0.harmony = 0;
            const auto ref = runEngineEvents (*take, q0, 120.0, 1.4, { { 0.0, 60, true } });
            bool same = true; for (int i = 0; same && i < ref.getNumSamples(); i += 53) same = ref.getSample (0, i) == noScale.getSample (0, i);
            check (same, "HARMONY: senza una scala la terza non parte (resta la voce sola)");
        }

        // un take misto: le prime due parole su una riga detta, le altre due su una riga cantata
        auto mixed = makeVoiceTake ({ { 233.08 }, { 233.08 }, { 233.08 }, { 233.08 } }, 0.22, 0.04, 0.05, 2);
        for (size_t i = 0; i < mixed->words.size(); ++i) mixed->words[i].line = i < 2 ? 0 : 1;
        mixed->lineSung = { 0, 1 };
        ensureSing (*mixed); buildSyllables (*mixed->pitch, *mixed);
        PlaySettings pm; pm.mode = modeFlow; pm.pattern = patternNames().indexOf ("ON THE FOUR"); pm.tune = true; pm.key = 9; pm.scale = 6; pm.lock = 1.0f; pm.gate = 0.9f;
        {
            const auto out = runEngineEvents (*mixed, pm, 120.0, 2.4, { { 0.0, 60, true } });
            PitchRead pr (out, 48000.0);
            const float said = pr.midi (0.10, 0.20), said2 = pr.midi (0.60, 0.70), sung = pr.midi (1.10, 1.20), sung2 = pr.midi (1.60, 1.70);
            std::cout << "  take misto, note sentite: " << juce::String (said, 2) << " " << juce::String (said2, 2) << " (dette)  " << juce::String (sung, 2) << " " << juce::String (sung2, 2) << " (cantate)" << std::endl;
            check (std::abs (said - 58.0f) < 0.25f && std::abs (said2 - 58.0f) < 0.25f, "righe dette (senza ~): restano sulla loro nota, TUNE non le tocca");
            check (std::abs (sung - 57.0f) < 0.25f && std::abs (sung2 - 57.0f) < 0.25f, "righe cantate (~): TUNE le porta sulla scala");
            mixed->lineSung = { 0, 0 };
            const auto plain = runEngineEvents (*mixed, pm, 120.0, 2.4, { { 0.0, 60, true } });
            PitchRead pp (plain, 48000.0);
            check (std::abs (pp.midi (0.10, 0.20) - 57.0f) < 0.25f, "nessuna riga segnata: tutto segue la fascia SING, come prima");
        }
        check (mixed->wordIsSaid (0) == false, "un take senza righe segnate non è misto");
        {
            // la riga di ogni parola, a lettere contate
            Take t;
            for (auto* w : { "One", "two", "(laughs)", "three", "four", "five", "six" }) { Word x; x.text = w; x.start = 0; x.end = 100; t.words.push_back (x); }
            assignLines (t, { "One two.", "[low] Three four five,", "six" });
            juce::String got; for (auto& w : t.words) got << w.line;
            check (got == "0001112", "ogni parola sa a che riga del copione appartiene (" + got + ")");
            t.lineSung = { 0, 1, 0 };
            Take u; u.fromJson (juce::JSON::parse (juce::JSON::toString (t.toJson())));
            juce::String back; for (auto& w : u.words) back << w.line;
            check (u.words.size() == t.words.size() && back == got && u.lineSung.size() == 3 && u.lineSung[1] == 1 && u.mixed() && u.wordIsSaid (0) && ! u.wordIsSaid (4),
                   "righe e righe cantate si salvano col take e tornano uguali");
        }

        // AD-LIB: da C5 in su suona l'altro take
        {
            auto mainTake = makeTake (4), ad = makeTake (3, 0.20, 0.04, 1);      // tre frasi: 180, 220, 260 Hz
            const double sr = 48000.0;
            auto play = [&] (bool withAdlib, int note)
            {
                Engine e; e.prepare (sr); e.setTake (mainTake.get()); if (withAdlib) e.setAdlib (ad.get());
                PlaySettings q; q.mode = modeClassic;
                Transport tr; tr.bpm = 120; tr.playing = true;
                juce::AudioBuffer<float> out (2, 24000), buf (2, 256); out.clear();
                for (int pos = 0; pos + 256 <= out.getNumSamples(); pos += 256)
                {
                    buf.clear(); juce::MidiBuffer m; if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
                    tr.ppq = pos / sr * 2.0; e.process (buf, m, tr, q);
                    out.copyFrom (0, pos, buf, 0, 0, 256); out.copyFrom (1, pos, buf, 1, 0, 256);
                }
                return out;
            };
            const auto with = play (true, 85), without = play (false, 85), low = play (true, 60);
            check (toneEnergy (with, 0, 220.0, sr, 0.02, 0.18) > 50.0 * toneEnergy (without, 0, 220.0, sr, 0.02, 0.18) + 1.0e-9,
                   "AD-LIB: il tasto C#5 suona la seconda frase del take delle esclamazioni");
            check (toneEnergy (low, 0, 180.0, sr, 0.02, 0.18) > 1.0e-6 && with.getMagnitude (0, 12000, 4800) < 0.01f,
                   "AD-LIB: sotto C5 la tastiera resta quella di prima, e l'esclamazione finisce da sola");
        }
    }

    std::cout << "\n== 0.5.0: SILLABE PER LINGUA ==" << std::endl;
    {
        struct L { const char* t; int n; int lang; };
        const L list[] = {
            { "la mia anima", 4, 5 }, { "sono andato a casa", 6, 5 }, { "citt\xC3\xA0 antica", 5, 5 }, { "notte, e poi", 4, 5 }, { "ho aperto la porta", 6, 5 },
            { "la noche es larga", 5, 6 }, { "t\xC3\xBA y yo", 3, 6 }, { "a noite \xC3\xA9 longa", 5, 2 },
            { "po\xC3\xA8te", 2, 7 }, { "cr\xC3\xA9""er", 2, 7 }, { "id\xC3\xA9""e", 2, 7 }, { "parlent", 1, 7 }, { "moment", 2, 7 }, { "aiment", 1, 7 }, { "souvent", 2, 7 },
            { "musique", 2, 7 }, { "th\xC3\xA9\xC3\xA2tre", 2, 7 }, { "vie", 1, 7 }, { "na\xC3\xAF""f", 2, 7 }, { "la nuit tombe", 3, 7 },
        };
        int ok = 0, tot = 0; juce::String wrong;
        for (auto& e : list)
        {
            ++tot;
            const int got = countSyllables (juce::String::fromUTF8 (e.t), e.lang);
            if (got == e.n) ++ok; else wrong << " [" << juce::String::fromUTF8 (e.t) << ": " << got << " invece di " << e.n << "]";
        }
        std::cout << "  righe e parole contate giuste: " << ok << " su " << tot << (wrong.isNotEmpty() ? "; sbagliate:" + wrong : juce::String()) << std::endl;
        check (ok == tot, "sinalefe (italiano, spagnolo, brasiliano) ed e muta / iati (francese): contate come si dicono");
    }

    std::cout << "\n== 0.5.0: STILI E SCRITTORE ==" << std::endl;
    {
        check (styles::count() == 12 && styles::menuNames().size() == 14 && styles::menuNames()[0] == "STYLE OFF" && styles::menuNames()[1] == "AUTO", "dodici stili, più OFF e AUTO");
        bool refsOk = true; juce::String bad;
        int nc; auto* chars = characterTable (nc);
        for (int i = 0; i < styles::count(); ++i)
        {
            const auto& sp = styles::get (i);
            bool chr = false; for (int k = 0; k < nc; ++k) chr = chr || juce::String (chars[k].name) == sp.character;
            const bool ok = patternNames().contains (sp.pattern) && (! sp.tune || scale::names().contains (sp.scale)) && chr
                            && Writer::moodNames().contains (sp.mood) && Writer::styleNames().contains (sp.textType) && juce::String (sp.brief).length() > 200
                            && juce::String (sp.adlibs).containsChar ('|');
            if (! ok) { refsOk = false; bad << " " << sp.code; }
        }
        check (refsOk, "ogni stile usa metriche, scale, caratteri e toni che esistono davvero" + bad);
        juce::String why;
        auto guessed = [&why] (const char* notes, double bpm, bool mel) { return juce::String (styles::get (styles::guess (notes, bpm, 0, mel, why)).code); };
        check (guessed ("un pezzo dub reggae, voce giamaicana", 120.0, false) == "D1" && guessed ("hip hop, boom bap, rime", 92.0, false) == "R1"
               && guessed ("", 122.0, false) == "P3" && guessed ("", 122.0, true) == "C1" && guessed ("accordi gospel, una voce soul", 120.0, false) == "C2",
               "AUTO senza Claude: sceglie dalle note sul pezzo, dal tempo, dalla melodia");
        check (styles::parseChoice ("C2\nGospel chords ask for it.", why) == styles::indexOfCode ("C2") && why == "Gospel chords ask for it"
               && styles::parseChoice ("I pick **R2**.", why) == styles::indexOfCode ("R2") && styles::parseChoice ("no idea", why) == -1,
               "AUTO con Claude: la risposta si legge anche se non è pulita; se non c'è un codice, non si inventa");
        check (styles::caution (styles::indexOfCode ("P2"), 5).contains ("rally") && styles::caution (styles::indexOfCode ("C1"), 4).contains ("tones")
               && styles::caution (styles::indexOfCode ("P2"), 0).isEmpty() && styles::caution (styles::indexOfCode ("C1"), 5).isEmpty(),
               "stile e lingua: dove l'Atlante dice 'con cautela' il plugin lo sa (e in inglese non avvisa mai)");
        bool six = true; for (int lang = 0; lang < 8; ++lang) { juce::StringArray l; l.addLines (styles::adlibs (0, lang, 5)); six = six && l.size() == 6; }
        check (six, "AD-LIB: sei esclamazioni pronte in ogni lingua");

        // lo scrittore con uno stile
        WriterRequest rq; rq.word = "night"; rq.length = 1; rq.language = 5;
        const auto& sp = styles::get (styles::indexOfCode ("R1"));
        rq.styleCode = sp.code; rq.styleName = sp.name; rq.styleBrief = sp.brief; rq.rhyme = sp.rhyme; rq.myWords = "Piazza Tasso\nil 23 barrato"; rq.alternates = true;
        rq.patternName = "BOOM BAP"; rq.patternShape = { "w w w w w S w w", "w w w w w S" };
        const auto up = Writer::aiUserPrompt (rq, true, "BOOM BAP");
        check (up.contains ("THE STYLE of this vocal (R1 JAZZ RAP)") && ! up.contains ("Form:") && up.contains ("RHYME: this is rap") && up.contains ("THE PRODUCER'S OWN WORDS")
               && up.contains ("Piazza Tasso") && up.contains ("sinalefe") && up.contains ("three hyphens"),
               "la richiesta a Claude porta lo stile, le rime, le parole dell'utente, le regole della lingua e le righe di ricambio");
        rq.styleCode = "D2";
        check (Writer::aiUserPrompt (rq, true, "THE ONE").contains ("1 to 3 very short lines") && ! Writer::aiUserPrompt (rq, true, "THE ONE").contains ("three hyphens"),
               "stile ONE WORD: si chiede quasi niente, e niente righe di ricambio");
        check (Writer::aiSystemPrompt (0).contains ("IT MUST NOT READ AS GENERATED") && Writer::aiSystemPrompt (5).contains ("IT MUST NOT READ AS GENERATED"),
               "la regola 'non deve sembrare generato' arriva a Claude in tutte le lingue");
        { juce::StringArray l; WriterRequest one; one.word = "water"; one.length = 2; one.styleCode = "D2"; l.addLines (Writer::write (one)); check (l.size() == 1, "stile ONE WORD senza l'AI: una riga sola"); }

        // righe di ricambio
        const auto tidy = Writer::tidy ("[low] Keys on the table.\nWe wait.\n\n---\n- Leave the door.\n-----\nCount the stairs.");
        check (Writer::mainPart (tidy) == "[low] Keys on the table.\nWe wait." && Writer::alternatesPart (tidy) == "Leave the door.\nCount the stairs.",
               "righe di ricambio: stanno sotto la riga di trattini e non fanno parte del copione detto");
        WriterRequest mq; mq.meter = { 5, 2 };
        check (Writer::meterMisses (tidy, mq).empty() && Writer::syllableCounts (tidy, 0) == "5 2", "le righe di ricambio non entrano nel conto delle sillabe");

        // "non deve sembrare generato"
        const juce::String cheesy = "[low] The city is a tapestry of neon.\nNot a street, but a river.\nLove, soul and energy tonight.\nKeys on the table.\nAnd that's all we ever needed.";
        const auto found = Writer::tells (cheesy, 0, {}, false);
        juce::String lines; for (auto& t : found) lines << t.line << " ";
        std::cout << "  righe segnalate: " << lines; for (auto& t : found) std::cout << " | " << t.line << ": " << t.why; std::cout << std::endl;
        check (lines == "1 2 3 5 ", "controllo locale: trova la parola di repertorio, 'non X ma Y', l'elenco di tre e la riga che tira le somme, e lascia stare la riga buona");
        check (Writer::tells ("[low] Keys on the table.\nThe 23 is late again.\nShe said wait.\nMm.", 0, {}, false).empty(), "un testo asciutto passa senza segnalazioni");
        check (Writer::tells ("The neon sign on Via Pisana.\nIt buzzes.\nKeys.", 0, "there is a neon sign in the track", false).empty(),
               "quello che ha scritto l'utente nelle note sul pezzo non è mai un difetto");
        const juce::String flat = "I walk the street at night.\nYou hold the door for me.\nWe count the stairs again.\nThey leave the lights on low.";
        check (Writer::tells (flat, 0, {}, false).size() == 1 && Writer::tells (flat, 0, {}, true).empty(), "righe tutte lunghe uguali: segnalate, ma non in metrica (lì decide la musica)");
        check (! Writer::tells (juce::String::fromUTF8 ("Senti la musica, senti il ritmo.\nLe chiavi sul tavolo."), 5, {}, false).empty()
               && Writer::tells (juce::String::fromUTF8 ("Senti la musica, senti il ritmo.\nLe chiavi sul tavolo."), 5, "voglio la frase senti la musica, senti il ritmo", false).empty(),
               "in italiano: lo slogan da club è segnalato, a meno che non l'abbia chiesto l'utente");
        const auto fix = Writer::aiFixPrompt ("PROMPT", cheesy, {}, found);
        check (fix.contains ("read like generated text") && fix.contains ("line 2: the frame 'not X, but Y'") && ! fix.contains ("miss the metre"), "la richiesta di correzione dice riga per riga che cosa non va");

        // le parole dell'utente nello scrittore interno
        int used = 0, first = 0;
        for (int seed = 1; seed <= 30; ++seed)
        {
            WriterRequest w; w.word = "night"; w.style = 0; w.length = 1; w.seed = seed; w.myWords = "Piazza Tasso alle tre\nfaro";
            juce::StringArray l; l.addLines (Writer::write (w));
            for (int i = 0; i < l.size(); ++i) if (l[i].contains ("Piazza Tasso alle tre")) { ++used; if (i == 0) ++first; }
        }
        std::cout << "  una riga del quaderno usata in " << used << " testi su 30" << std::endl;
        check (used >= 10 && used <= 28 && first == 0, "MY WORDS senza l'AI: ogni tanto una riga intera dell'utente entra nel testo (mai al posto della prima)");
    }

    std::cout << "\n== 0.6.0: RAP BARS (UNA RIGA PER BATTUTA), SCRITTORE PER FAMIGLIA, VOCI PER STILE ==" << std::endl;
    {
        const double sr = 48000.0;
        const auto names = patternNames();
        const double st = 0.125;                              // un sedicesimo a 120

        // tre righe: sei parole, tre parole, quindici parole (ogni parola dura 0,24 s nel parlato)
        {
            auto t = makeTake (24, 0.20, 0.04, 100);
            for (int i = 0; i < 24; ++i) t->words[(size_t) i].line = i < 6 ? 0 : (i < 9 ? 1 : 2);
            PlaySettings ps; ps.mode = modeFlow; ps.gate = 1.0f; ps.accent = 0.0f; ps.pattern = names.indexOf ("RAP BARS"); ps.unit = 0;
            auto on = onsetsOf (runEngine (*t, ps, 120.0, 8.4, 60), sr);
            std::vector<double> want;
            for (int k : { 0, 2, 5, 7, 10, 12,   22, 25, 28,   32, 34, 36, 38, 40, 42, 44, 46, 48, 50, 52, 54, 56, 58, 60 }) want.push_back (k * st);
            const double worst = on.size() == want.size() ? maxGridError (on, want) : 9.0;
            std::cout << "  RAP BARS: " << on.size() << " attacchi, errore massimo " << juce::String (worst * 1000.0, 2) << " ms" << std::endl;
            if (worst > 0.004) { std::cout << "    trovati:"; for (double o : on) std::cout << " " << juce::String (o / st, 2); std::cout << std::endl; }
            check (on.size() == want.size() && worst < 0.004, "RAP BARS: ogni riga sulla sua battuta, ogni attacco su un sedicesimo");
            check (on.size() >= 9 && std::abs (on[5] - 12 * st) < 0.004 && std::abs (on[8] - 28 * st) < 0.004 && std::abs (on.back() - 60 * st) < 0.004,
                   "RAP BARS: l'ultima parola di ogni riga cade sul quarto battito");
            check (on.size() >= 9 && std::abs (on[6] - 22 * st) < 0.004, "RAP BARS: una riga corta non si stira, parte più tardi e arriva comunque sul quattro");
            check (on.size() >= 12 && std::abs (on[9] - 32 * st) < 0.004 && std::abs (on.back() - 60 * st) < 0.004, "RAP BARS: una riga molto più lunga delle altre prende due battute");

            // lo stesso flow stampato due volte è identico (niente è lasciato al caso)
            auto a = runEngine (*t, ps, 120.0, 4.0, 60), b = runEngine (*t, ps, 120.0, 4.0, 60);
            float diff = 0.0f; for (int i = 0; i < a.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (a.getSample (0, i) - b.getSample (0, i)));
            check (diff < 1.0e-6f, "RAP BARS: due partenze uguali suonano uguali");

            // il tasto premuto a metà battuta (0,6 s: il sedicesimo più vicino è il quinto): la voce parte subito, e la
            // battuta della frase si conta da lì
            auto late = onsetsOf (runEngine (*t, ps, 120.0, 4.4, 60, 0.6), sr);
            if (late.size() >= 6) std::cout << "  RAP BARS a metà battuta: prima parola a " << juce::String (late[0], 3) << " s, seconda a " << juce::String (late[1], 3)
                                            << ", ultima della riga a " << juce::String (late[5], 3) << std::endl;
            check (late.size() >= 6 && std::abs (late[0] - 0.6) < 0.004 && std::abs (late[1] - (5 + 2) * st) < 0.004 && std::abs (late[5] - (5 + 12) * st) < 0.004,
                   "RAP BARS: suonato a metà battuta parte subito, e la battuta della frase si conta dalla nota");
            // HUMAN: le parole tengono un po' del posto che avevano nel parlato (qui la seconda cadeva dopo il suo sedicesimo,
            // la quinta prima); l'ultima della riga resta sul quattro
            auto hu = ps; hu.human = 1.0f;
            auto onHu = onsetsOf (runEngine (*t, hu, 120.0, 2.2, 60), sr);
            if (onHu.size() >= 6) std::cout << "  RAP BARS con HUMAN al massimo: la seconda parola " << juce::String ((onHu[1] - 2 * st) * 1000.0, 1) << " ms dopo il sedicesimo, la quinta "
                                            << juce::String ((10 * st - onHu[4]) * 1000.0, 1) << " ms prima, l'ultima a " << juce::String ((onHu[5] - 12 * st) * 1000.0, 1) << " ms dal quattro" << std::endl;
            check (onHu.size() >= 6 && onHu[1] - 2 * st > 0.010 && onHu[1] - 2 * st < 0.050 && 10 * st - onHu[4] > 0.010 && 10 * st - onHu[4] < 0.050 && std::abs (onHu[5] - 12 * st) < 0.016,
                   "RAP BARS con HUMAN: le parole tengono un po' del loro posto naturale, l'ultima resta sul quattro");

            // SPEED 1/2x: ogni riga prende due battute (i passi sono ottavi)
            auto ph = ps; ph.rate = 0;
            auto onH = onsetsOf (runEngine (*t, ph, 120.0, 7.6, 60), sr);
            if (onH.size() >= 9) { std::cout << "  RAP BARS a metà velocità:"; for (int i = 0; i < 9; ++i) std::cout << " " << juce::String (onH[(size_t) i] / (2 * st), 2); std::cout << " (in ottavi)" << std::endl; }
            // (la prima riga parte sul tasto; dalla seconda in poi l'ultima parola cade sul quattro della sua seconda battuta)
            check (onH.size() >= 9 && std::abs (onH[0]) < 0.004 && std::abs (onH[8] - (16 + 12) * 2 * st) < 0.004, "RAP BARS a metà velocità: ogni riga si stende su due battute");
        }
        // un take che non sa le sue righe (fatto prima della 0.5.0): vale la fine di ogni frase
        {
            auto t = makeTake (8, 0.20, 0.04, 4);
            PlaySettings ps; ps.mode = modeFlow; ps.gate = 1.0f; ps.accent = 0.0f; ps.pattern = names.indexOf ("RAP BARS"); ps.unit = 0;
            auto on = onsetsOf (runEngine (*t, ps, 120.0, 4.2, 60), sr);
            // (la prima frase parte sul tasto; la seconda arriva sul quattro della sua battuta)
            std::vector<double> want; for (int k : { 0, 3, 6, 9, 19, 22, 25, 28 }) want.push_back (k * st);
            check (on.size() == want.size() && maxGridError (on, want) < 0.004, "RAP BARS con un take che non sa le sue righe: una frase per battuta");
        }
        // con STRETCH le parole si allargano (o si stringono) insieme alla riga
        {
            std::vector<std::vector<double>> spec = { { 150 }, { 165 }, { 185 }, { 140 }, { 175 }, { 196 }, { 160 }, { 130 } };
            auto t = makeVoiceTake (spec, 0.16, 0.05, 0.05, 100);
            for (int i = 0; i < 8; ++i) t->words[(size_t) i].line = i / 4;
            PlaySettings ps; ps.mode = modeFlow; ps.gate = 1.0f; ps.accent = 0.0f; ps.pattern = names.indexOf ("RAP BARS"); ps.unit = 0; ps.stretch = true;
            // 150 BPM: un sedicesimo 0,1 s. Al naturale le parole sono a 0,26 s l'una dall'altra: la riga si allarga del 54%
            auto out = runEngine (*t, ps, 150.0, 3.6, 60);
            PitchRead pr (out, sr);
            float worst = 0.0f, still = 1.0f;
            for (int i = 0; i < 8; ++i)
            {
                const double at = (i / 4) * 1.6 + (i % 4) * 0.4;
                worst = juce::jmax (worst, std::abs (pr.midi (at + 0.04, at + 0.18) - hzToMidi (spec[(size_t) i][0])));
                still = juce::jmin (still, out.getMagnitude (0, (int) ((at + 0.20) * sr), (int) (0.02 * sr)));     // al naturale la vocale finirebbe a 0,16 s
            }
            std::cout << "  RAP BARS + STRETCH: errore di nota massimo " << juce::String (worst, 2) << " semitoni, suono a 0,20 s dall'attacco " << juce::String (still, 3) << std::endl;
            check (worst < 0.3f, "RAP BARS + STRETCH: ogni parola al suo posto nella battuta");
            check (still > 0.08f, "RAP BARS + STRETCH: le parole si allargano insieme alla riga, anche quella che la chiude");
            // riga stretta: a 180 BPM (battuta 1,33 s) la stessa riga va compressa e non deve perdere parole
            auto fast = runEngine (*t, ps, 180.0, 3.2, 60);
            PitchRead pf (fast, sr);
            const double s16 = 60.0 / 180.0 / 4.0;
            float worstF = 0.0f;
            for (int i = 0; i < 8; ++i) { const double at = (i / 4) * 16 * s16 + (i % 4) * 4 * s16; worstF = juce::jmax (worstF, std::abs (pf.midi (at + 0.04, at + 0.16) - hzToMidi (spec[(size_t) i][0]))); }
            check (worstF < 0.3f, "RAP BARS + STRETCH a tempo più veloce: le parole restano tutte, ognuna al suo posto");
        }

        // il calcolo, da solo: nove parole a 0,3 s l'una dall'altra, a 122 BPM, stanno in una battuta strette al 61%
        {
            const double on[] = { 0.0, 0.3, 0.6, 0.9, 1.2, 1.5, 1.8, 2.1, 2.4 };
            juce::int64 step[9]; float resid[9];
            const auto f = Engine::fitLine (on, 9, 60.0 / 122.0 / 4.0, step, resid);
            bool ok = f.bars == 1 && std::abs (f.scale - 0.615) < 0.01;
            const juce::int64 want[] = { 0, 1, 3, 4, 6, 7, 9, 10, 12 };
            for (int k = 0; k < 9; ++k) ok = ok && step[k] == want[k] && std::abs (resid[k]) <= 0.5001f;
            check (ok, "RAP BARS: nove parole in una battuta a 122 BPM, strette al 61%, l'ultima sul quattro");
            const double slow[] = { 0.0, 1.0, 2.0, 3.0, 4.0 };
            const auto g = Engine::fitLine (slow, 5, 60.0 / 122.0 / 4.0, step, resid);
            check (g.bars == 2 && step[4] == 28 && step[0] == 0 && g.scale > 0.8 && g.scale < 0.9, "RAP BARS: una riga che andrebbe stretta sotto il 45% prende due battute");
            // il passo lo decide la riga di mezzo, una volta per tutte: una voce lenta fa due battute per riga, dall'inizio alla fine
            check (Engine::barsPerLine (2.2, 60.0 / 122.0 / 4.0) == 1 && Engine::barsPerLine (3.6, 60.0 / 122.0 / 4.0) == 2 && Engine::barsPerLine (2.2, 60.0 / 90.0 / 4.0) == 1,
                   "RAP BARS: quante battute per riga lo decide la riga di mezzo (una voce lenta: due, per tutto il testo)");
            const auto h = Engine::fitLine (on, 9, 60.0 / 122.0 / 4.0, step, resid, 2);
            check (h.bars == 2 && step[8] == 28 && h.scale > 1.4, "RAP BARS: con due battute per riga, anche la riga corta ne prende due e chiude sul quattro della seconda");
        }

        // quante sillabe tiene una battuta
        check (Writer::rapBarSyllables (122.0, 4.0, 1) == 9 && Writer::rapBarSyllables (90.0, 4.0, 1) == 12 && Writer::rapBarSyllables (100.0, 4.0, 1) == 11
               && Writer::rapBarSyllables (122.0, 4.0, 0) == 16 && Writer::rapBarSyllables (0.0, 4.0, 1) == 0,
               "rap: le sillabe per battuta vengono dal tempo (9 a 122 BPM, 12 a 90)");

        // lo scrittore per il rap
        {
            WriterRequest rq; rq.word = "time and space"; rq.length = 1; rq.family = "RAP"; rq.rhyme = true; rq.styleCode = "R1"; rq.styleName = "JAZZ RAP";
            rq.styleBrief = styles::get (styles::indexOfCode ("R1")).brief; rq.bpm = 122.0; rq.meterRange = true; rq.meter = { 9 }; rq.alternates = true;
            rq.sung = true; rq.seed = 3; rq.brief = juce::String::repeatedString ("x", 2400) + " ENDMARK";
            const auto sys = Writer::aiSystemPrompt (rq), up = Writer::aiUserPrompt (rq, true, "RAP BARS");
            check (sys.contains ("A Tribe Called Quest") && sys.contains ("J Dilla") && sys.contains ("OutKast") && sys.contains ("WHAT KILLS A VERSE") && sys.contains ("the rent is due")
                   && ! sys.contains ("rhyming couplets") && ! sys.contains ("One sentence per line") && sys.contains ("OUTPUT."),
                   "rap: le istruzioni di fondo sono quelle di un MC (niente regole da frase campionata)");
            check (sys.contains ("SAY IT PLAIN") && sys.contains ("in their second language") && sys.contains ("No riddles") && sys.contains ("Erykah Badu") && sys.contains ("THE HOOK:")
                   && ! sys.contains ("invented word.") && ! sys.contains ("catches a second late") && ! sys.contains ("the sky seen from a parking lot")
                   && ! juce::String (rq.styleBrief).contains ("Subjects:") && juce::String (rq.styleBrief).contains ("Erykah Badu")
                   && ! juce::String (styles::get (styles::indexOfCode ("R2")).brief).contains ("abstract rap") && juce::String (styles::get (styles::indexOfCode ("R2")).brief).contains ("plain sense"),
                   "0.6.1, rap: prima di tutto frasi chiare, capite al primo ascolto; niente indovinelli né elenchi di soggetti; un hook che torna");
            check (Writer::aiEffort (rq) == "high" && Writer::aiEffort (WriterRequest()) == "medium", "rap: Claude ragiona di più che per una frase parlata");
            check (up.contains ("Given words: time and space") && up.contains ("apart from the others") && up.contains ("8 bars (8 lines)") && up.contains ("ONE LINE = ONE BAR")
                   && up.contains ("about 9 syllables") && up.contains ("lines of 8 to 10") && up.contains ("never more than 11") && up.contains ("three other hooks") && up.contains ("one spare couplet")
                   && up.contains ("Only the hook line may be shorter") && up.contains ("ONE VOICE") && ! up.contains ("At least one more rhyme")
                   && up.contains ("ENDMARK") && up.contains ("THE PRODUCER'S NOTES") && ! up.contains ("THE VOICE WILL SING") && ! up.contains ("Prefer short, hard words"),
                   "rap: strofe a barre, quante sillabe tiene una battuta, le note dell'utente intere, niente istruzioni da canto");
            rq.length = 2; check (Writer::aiUserPrompt (rq, true, "RAP BARS").contains ("16 bars"), "rap: SPEECH = sedici barre");
            rq.length = 0; check (Writer::aiUserPrompt (rq, true, "RAP BARS").contains ("2 bars"), "rap: LINE = due barre");
            rq.length = 1;
            const auto ex = Writer::exemplars (rq);
            check (ex.contains ("THE LEVEL") && ! ex.containsIgnoreCase ("space") && ! ex.containsIgnoreCase ("time") && juce::StringArray::fromLines (ex).size() > 12,
                   "gli esempi del livello voluto: tre, e mai quelli che contengono le parole date");
            WriterRequest it = rq; it.language = 5;
            check (Writer::aiSystemPrompt (it).contains ("LANGUAGE. Write in") && Writer::exemplars (it).contains ("in English only") && Writer::aiUserPrompt (it, true, "RAP BARS").contains ("share a syllable"),
                   "rap in un'altra lingua: mestiere uguale, lingua e conteggio suoi");

            // fuori misura è solo chi sta molto sopra o molto sotto
            const juce::String verse = "[warm] One two three four five six seven eight nine.\nThis line is far too long for any bar at this slow tempo here.\nShort.\nEight syllables are fine in here.";
            const auto mm = Writer::meterMisses (verse, rq);
            std::cout << "  barre fuori misura:"; for (auto& m : mm) std::cout << " riga " << m.line << " (" << m.got << ")"; std::cout << std::endl;
            check (mm.size() == 2 && mm[0].line == 2 && mm[0].range && mm[1].line == 3, "rap: fuori misura è la barra troppo lunga o troppo corta, non quella con una sillaba in più");
            const auto ed = Writer::aiEditPrompt (rq, "PROMPT", verse, mm, {});
            check (ed.contains ("EDITOR'S PASS") && ed.contains ("two weakest bars") && ed.contains ("a bar holds about 9") && ed.contains ("ear test") && ed.contains ("say back"),
                   "rap: la passata dell'editor fa prima la prova dell'orecchio, poi cambia le barre deboli e controlla l'hook");
            check (Writer::tells ("Falling like a feather, late like a letter.\nQuick as a rumour, light as a debt.\nBread, milk and a paper.\nSame again for the fourth.", 0, {}, false, "RAP").empty(),
                   "rap: similitudini, elenchi e righe pari sono mestiere, non un difetto");
            const auto rt = Writer::tells ("Time flies when you keep it moving.\nBoss said smile more, I said pay me more,\nThe rent is due on the third floor.", 0, {}, false, "RAP");
            juce::String why; for (auto& x : rt) why << x.line << ":" << x.why << " | ";
            check (rt.size() == 3 && why.contains ("time flies") && why.contains ("copied from the examples") && why.contains ("flat fact"),
                   "rap: le frasi fatte del genere, un fatto piatto e una riga copiata dagli esempi tornano a Claude (" + why + ")");

            // 0.6.1: una strofa chiara, da conversazione, con l'hook in apertura e in chiusura: è il bersaglio, deve passare liscia
            {
                const juce::String plain =
                    "[warm, close to the microphone] Different is the whole point.\n"
                    "They said fit in, I couldn't find the door,\n"
                    "built my own room on a different floor.\n"
                    "Now the same ones knock and ask me for the key,\n"
                    "funny how the odd one's who they want to be.\n"
                    "I never changed my walk to match the street,\n"
                    "I let the street catch up, it's got good feet.\n"
                    "Different is the whole point.\n"
                    "---\nNobody claps for the copy.\nI was never late, I was somewhere else.\nYou can keep the map, I know the way.\n"
                    "I'm not lost, I just don't live on your street,\nsame town, baby, different feet.";
                const auto pm = Writer::meterMisses (plain, rq);
                const auto pt = Writer::tells (plain, 0, {}, true, "RAP");
                std::cout << "  strofa chiara: sillabe " << Writer::syllableCounts (plain, 0) << ", fuori misura " << pm.size() << ", segni " << pt.size();
                for (auto& x : pt) std::cout << " [" << x.line << ": " << x.why << "]";
                std::cout << std::endl;
                check (pm.empty() && pt.empty(), "0.6.1: una strofa chiara con l'hook in apertura e in chiusura passa senza correzioni");
                const juce::String mid = "Different is the whole point.\nThey said fit in, I couldn't find the door,\nNo way.\nbuilt my own room on a different floor.\nDifferent is the whole point.";
                const auto m2 = Writer::meterMisses (mid, rq);
                check (m2.size() == 1 && m2[0].line == 3, "0.6.1: una riga corta in mezzo, che non è l'hook, resta fuori misura");
                const juce::String ret = "Stay odd, baby.\nThey said fit in, I couldn't find the door,\nStay odd, baby.\nbuilt my own room on a different floor.\nStay odd, baby.";
                check (Writer::meterMisses (ret, rq).empty(), "0.6.1: l'hook può essere più corto di una battuta, anche quando torna in mezzo");
                check (Writer::tells ("It ain't the clothes, it's how I wear the wait.\nSecond line here for the count.", 0, {}, true, "RAP").empty()
                       && Writer::tells ("It ain't the clothes, it's how I wear the wait.\nIt ain't the room, it's who walks in.", 0, {}, true, "RAP").size() == 1
                       && Writer::tells ("It ain't the clothes, it's how I wear the wait.\nKeys.", 0, {}, true).size() == 1,
                       "0.6.1: nel rap \"it ain't X, it's Y\" passa una volta (è un modo di dire del genere), dalla seconda torna indietro");
                WriterRequest solo = rq; solo.word = {};
                bool anyAB = false; for (int sd = 0; sd < 40; ++sd) { solo.seed = sd; anyAB = anyAB || Writer::exemplars (solo).contains ("A: "); }
                WriterRequest two = solo; two.duo = true; two.seed = 7;
                check (! anyAB && Writer::exemplars (two).contains ("A: You showed up") && Writer::aiUserPrompt (two, true, "RAP BARS").contains ("TWO VOICES")
                       && juce::StringArray::fromLines (Writer::exemplars (two)).size() > 12,
                       "0.6.1: l'esempio a due voci e le righe A: e B: solo quando la voce B è accesa");
                WriterRequest sg; sg.family = "SUNG"; WriterRequest sp; sp.family = "SPOKEN";
                check (Writer::aiSystemPrompt (sg).contains ("clear the first time it is heard") && Writer::aiSystemPrompt (0).contains ("never a riddle")
                       && Writer::aiEditPrompt (sg, "PROMPT", "a\nb", {}, {}).contains ("ear test") && ! Writer::exemplars (sg).contains ("Late bus")
                       && ! Writer::exemplars (sp).contains ("I counted the stairs"),
                       "0.6.1: anche ritornelli e parlato devono capirsi al primo ascolto");
            }
        }
        // lo scrittore per i ritornelli e per il parlato
        {
            WriterRequest sq; sq.word = "water"; sq.family = "SUNG"; sq.styleCode = "C2"; sq.styleName = "SOUL"; sq.styleBrief = styles::get (styles::indexOfCode ("C2")).brief;
            sq.sung = true; sq.alternates = true; sq.length = 1; sq.patternName = "MANTRA"; sq.patternShape = { "S w S" };
            const auto ss = Writer::aiSystemPrompt (sq), su = Writer::aiUserPrompt (sq, true, "MANTRA");
            check (ss.contains ("WHAT MAKES A HOOK STAY") && ss.contains ("a list of nouns is not a thought") && Writer::aiEffort (sq) == "high",
                   "ritornelli: istruzioni da autore di ritornelli, e un elenco di cose non è un pensiero");
            check (su.contains ("three more hooks") && su.contains ("THE VOICE WILL SING") && su.contains ("run over two bars") && su.contains ("THE LEVEL. Three hooks")
                   && ! juce::String (sq.styleBrief).contains ("hands, breath, water"),
                   "ritornelli: tre ritornelli di ricambio; con un disegno rado una riga può prendere due battute; niente elenchi di parole nello stile");
            check (Writer::aiEditPrompt (sq, "PROMPT", "a\nb", {}, {}).contains ("a stranger would sing back"), "ritornelli: la passata dell'editor chiede la riga che uno sconosciuto canterebbe");
            WriterRequest none;
            check (Writer::aiSystemPrompt (none) == Writer::aiSystemPrompt (0) && Writer::aiSystemPrompt (0).contains ("DEPTH.") && Writer::aiSystemPrompt (5).contains ("DEPTH.")
                   && Writer::aiSystemPrompt (0).contains ("images that carry a thought") && Writer::exemplars (none).contains ("a plain sentence with a thought under it"),
                   "parlato: concreto non vuol dire piatto, in tutte le lingue");
            WriterRequest one; one.styleCode = "D2"; one.family = "DUB";
            check (! Writer::aiUserPrompt (one, true, "THE ONE").contains ("THE LEVEL"), "ONE WORD: nessun esempio, lì si chiede quasi niente");
        }
        // le voci per ogni stile
        {
            int nt; auto* types = voiceTypeTable (nt);
            bool all = true; juce::String bad;
            for (int i = 0; i < styles::count(); ++i)
            {
                juce::StringArray wanted; wanted.addTokens (styles::get (i).voices, "|", "");
                const auto en = styles::voices (i, 0), itv = styles::voices (i, 5), ja = styles::voices (i, 1);
                if ((int) en.size() != wanted.size() || en.size() < 6 || itv.size() != 4 || ja.size() != 4) { all = false; bad << " " << styles::get (i).code; }
                for (auto& v : itv) if (v.lang != "it" || v.fallback != "*" || ! v.label.startsWith ("ITALIAN")) { all = false; bad << " " << styles::get (i).code << "/it"; }
            }
            check (all, "ogni stile ha le sue voci: i tipi nominati esistono tutti, e ci sono anche per le altre lingue" + bad);
            const auto r1 = styles::voices (styles::indexOfCode ("R1"), 0);
            check (r1.size() == 8 && r1[0].label == "HIP HOP  M" && r1[0].query == "hip hop" && r1[0].gender == "male" && r1[0].fallback == "rapper" && nt == 106,
                   "stile rap: per prime le voci hip hop (sei tipi di voce nuovi, 106 in tutto)");
            check (styles::voices (styles::indexOfCode ("C2"), 1)[0].label == "JAMAICAN  M" && styles::voices (-1, 0).empty(), "in giamaicano le voci sono giamaicane; senza stile, nessun consiglio");
            check (styles::deliveryTag (styles::indexOfCode ("R1")).contains ("rapping") && styles::deliveryTag (styles::indexOfCode ("R2")).contains ("deadpan")
                   && styles::deliveryTag (styles::indexOfCode ("P1")).isEmpty(), "rap: alla voce si chiede di rappare");
            const auto rapped = chantText ("One.\nTwo.\nThree.\nFour.\n[low] Five.", "rapping, relaxed");
            check (rapped.startsWith ("[rapping, relaxed] One.") && rapped.contains ("\nTwo.\nThree.\nFour.\n[low, rapping, relaxed] Five."), "rap: il tag va sulla prima riga e poi ogni quattro barre");
            juce::ignoreUnused (types);
        }
    }

    std::cout << "\n== 0.6.3: SPEED E WORD (LA VELOCITÀ DELLA VOCE E DI OGNI PAROLA, SENZA CAMBIARE NOTA) ==" << std::endl;
    {
        const double sr = 48000.0;
        const auto names = patternNames();
        // quattro parole uguali: 50 ms di consonante, 300 ms di vocale a 150 Hz, 50 ms di pausa = 400 ms l'una
        std::vector<std::vector<double>> four = { { 150 }, { 150 }, { 150 }, { 150 } };
        auto vt = makeVoiceTake (four, 0.30, 0.05, 0.05, 100);
        const double wordSec = 0.40;
        PlaySettings ps; ps.mode = modeOneShot; ps.human = 0.0f;
        auto spacing = [&] (const juce::AudioBuffer<float>& out, std::vector<double>* onOut = nullptr)
        {
            auto on = onsetsOf (out, sr, 0.15f);
            if (onOut != nullptr) *onOut = on;
            std::vector<double> gaps;
            for (size_t i = 1; i < on.size(); ++i) gaps.push_back (on[i] - on[i - 1]);
            return gaps;
        };

        // 1) SPEED: la frase dura naturale / velocità, parola per parola, e la nota resta quella
        double worstDur = 0.0, worstNote = 0.0; int wrongCount = 0;
        for (double sp : { 0.5, 0.7, 0.85, 1.25, 1.6, 2.0 })
        {
            auto pv = ps; pv.speed = (float) sp;
            auto out = runEngine (*vt, pv, 120.0, 4.0 * wordSec / sp + 0.6, 60);
            std::vector<double> on;
            auto gaps = spacing (out, &on);
            if (gaps.size() != 3) { ++wrongCount; continue; }
            for (auto g : gaps) worstDur = juce::jmax (worstDur, std::abs (g / (wordSec / sp) - 1.0));
            PitchRead pr (out, sr);
            for (auto o : on) worstNote = juce::jmax (worstNote, (double) std::abs (pr.midi (o + 0.04 / sp, o + 0.22 / sp) - hzToMidi (150.0)));
        }
        std::cout << "  SPEED dal 50% al 200%: la distanza fra le parole sbaglia al massimo del " << juce::String (worstDur * 100.0, 2)
                  << "%, la nota al massimo di " << juce::String (worstNote * 100.0, 1) << " cent" << std::endl;
        check (wrongCount == 0 && worstDur < 0.02, "SPEED: ogni parola dura naturale / velocità (entro il 2%), dal 50% al 200%");
        check (worstNote < 0.15, "SPEED: la nota della voce non cambia (entro 15 cent)");

        // 2) a velocità naturale non cambia niente: la voce non viene nemmeno ricostruita
        {
            auto a = runEngine (*vt, ps, 120.0, 2.2, 60);
            auto pv = ps; pv.speed = 1.0f; pv.selWord = 2; pv.wordSpeed = 1.0f;
            auto b = runEngine (*vt, pv, 120.0, 2.2, 60);
            float diff = 0.0f;
            for (int i = 0; i < a.getNumSamples(); ++i) diff = juce::jmax (diff, std::abs (a.getSample (0, i) - b.getSample (0, i)));
            check (diff < 1.0e-7f, "SPEED e WORD al 100%: l'audio è identico a prima, campione per campione");
        }

        // 3) WORD: una parola sola più lenta. Le altre restano com'erano, e quelle dopo arrivano più tardi di quanto serve
        {
            auto t2 = makeVoiceTake (four, 0.30, 0.05, 0.05, 100);
            t2->words[1].rate = 0.5f; t2->updateRated();
            auto gaps = spacing (runEngine (*t2, ps, 120.0, 2.8, 60));
            std::cout << "  WORD, seconda parola al 50%: distanze fra gli attacchi";
            for (auto g : gaps) std::cout << " " << juce::String (g * 1000.0, 1);
            std::cout << " ms (naturale 400)" << std::endl;
            check (gaps.size() == 3 && std::abs (gaps[0] - 0.40) < 0.012 && std::abs (gaps[1] - 0.80) < 0.02 && std::abs (gaps[2] - 0.40) < 0.012,
                   "WORD: la parola scelta dura il doppio, le altre come prima");
            // lo stesso risultato quando la velocità arriva dal comando (parola scelta) e nel take non è ancora scritta
            auto pv = ps; pv.selWord = 1; pv.wordSpeed = 0.5f;
            auto live = spacing (runEngine (*vt, pv, 120.0, 2.8, 60));
            check (live.size() == 3 && std::abs (live[1] - gaps[1]) < 0.004, "WORD: il comando vale subito per la parola scelta, anche prima di essere scritto nel take");
            // più svelta
            t2->words[1].rate = 2.0f; t2->words[2].rate = 1.0f; t2->updateRated();
            auto fast = spacing (runEngine (*t2, ps, 120.0, 2.2, 60));
            check (fast.size() == 3 && std::abs (fast[1] - 0.20) < 0.015 && std::abs (fast[0] - 0.40) < 0.012, "WORD al 200%: la parola dura la metà");
            // SPEED e WORD insieme si moltiplicano
            t2->words[1].rate = 0.5f; t2->updateRated();
            auto pb = ps; pb.speed = 0.8f;
            auto both = spacing (runEngine (*t2, pb, 120.0, 3.4, 60));
            check (both.size() == 3 && std::abs (both[0] - 0.50) < 0.015 && std::abs (both[1] - 1.00) < 0.03, "SPEED 80% e WORD 50% insieme: la parola dura 2.5 volte, le altre 1.25");
        }

        // 4) SLICE: il tasto di una parola la suona alla sua velocità, e dice al plugin quale parola è stata suonata
        {
            auto t2 = makeVoiceTake (four, 0.30, 0.05, 0.05, 100);
            auto pv = ps; pv.mode = modeSlice; pv.unit = 0;
            const double nat = lastLoud (runEngine (*t2, pv, 120.0, 1.2, Engine::baseNote + 2), sr, 0.05f);
            t2->words[2].rate = 0.5f; t2->updateRated();
            const double slow = lastLoud (runEngine (*t2, pv, 120.0, 1.6, Engine::baseNote + 2), sr, 0.05f);
            const double other = lastLoud (runEngine (*t2, pv, 120.0, 1.2, Engine::baseNote + 1), sr, 0.05f);
            std::cout << "  SLICE: la parola dura " << juce::String (nat * 1000.0, 0) << " ms al naturale, " << juce::String (slow * 1000.0, 0) << " ms al 50%; un'altra parola "
                      << juce::String (other * 1000.0, 0) << " ms" << std::endl;
            check (std::abs (slow / nat - 2.0) < 0.12 && std::abs (other / nat - 1.0) < 0.06, "SLICE: la parola rallentata dura il doppio, le altre come prima");
            Engine e; e.prepare (sr); e.setTake (t2.get());
            juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, Engine::baseNote + 3, 1.0f), 0);
            Transport tr; buf.clear(); e.process (buf, m, tr, pv);
            check (e.sliceHit.load() == 3 && e.sliceSeq.load() == 1, "SLICE: il motore dice quale parola è stata suonata (è quella che poi gira WORD)");
        }

        // 5) girare SPEED mentre la frase suona: la voce lo segue subito
        {
            Engine e; e.prepare (sr); e.setTake (vt.get());
            Transport tr; tr.bpm = 120.0; tr.playing = true;
            const int block = 256, total = (int) (4.0 * sr);
            juce::AudioBuffer<float> out (2, total), buf (2, block); out.clear();
            auto pv = ps; pv.speed = 1.0f; pv.stretch = true;       // (STRETCH acceso solo per avere già la voce ricostruita: in 1-SHOT non stira niente)
            for (int pos = 0; pos + block <= total; pos += block)
            {
                buf.clear(); juce::MidiBuffer m;
                if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
                if (pos >= (int) (0.45 * sr)) pv.speed = 0.5f;       // a metà della seconda parola
                tr.ppq = (double) pos / sr * 2.0;
                e.process (buf, m, tr, pv);
                out.copyFrom (0, pos, buf, 0, 0, block);
            }
            auto gaps = spacing (out);
            if (gaps.size() == 3) std::cout << "  SPEED girato al 50% mentre suona: distanze " << juce::String (gaps[0] * 1000.0, 0) << ", " << juce::String (gaps[1] * 1000.0, 0) << ", " << juce::String (gaps[2] * 1000.0, 0) << " ms" << std::endl;
            check (gaps.size() == 3 && std::abs (gaps[0] - 0.40) < 0.012 && gaps[1] > 0.6 && gaps[1] < 0.82 && std::abs (gaps[2] - 0.80) < 0.03,
                   "SPEED girato mentre la frase suona: la parola in corso rallenta da lì, quelle dopo vanno alla velocità nuova");
        }

        // 6) FLOW senza STRETCH: le parole durano quanto dice SPEED, e chi le mette sul beat ne tiene conto
        {
            auto pf = ps; pf.mode = modeFlow; pf.gate = 2.0f; pf.accent = 0.0f; pf.unit = 0; pf.fit = true;
            pf.pattern = names.indexOf ("NATURAL 1/16");
            auto n1 = onsetsOf (runEngine (*vt, pf, 120.0, 2.6, 60), sr, 0.15f);
            auto ph = pf; ph.speed = 0.5f;
            auto n2 = onsetsOf (runEngine (*vt, ph, 120.0, 4.4, 60), sr, 0.15f);
            // (la prima parola parte sul tasto, con la sua consonante davanti; le altre devono stare sui sedicesimi del progetto)
            double off = 0.0; bool grid = n2.size() == 4;
            for (size_t i = 1; i < n2.size(); ++i) off = juce::jmax (off, std::abs (n2[i] / 0.125 - std::round (n2[i] / 0.125)));
            std::cout << "  FLOW NATURAL 1/16: attacchi a SPEED 100%"; for (auto o : n1) std::cout << " " << juce::String (o, 3);
            std::cout << "; al 50%"; for (auto o : n2) std::cout << " " << juce::String (o, 3); std::cout << std::endl;
            check (n1.size() == 4 && grid && off < 0.05 && std::abs ((n2[3] - n2[0]) - 2.0 * (n1[3] - n1[0])) < 0.13,
                   "FLOW NATURAL con SPEED al 50%: la frase prende il doppio del tempo e ogni parola resta su un sedicesimo");
            // metrica fissa + WHOLE WORDS: una parola più lunga occupa più passi
            pf.pattern = names.indexOf ("STRAIGHT 8"); ph = pf; ph.speed = 0.5f;
            auto f1 = onsetsOf (runEngine (*vt, pf, 120.0, 3.0, 60), sr, 0.15f);
            auto f2 = onsetsOf (runEngine (*vt, ph, 120.0, 5.0, 60), sr, 0.15f);
            if (f1.size() >= 2 && f2.size() >= 2) std::cout << "  FLOW STRAIGHT 8 + WHOLE WORDS: fra le parole " << juce::String ((f1[1] - f1[0]) * 1000.0, 0) << " ms a SPEED 100%, "
                                                         << juce::String ((f2[1] - f2[0]) * 1000.0, 0) << " ms al 50%" << std::endl;
            check (f1.size() == 4 && f2.size() == 4 && (f2[1] - f2[0]) > (f1[1] - f1[0]) + 0.2 && std::abs (std::fmod (f2[1] + 0.002, 0.25) - 0.002) < 0.006,
                   "FLOW con una metrica fissa: una parola rallentata occupa più passi, e la successiva resta sulla griglia");
            // e la voce di ogni parola dura davvero di più (non viene solo spostata)
            auto pg = pf; pg.fit = false; pg.gate = 2.0f; pg.pattern = names.indexOf ("THE ONE");
            auto one1 = runEngine (*vt, pg, 120.0, 1.8, 60); pg.speed = 0.5f;
            auto one2 = runEngine (*vt, pg, 120.0, 1.8, 60);
            const double l1 = lastLoud (one1, sr, 0.05f), l2 = lastLoud (one2, sr, 0.05f);
            check (l2 > l1 + 0.2, "FLOW senza STRETCH: la parola suonata dura di più quando SPEED scende");
        }

        // 7) RAP BARS + STRETCH: una parola rallentata si prende più spazio nella riga, e la riga chiude lo stesso sul quattro
        {
            std::vector<std::vector<double>> eight = { { 150 }, { 165 }, { 185 }, { 140 }, { 175 }, { 196 }, { 160 }, { 130 } };
            auto rt = makeVoiceTake (eight, 0.16, 0.05, 0.05, 100);
            for (int i = 0; i < 8; ++i) rt->words[(size_t) i].line = i / 4;
            PlaySettings pr; pr.mode = modeFlow; pr.gate = 1.0f; pr.accent = 0.0f; pr.unit = 0; pr.stretch = true; pr.human = 0.0f;
            pr.pattern = names.indexOf ("RAP BARS");
            auto a = onsetsOf (runEngine (*rt, pr, 120.0, 4.4, 60), sr, 0.15f);
            rt->words[5].rate = 0.5f; rt->updateRated();
            auto b = onsetsOf (runEngine (*rt, pr, 120.0, 4.4, 60), sr, 0.15f);
            if (a.size() == 8 && b.size() == 8)
            {
                std::cout << "  RAP BARS, seconda riga (sedicesimi dalla nota): com'è"; for (int i = 4; i < 8; ++i) std::cout << " " << juce::String (a[(size_t) i] / 0.125, 2);
                std::cout << "; con la seconda parola al 50%"; for (int i = 4; i < 8; ++i) std::cout << " " << juce::String (b[(size_t) i] / 0.125, 2); std::cout << std::endl;
            }
            check (a.size() == 8 && b.size() == 8 && std::abs (b[7] - a[7]) < 0.006 && std::abs (b[7] - 28 * 0.125) < 0.02,
                   "RAP BARS: con una parola rallentata l'ultima della riga resta sul quattro");
            check (a.size() == 8 && b.size() == 8 && (b[6] - b[5]) > (a[6] - a[5]) + 0.1 && b[5] < a[5] + 0.006,
                   "RAP BARS: la parola rallentata si prende più sedicesimi, quelle prima le fanno posto");
        }

        // 7b) un progetto a 44.1 kHz (il take è a 48): durata e nota restano giuste
        {
            const double hsr = 44100.0;
            Engine e; e.prepare (hsr); e.setTake (vt.get());
            Transport tr; tr.bpm = 120.0; tr.playing = true;
            const int block = 256, total = (int) (3.9 * hsr);
            juce::AudioBuffer<float> out (2, total), buf (2, block); out.clear();
            auto pv = ps; pv.speed = 0.5f;
            for (int pos = 0; pos + block <= total; pos += block)
            {
                buf.clear(); juce::MidiBuffer m;
                if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
                tr.ppq = (double) pos / hsr * 2.0;
                e.process (buf, m, tr, pv);
                out.copyFrom (0, pos, buf, 0, 0, block);
            }
            auto on = onsetsOf (out, hsr, 0.15f);
            PitchRead pr (out, hsr);
            double worst = 0.0;
            for (size_t i = 1; i < on.size(); ++i) worst = juce::jmax (worst, std::abs ((on[i] - on[i - 1]) / 0.8 - 1.0));
            const float note = on.size() > 1 ? pr.midi (on[1] + 0.1, on[1] + 0.5) : 0.0f;
            std::cout << "  a 44.1 kHz, SPEED 50%: " << on.size() << " attacchi, distanza sbagliata al massimo del " << juce::String (worst * 100.0, 2) << "%, nota a "
                      << juce::String ((note - hzToMidi (150.0)) * 100.0f, 1) << " cent" << std::endl;
            check (on.size() == 4 && worst < 0.02 && std::abs (note - hzToMidi (150.0)) < 0.15f, "SPEED in un progetto a 44.1 kHz: durata e nota giuste");
        }

        // 7c) agli estremi (SPEED 50% con una parola al 25%; SPEED 200% con una parola al 400%) il motore resta in piedi:
        //     suono finito, niente numeri impossibili, e la parola più lenta dura davvero molto di più
        {
            auto t2 = makeVoiceTake (four, 0.30, 0.05, 0.05, 100);
            t2->words[1].rate = 0.25f; t2->updateRated();
            auto pv = ps; pv.speed = 0.5f;
            auto slow = runEngine (*t2, pv, 120.0, 8.0, 60);
            t2->words[1].rate = 4.0f; t2->updateRated(); pv.speed = 2.0f;
            auto fast = runEngine (*t2, pv, 120.0, 2.0, 60);
            bool finite = true; float top = 0.0f;
            for (auto* b : { &slow, &fast })
                for (int i = 0; i < b->getNumSamples(); ++i) { const float v = b->getSample (0, i); finite = finite && std::isfinite (v); top = juce::jmax (top, std::abs (v)); }
            auto gs = spacing (slow), gf = spacing (fast);
            if (gs.size() == 3 && gf.size() == 3) std::cout << "  estremi: parola al 25% con SPEED 50% dura " << juce::String (gs[1], 2) << " s (naturale 0.40, chiesta 3.20); al 400% con SPEED 200% "
                                                           << juce::String (gf[1] * 1000.0, 0) << " ms (chiesta 50)" << std::endl;
            check (finite && top < 1.5f && gs.size() == 3 && gs[1] > 2.4 && gs[1] < 3.4 && gf.size() == 3 && gf[1] < 0.13, "agli estremi il motore regge: suono pulito, la parola dura molto di più o molto di meno");
        }

        // 8) senza l'analisi della voce (non dovrebbe capitare) SPEED non fa danni: la voce esce com'è
        {
            auto raw = makeTake (3);
            auto pv = ps; pv.speed = 0.6f;
            auto out = runEngine (*raw, pv, 120.0, 1.5, 60);
            check (onsetsOf (out, sr).size() == 3, "un take senza l'analisi della voce suona com'è anche con SPEED girato");
        }
    }

    std::cout << "\n== 0.6.3: LO STRETCH DEVE SUONARE NATURALE (NIENTE ROBOT, NIENTE METALLO) ==" << std::endl;
    {
        const double sr = 48000.0;
        // Una voce finta con dentro quello che fa suonare male uno stretch fatto in fretta: il soffio dentro la vocale,
        // una "s" lunga, lo scoppio di una "t".
        auto makeHard = [&] (int& sA, int& sB, int& burstAt, int& vowelA, int& vowelB)
        {
            Take::Ptr t = new Take();
            const int n = (int) (1.9 * sr);
            t->audio.setSize (1, n); t->audio.clear();
            auto* d = t->audio.getWritePointer (0);
            juce::Random rng (7);
            // "sss": 400 ms di soffio chiaro
            sA = (int) (0.10 * sr); sB = (int) (0.50 * sr);
            float hp = 0.0f, prev = 0.0f;
            for (int i = sA; i < sB; ++i)
            {
                const float w = rng.nextFloat() * 2.0f - 1.0f;
                hp = 0.85f * (hp + w - prev); prev = w;                      // passa-alto: una "s"
                const double x = (double) (i - sA) / sr, env = juce::jmin (1.0, x / 0.03) * juce::jmin (1.0, ((double) (sB - i) / sr) / 0.03);
                d[i] = (float) (0.16 * env) * hp;
            }
            // silenzio, poi lo scoppio di una "t" (6 ms) e subito la vocale
            burstAt = (int) (0.70 * sr);
            for (int i = 0; i < (int) (0.006 * sr); ++i) d[burstAt + i] = 0.5f * (rng.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-(double) i / (0.002 * sr));
            vowelA = burstAt + (int) (0.025 * sr); vowelB = vowelA + (int) (0.60 * sr);
            const double hz = 150.0; double phase = 0.0;
            const int K = (int) (3500.0 / hz);
            float bh = 0.0f, bp = 0.0f;
            for (int i = vowelA; i < vowelB; ++i)
            {
                const double x = (double) (i - vowelA) / sr, env = juce::jmin (1.0, x / 0.015) * juce::jmin (1.0, ((double) (vowelB - i) / sr) / 0.05);
                double v = 0.0, sum = 0.0;
                for (int k = 1; k <= K; ++k)
                {
                    const double f = k * hz, w = (0.3 + std::exp (-std::pow ((f - 700.0) / 250.0, 2.0)) + 0.7 * std::exp (-std::pow ((f - 1200.0) / 300.0, 2.0))) / (double) k;
                    v += w * std::cos ((double) k * phase); sum += w;
                }
                const float w = rng.nextFloat() * 2.0f - 1.0f;
                bh = 0.6f * (bh + w - bp); bp = w;                           // il soffio dentro la voce: mai uguale da un periodo all'altro
                d[i] = (float) (env * (0.55 * v / sum + 0.035 * (double) bh));
                phase += juce::MathConstants<double>::twoPi * hz / sr;
            }
            Word w1; w1.start = 0; w1.anchor = sA; w1.end = (int) (0.60 * sr); w1.text = "sss"; t->words.push_back (w1);
            Word w2; w2.start = (int) (0.60 * sr); w2.anchor = vowelA; w2.end = n; w2.text = "taa"; w2.sentenceEnd = true; t->words.push_back (w2);
            t->name = "voce difficile"; t->id = "hard0001";
            t->buildPhrases();
            ensureSing (*t);
            return t;
        };
        int sA = 0, sB = 0, burstAt = 0, vowelA = 0, vowelB = 0;
        auto hard = makeHard (sA, sB, burstAt, vowelA, vowelB);

        // le misure
        // a) il soffio dentro la vocale: in una voce vera non è mai uguale da un periodo all'altro. Si guarda solo la
        //    parte alta del suono (dove sta il soffio) e si misura quanto un periodo somiglia a quello dopo:
        //    vicino a zero = soffio vero; vicino a uno = lo stesso soffio ripetuto, cioè una nota in più (metallo, robot)
        auto samePeriods = [&] (const juce::AudioBuffer<float>& b, double from, double to)
        {
            const float* x = b.getReadPointer (0);
            const int P = 320;                                               // 150 Hz a 48 kHz
            const int a = juce::jmax (4, (int) (from * sr)), e = juce::jmin (b.getNumSamples(), (int) (to * sr));
            if (e - a < 4 * P) return 1.0;
            std::vector<double> hi ((size_t) (e - a));
            for (int i = a; i < e; ++i) hi[(size_t) (i - a)] = (double) x[i] - 3.0 * x[i - 1] + 3.0 * x[i - 2] - (double) x[i - 3];      // tre differenze: restano gli acuti
            double sum = 0.0; int all = 0;
            for (int i = 0; i + 2 * P < (int) hi.size(); i += 97)
            {
                double ab = 0, aa = 0, bb = 0;
                for (int k = 0; k < P; ++k) { const double u = hi[(size_t) (i + k)], w = hi[(size_t) (i + P + k)]; ab += u * w; aa += u * u; bb += w * w; }
                if (aa < 1.0e-12 || bb < 1.0e-12) continue;
                sum += ab / std::sqrt (aa * bb); ++all;
            }
            return all > 0 ? sum / all : 1.0;
        };
        // b) il ronzio dentro un soffio: quanto balla il volume alla cadenza dei pezzetti (188 volte al secondo)
        auto buzz = [&] (const juce::AudioBuffer<float>& b, double from, double to)
        {
            const float* d = b.getReadPointer (0);
            const int a = (int) (from * sr), e = juce::jmin (b.getNumSamples(), (int) (to * sr));
            // inviluppo: valore assoluto lisciato a 2 ms
            std::vector<double> env ((size_t) juce::jmax (0, e - a));
            double y = 0.0; const double c = 1.0 - std::exp (-1.0 / (0.002 * sr));
            for (int i = a; i < e; ++i) { y += c * ((double) std::abs (d[i]) - y); env[(size_t) (i - a)] = y; }
            double mean = 0.0; for (auto v : env) mean += v; mean /= juce::jmax ((size_t) 1, env.size());
            double worst = 0.0;
            for (double hz = 170.0; hz <= 205.0; hz += 2.5)
            {
                double re = 0, im = 0;
                for (size_t i = 0; i < env.size(); ++i)
                {
                    const double win = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (double) i / (double) juce::jmax ((size_t) 1, env.size() - 1));
                    const double ph = juce::MathConstants<double>::twoPi * hz * (double) i / sr;
                    re += win * (env[i] - mean) * std::cos (ph); im += win * (env[i] - mean) * std::sin (ph);
                }
                worst = juce::jmax (worst, 2.0 * std::sqrt (re * re + im * im) / (0.5 * (double) env.size()));
            }
            return mean > 1.0e-9 ? worst / mean : 0.0;                       // profondità della modulazione (0 = nessuna)
        };
        // c) lo scoppio: per quanti millisecondi il suono resta forte attorno alla "t"
        auto burstMs = [&] (const juce::AudioBuffer<float>& b, double around, double span)
        {
            const float* d = b.getReadPointer (0);
            const int a = juce::jmax (0, (int) ((around - span) * sr)), e = juce::jmin (b.getNumSamples(), (int) ((around + span) * sr));
            int first = -1, last = -1;
            for (int i = a; i < e; ++i) if (std::abs (d[i]) > 0.12f) { if (first < 0) first = i; last = i; }
            return first < 0 ? 0.0 : (double) (last - first) / sr * 1000.0;
        };

        PlaySettings ps; ps.mode = modeOneShot; ps.human = 0.0f;
        auto nat = runEngine (*hard, ps, 120.0, 2.2, 60);
        auto pv = ps; pv.speed = 0.5f;
        Engine::plainStretch = true;
        auto plain = runEngine (*hard, pv, 120.0, 4.2, 60);
        Engine::plainStretch = false;
        auto good = runEngine (*hard, pv, 120.0, 4.2, 60);

        // dove sono finite le cose nell'uscita: la vocale comincia al suo attacco
        auto vowelOn = [&] (const juce::AudioBuffer<float>& b) { auto on = onsetsOf (b, sr, 0.2f); return on.empty() ? 0.0 : on.back(); };
        const double vNat = vowelOn (nat), vPlain = vowelOn (plain), vGood = vowelOn (good);
        const double sameNat = samePeriods (nat, vNat + 0.08, vNat + 0.50), samePlain = samePeriods (plain, vPlain + 0.12, vPlain + 1.0), sameGood = samePeriods (good, vGood + 0.12, vGood + 1.0);
        std::cout << "  il soffio dentro la vocale, quanto si ripete da un periodo all'altro (0 = mai, 1 = identico): al naturale " << juce::String (sameNat, 2)
                  << ", stretch semplice " << juce::String (samePlain, 2) << ", stretch vero " << juce::String (sameGood, 2) << std::endl;
        check (samePlain > sameNat + 0.25, "(lo stretch semplice ripete davvero il soffio da un periodo all'altro: è il difetto che si vuole togliere)");
        check (sameGood < sameNat + 0.10 && sameGood < samePlain - 0.2, "stretch al 50%: il soffio dentro la vocale non si ripete (niente suono da robot, niente metallo)");

        const double bzNat = buzz (nat, 0.16, 0.44), bzPlain = buzz (plain, 0.30, 0.95), bzGood = buzz (good, 0.30, 0.80);
        std::cout << "  dentro la \"s\", il volume balla alla cadenza dei pezzetti: al naturale " << juce::String (bzNat * 100.0, 1) << "%, stretch semplice "
                  << juce::String (bzPlain * 100.0, 1) << "%, stretch vero " << juce::String (bzGood * 100.0, 1) << "%" << std::endl;
        check (bzPlain > 2.0 * bzNat, "(lo stretch semplice mette davvero un ronzio dentro la \"s\")");
        check (bzGood < 1.6 * bzNat + 0.01 && bzGood < 0.5 * bzPlain, "stretch al 50%: dentro una \"s\" allungata non c'è ronzio (il suono metallico)");

        // il livello del soffio resta quello (la finestra a potenza costante non lo abbassa né lo alza)
        {
            const double lvNat = std::sqrt ((double) nat.getRMSLevel (0, (int) (0.18 * sr), (int) (0.24 * sr)));
            const double lvGood = std::sqrt ((double) good.getRMSLevel (0, (int) (0.32 * sr), (int) (0.40 * sr)));
            juce::ignoreUnused (lvNat, lvGood);
            const double a = nat.getRMSLevel (0, (int) (0.18 * sr), (int) (0.24 * sr)), b = good.getRMSLevel (0, (int) (0.32 * sr), (int) (0.40 * sr));
            std::cout << "  livello della \"s\": al naturale " << juce::String (juce::Decibels::gainToDecibels (a), 1) << " dB, allungata " << juce::String (juce::Decibels::gainToDecibels (b), 1) << " dB" << std::endl;
            check (std::abs (juce::Decibels::gainToDecibels (b) - juce::Decibels::gainToDecibels (a)) < 1.5, "stretch: una \"s\" allungata resta forte uguale (entro 1.5 dB)");
        }

        const double bNat = burstMs (nat, vNat - 0.025, 0.03), bPlain = burstMs (plain, vPlain - 0.05, 0.06), bGood = burstMs (good, vGood - 0.025, 0.03);
        std::cout << "  lo scoppio della \"t\" dura " << juce::String (bNat, 1) << " ms al naturale, " << juce::String (bPlain, 1) << " ms con lo stretch semplice, "
                  << juce::String (bGood, 1) << " ms con quello vero; la vocale attacca " << juce::String ((vGood - (double) burstAt / sr * 2.0) * 1000.0, 0) << " ms dopo dove starebbe se tutto fosse stirato uguale" << std::endl;
        check (bGood < bNat + 2.5 && bGood > 0.5 * bNat, "stretch al 50%: lo scoppio di una \"t\" resta uno scoppio, lungo com'era");

        // d) le classi: il colpo è stato riconosciuto, la vocale è quasi tutta "ferma", la "s" è soffio
        {
            const auto& M = hard->pitch->marks;
            int hitsNearBurst = 0, steadyV = 0, allV = 0, noiseS = 0, allS = 0;
            for (auto& m : M)
            {
                if (m.pos >= burstAt - 300 && m.pos < burstAt + 600 && m.cls == clsHit) ++hitsNearBurst;
                if (m.pos > vowelA + 2400 && m.pos < vowelB - 3600) { ++allV; if (m.voiced && m.e >= 200) ++steadyV; }
                if (m.pos > sA + 2400 && m.pos < sB - 2400) { ++allS; if (m.cls == clsNoise) ++noiseS; }
            }
            check (hitsNearBurst >= 1, "analisi: lo scoppio della \"t\" è riconosciuto come un colpo (non si allunga)");
            check (allV > 0 && steadyV > allV * 9 / 10, "analisi: il corpo della vocale è riconosciuto come voce ferma (è lì che va il tempo in più)");
            check (allS > 0 && noiseS > allS * 9 / 10, "analisi: la \"s\" è riconosciuta come soffio");
            // il piano: i punti elastici bastano, e la durata torna giusta
            float amount = 0, uni = 0;
            hard->pitch->stretchPlan (hard->words[1].start, hard->words[1].end, 2.0, amount, uni);
            check (amount > 1.0f && amount < 7.0f && uni == 0.0f, "piano dello stretch: a metà velocità il tempo in più se lo prendono i punti elastici (le consonanti restano com'erano)");
            hard->pitch->stretchPlan (hard->words[1].start, hard->words[1].end, 1.0, amount, uni);
            check (amount == 0.0f && uni == 0.0f, "piano dello stretch: al 100% non si tocca niente");
        }

        // e) una voce vera (LJ Speech, dominio pubblico): durata, nota, periodi ripetuti
        {
            juce::MemoryBlock mb; juce::File (__FILE__).getSiblingFile ("voce_vera.wav").loadFileAsData (mb);
            juce::String err;
            auto real = buildTake (mb, "wav", nullptr, "in being comparatively modern.", err);
            check (real != nullptr && real->words.size() >= 3, "voce vera: il file di prova si carica (" + err + ")");
            if (real != nullptr)
            {
                ensureSing (*real);
                // periodi uguali misurati con i segni veri dell'uscita
                double lowMidi = 0.0, highMidi = 0.0;                         // la nota più bassa e la più alta (5% e 95%) dell'ultima misura
                auto sameReal = [&] (const juce::AudioBuffer<float>& b, double& medianMidi, double& voicedSec)
                {
                    juce::AudioBuffer<float> mono (1, b.getNumSamples()); mono.copyFrom (0, 0, b, 0, 0, b.getNumSamples());
                    auto pm = analysePitch (mono, sr, 60.0, 500.0);
                    const float* d = mono.getReadPointer (0);
                    int same = 0, all = 0; std::vector<float> notes; voicedSec = 0.0;
                    for (size_t k = 0; k + 2 < pm->marks.size(); ++k)
                    {
                        const auto& m0 = pm->marks[k]; const auto& m1 = pm->marks[k + 1];
                        if (! (m0.voiced && m1.voiced && pm->marks[k + 2].voiced)) continue;
                        const int P = m1.pos - m0.pos;
                        if (P < 60 || P > 800 || m1.pos + P >= b.getNumSamples()) continue;
                        double best = -1.0;
                        for (int sh = -3; sh <= 3; ++sh)
                        {
                            double ab = 0, aa = 0, bb = 0;
                            for (int i = 0; i < P; ++i) { const double u = d[m0.pos + i], w = d[m1.pos + sh + i]; ab += u * w; aa += u * u; bb += w * w; }
                            if (aa > 1.0e-7 && bb > 1.0e-7) best = juce::jmax (best, ab / std::sqrt (aa * bb));
                        }
                        if (best < 0.0) continue;
                        ++all; if (best > 0.999) ++same;
                        notes.push_back (scale::midiOf ((float) (sr / P))); voicedSec += (double) P / sr;
                    }
                    std::sort (notes.begin(), notes.end());
                    medianMidi = notes.empty() ? 0.0 : (double) notes[notes.size() / 2];
                    lowMidi = notes.empty() ? 0.0 : (double) notes[notes.size() / 20];
                    highMidi = notes.empty() ? 0.0 : (double) notes[notes.size() - 1 - notes.size() / 20];
                    return all > 0 ? (double) same / all : 1.0;
                };
                PlaySettings pr; pr.mode = modeOneShot; pr.human = 0.0f;
                auto n0 = runEngine (*real, pr, 120.0, real->seconds() + 0.5, 60);
                auto ps6 = pr; ps6.speed = 0.6f;
                Engine::plainStretch = true;
                auto p6 = runEngine (*real, ps6, 120.0, real->seconds() / 0.6 + 0.6, 60);
                Engine::plainStretch = false;
                auto g6 = runEngine (*real, ps6, 120.0, real->seconds() / 0.6 + 0.6, 60);
                auto ps15 = pr; ps15.speed = 1.5f;
                auto g15 = runEngine (*real, ps15, 120.0, real->seconds() / 1.5 + 0.6, 60);
                double mN = 0, mP = 0, mG = 0, mF = 0, vN = 0, vP = 0, vG = 0, vF = 0;
                const double sN = sameReal (n0, mN, vN);   const double loN = lowMidi, hiN = highMidi;
                const double sP = sameReal (p6, mP, vP);
                const double sG = sameReal (g6, mG, vG);   const double loG = lowMidi, hiG = highMidi;
                const double sF = sameReal (g15, mF, vF);  const double loF = lowMidi, hiF = highMidi;
                juce::ignoreUnused (sF);
                const double endN = lastLoud (n0, sr, 0.01f), endG = lastLoud (g6, sr, 0.01f), endF = lastLoud (g15, sr, 0.01f);
                std::cout << "  voce vera al 60%: dura " << juce::String (endG, 3) << " s (naturale " << juce::String (endN, 3) << " s, attesa " << juce::String (endN / 0.6, 3)
                          << " s); periodi identici: naturale " << juce::String (sN * 100.0, 1)
                          << "%, stretch semplice " << juce::String (sP * 100.0, 1) << "%, stretch vero " << juce::String (sG * 100.0, 1) << "%" << std::endl;
                std::cout << "  voce vera al 150%: dura " << juce::String (endF, 3) << " s (attesa " << juce::String (endN / 1.5, 3) << " s)" << std::endl;
                std::cout << "  voce vera, le note fra cui si muove (la più bassa e la più alta, in semitoni): naturale " << juce::String (loN, 2) << " - " << juce::String (hiN, 2)
                          << ", al 60% " << juce::String (loG, 2) << " - " << juce::String (hiG, 2) << ", al 150% " << juce::String (loF, 2) << " - " << juce::String (hiF, 2) << std::endl;
                check (std::abs (endG / (endN / 0.6) - 1.0) < 0.03 && std::abs (endF / (endN / 1.5) - 1.0) < 0.04, "voce vera: al 60% e al 150% dura quanto deve (entro il 3-4%)");
                // (lo stretch dà più o meno tempo alle vocali che al resto, quindi la nota "di mezzo" si sposta per forza:
                //  conta che la voce non esca dalle note fra cui si muoveva, e che quella di mezzo resti lì dentro)
                check (loG > loN - 0.6 && hiG < hiN + 0.6 && loF > loN - 0.6 && hiF < hiN + 0.6 && mG > loN && mG < hiN && mF > loN && mF < hiN,
                       "voce vera: la voce resta fra le note di prima (non sale e non scende)");
                // con lo stretch semplice (tutto stirato uguale) i punti si corrispondono uno a uno: lì la nota si può confrontare istante per istante
                {
                    PitchRead a (n0, sr), b (p6, sr);
                    std::vector<float> dv;
                    for (double tt = 0.05; tt < endN - 0.05; tt += 0.02)
                    {
                        const float x = a.midi (tt - 0.01, tt + 0.01), y = b.midi (tt / 0.6 - 0.015, tt / 0.6 + 0.015);
                        if (x > 0.0f && y > 0.0f) dv.push_back (std::abs (x - y));
                    }
                    std::sort (dv.begin(), dv.end());
                    const float med = dv.empty() ? 9.0f : dv[dv.size() / 2];
                    std::cout << "  voce vera, la nota istante per istante (stesso motore, tutto stirato uguale): differenza di mezzo " << juce::String (med * 100.0f, 0) << " cent su " << (int) dv.size() << " punti" << std::endl;
                    check (dv.size() > 20 && med < 0.25f, "voce vera: istante per istante la nota è quella dell'originale (entro 25 cent)");
                }
                juce::ignoreUnused (mP);
                check (sG < 0.5 * sP && sG < sN + 0.03, "voce vera al 60%: i periodi ripetuti uguali sono meno della metà dello stretch semplice, e non più che al naturale");
                // la voce si allunga dove c'è voce: le consonanti non si prendono il tempo in più
                check (vG / juce::jmax (0.01, vN) > 1.0 / 0.6, "voce vera al 60%: il tempo in più va alle vocali (la voce cresce più del resto)");
            }
        }
    }

    std::cout << "\n== CARATTERE (EFFETTI) ==" << std::endl;
    {
        const double sr = 48000.0; const int block = 256;
        auto take = makeTake (10);
        int n; auto* tab = characterTable (n);
        bool allFinite = true, allBounded = true, allDecay = true;
        for (int ci = 0; ci < n; ++ci)
        {
            const auto& c = tab[ci];
            FxParams p; p.loCut = c.loCut; p.hiCut = c.hiCut; p.grit = c.grit; p.drive = c.drive; p.wobble = c.wobble; p.squash = c.squash;
            p.noise = c.noise; p.noiseType = c.noiseType; p.echo = c.echo; p.echoDiv = c.echoDiv; p.echoFb = c.echoFb; p.space = c.space; p.size = c.size; p.bpm = 122.0;
            FxChain fx; fx.prepare (sr, block);
            const int total = (int) (sr * 16.0);
            juce::AudioBuffer<float> buf (2, block);
            double inE = 0, outE = 0; float peak = 0; double tailE = 0; int tailN = 0;
            for (int pos = 0; pos + block <= total; pos += block)
            {
                buf.clear();
                for (int i = 0; i < block; ++i)
                {
                    const int s = pos + i;
                    const float v = s < take->length() ? take->audio.getSample (0, s) : 0.0f;
                    buf.setSample (0, i, v); buf.setSample (1, i, v);
                    if (s < take->length()) inE += (double) v * v;
                }
                fx.process (buf, p);
                for (int i = 0; i < block; ++i)
                {
                    const float v = buf.getSample (0, i);
                    allFinite = allFinite && std::isfinite (v) && std::isfinite (buf.getSample (1, i));
                    peak = juce::jmax (peak, std::abs (v), std::abs (buf.getSample (1, i)));
                    if (pos + i < take->length()) outE += (double) v * v;
                    if (pos > total - (int) sr) { tailE += (double) v * v; ++tailN; }
                }
            }
            const double gainDb = 10.0 * std::log10 ((outE + 1e-12) / (inE + 1e-12));
            const double tailDb = 10.0 * std::log10 (tailE / juce::jmax (1, tailN) + 1e-12);
            std::cout << "  " << juce::String (c.name).paddedRight (' ', 18) << " volume " << juce::String (gainDb, 1).paddedLeft (' ', 6)
                      << " dB   picco " << juce::String (peak, 2) << "   coda dopo 15 s " << juce::String (tailDb, 0) << " dB" << std::endl;
            allBounded = allBounded && peak <= 1.0001f && gainDb > -9.0 && gainDb < 7.0;
            allDecay = allDecay && tailDb < -60.0;
        }
        check (allFinite, "tutti i caratteri: nessun valore non valido");
        check (allBounded, "tutti i caratteri: picco sotto 0 dBFS e volume coerente (fra -9 e +7 dB)");
        check (allDecay, "tutti i caratteri: eco, stanza e rumore si spengono da soli");
    }

    //----------------------------------------------------------------------------------
    if (mock)
    {
        std::cout << "\n== ELEVENLABS (FINTO SERVER) ==" << std::endl;
        auto proc = std::make_unique<TalkProcessor>();
        auto& p = *proc;
        p.takesFolder = outDir.getChildFile ("takes").getFullPathName();
        outDir.getChildFile ("takes").deleteRecursively();
        FakePlayHead ph; p.setPlayHead (&ph);
        p.setPlayConfigDetails (0, 2, 48000.0, 256);
        p.prepareToPlay (48000.0, 256);

        p.elevenKey = "good";
        p.refreshAccount(); p.refreshVoices();
        check (waitIdle (p), "chiave valida: lavori finiti");
        check (p.account.ok && p.account.tier == "starter" && p.account.remaining() == 28800, "account letto: piano e crediti");
        check (p.myVoices.size() == 4 && p.voiceA.name == "Deacon", "voci dell'account lette, prima voce scelta da sola");
        std::cout << "  voce A: " << p.voiceA.name << " (" << p.voiceA.desc << ")" << std::endl;

        p.script.word = "freedom"; p.script.style = 0; p.script.mood = 4; p.script.length = 1;
        p.writeScript();
        const auto text = p.script.text;
        std::cout << "  testo:\n" << text << std::endl;
        p.talk();
        check (waitIdle (p), "TALK: lavoro finito");
        check (p.takes.size() == 1 && p.currentTake() != nullptr, "TALK: un take creato e selezionato");
        if (auto t = p.currentTake())
        {
            juce::StringArray toks; toks.addTokens (stripTags (text), " \n", ""); toks.removeEmptyStrings();
            std::cout << "  take: " << juce::String (t->seconds(), 2) << " s, " << t->words.size() << " parole (testo: " << toks.size() << "), "
                      << t->phrases.size() << " frasi, file " << t->file.getFileName() << std::endl;
            check (t->wordsFromAlignment && (int) t->words.size() == toks.size(), "parole ricavate dai tempi di ElevenLabs, una per parola del testo");
            check (t->file.existsAsFile() && t->file.withFileExtension ("json").existsAsFile(), "take salvato su disco (WAV + json)");
            // i confini trovati cadono davvero sugli attacchi dell'audio?
            auto on = onsetsOf (t->audio, 48000.0, 0.03f);
            double worst = 0; int matched = 0;
            for (auto& w : t->words)
            {
                double best = 1.0; for (auto o : on) best = juce::jmin (best, std::abs (o - (double) w.start / 48000.0));
                if (best < 0.06) { ++matched; worst = juce::jmax (worst, best); }
            }
            std::cout << "  confini parola: " << matched << " su " << t->words.size() << " agganciati a un attacco, scarto massimo " << juce::String (worst * 1000.0, 1) << " ms" << std::endl;
            check (matched >= (int) t->words.size() - 1 && worst < 0.03, "i tagli delle parole cadono sugli attacchi reali (anche con il ritardo dell'mp3)");
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (t->file));
            check (rd != nullptr && rd->sampleRate == 48000.0 && rd->bitsPerSample == 24, "file del take: WAV 48 kHz / 24 bit");
        }

        // dialogo a due voci
        p.script.text = "A: [low] What do you call this?\nB: Freedom\nA: Where did you get it?\nB: It was in the room when I came in.";
        p.voiceB = p.myVoices[1];
        p.talk(); waitIdle (p);
        check (p.takes.size() == 2 && p.takes.getLast()->words.size() == 20, "dialogo A/B: take creato con " + juce::String ((int) p.takes.getLast()->words.size()) + " parole");

        if (p.takes.size() == 2)
        {
            // le battute arrivano attaccate ("...FreedomWhere...") e con pause non dichiarate fra le voci: i tagli devono reggere
            auto t = p.takes.getLast();
            juce::String got; for (auto& w : t->words) got << w.text << " ";
            check (got.contains ("Freedom Where did"), "dialogo: le battute senza punto finale non si incollano (" + got.trim() + ")");
            auto on = onsetsOf (t->audio, 48000.0, 0.03f);
            double worst = 0; int matched = 0;
            for (auto& w : t->words)
            {
                double best = 1.0; for (auto o : on) best = juce::jmin (best, std::abs (o - (double) w.start / 48000.0));
                if (best < 0.06) { ++matched; worst = juce::jmax (worst, best); }
            }
            std::cout << "  dialogo, confini parola: " << matched << " su " << t->words.size() << ", scarto massimo " << juce::String (worst * 1000.0, 1) << " ms" << std::endl;
            check (matched >= (int) t->words.size() - 1 && worst < 0.03, "dialogo: i tagli cadono sugli attacchi anche con le pause non dichiarate fra le voci");
        }
        check (p.takes.getLast()->voiceName.contains ("Odessa"), "dialogo: usate tutte e due le voci");

        // voce senza tempi → ripiego sulla strada semplice, parole stimate
        p.script.text = "One word. One room. One sound.";
        p.voiceA = p.myVoices[2];
        p.talk(); waitIdle (p);
        check (p.takes.size() == 3 && ! p.takes.getLast()->wordsFromAlignment && p.takes.getLast()->words.size() == 6,
               "senza tempi da ElevenLabs: take creato lo stesso, 6 parole stimate dall'audio");

        // piano senza v4 → v3
        p.voiceA = p.myVoices[3];
        p.talk(); waitIdle (p);
        check (p.takes.size() == 4 && p.takes.getLast()->model == "eleven_v3", "v4 non disponibile: passa da solo a v3");

        // voce della libreria: va aggiunta all'account al primo uso
        p.searchLibrary ("reverend", "", "", "en", 0); waitIdle (p);
        check (p.libraryResults.size() == 1 && p.libraryResults[0].shared, "ricerca nella libreria voci");
        {
            // tipo di voce con poche voci precise: la ricerca più larga aggiunge le altre, senza doppioni
            auto first = p.libraryResults;
            p.searchLibrary ("reverend", "", "", "en", 0, "radio"); waitIdle (p);
            check (p.libraryResults.size() == 2 && p.libraryResults[0].id == first[0].id, "tipo di voce: la ricerca di riserva completa l'elenco");
            p.searchLibrary ("reverend", "", "", "en", 0); waitIdle (p);
        }
        if (! p.libraryResults.empty())
        {
            p.voiceA = p.libraryResults[0];
            p.talk(); waitIdle (p);
            check (p.takes.size() == 5 && p.voiceA.id == "added_lib_reverend" && ! p.voiceA.shared, "voce di libreria aggiunta all'account e usata");
        }

        // più take in un colpo
        p.script.takesPerGo = 3; p.voiceA = p.myVoices[0];
        p.talk(); waitIdle (p);
        check (p.takes.size() == 8, "3 take per volta");
        p.script.takesPerGo = 1;

        // crediti finiti
        ttm::VoiceInfo q; q.id = "v_quota"; q.name = "Quota";
        p.voiceA = q; p.talk(); waitIdle (p);
        std::cout << "  messaggio: " << p.getStatus() << std::endl;
        check (p.statusIsError() && p.getStatus().containsIgnoreCase ("credits") && p.takes.size() == 8, "crediti insufficienti: messaggio chiaro, nessun take");

        // chiave sbagliata
        p.elevenKey = "bad"; p.voiceA = p.myVoices[0];
        p.refreshAccount(); waitIdle (p);
        check (! p.account.ok && p.account.error.containsIgnoreCase ("Invalid API key"), "chiave sbagliata: account segnala l'errore");
        p.talk(); waitIdle (p);
        std::cout << "  messaggio: " << p.getStatus() << std::endl;
        check (p.statusIsError() && p.getStatus().containsIgnoreCase ("key"), "chiave sbagliata: TALK lo dice chiaramente");

        // piano Creator: mp3 a 192
        p.elevenKey = "creator"; p.refreshAccount(); waitIdle (p);
        p.talk(); waitIdle (p);
        check (p.takes.size() == 9 && p.getLog().joinIntoString ("\n").contains ("mp3_44100_192"), "piano Creator: chiede l'audio a 192 kbps");

        // scrittore AI
        p.aiKey = "ai-good"; p.script.useAi = true; p.script.word = "concrete";
        p.writeScript(); waitIdle (p);
        std::cout << "  testo AI ripulito:\n" << p.script.text << std::endl;
        check (p.script.text.contains ("concrete") && ! p.script.text.contains ("*") && ! p.script.text.contains ("!") && ! p.script.text.contains ("\""),
               "scrittore AI: testo ricevuto e ripulito");
        check (p.report().contains ("FIRST DRAFT (no style") && p.report().contains ("concrete"),
               "COPY LOG: anche senza uno stile e senza seconda passata, nel rapporto c'è la stesura di Claude");
        check (p.getLog().joinIntoString ("\n").contains ("blocks thinking+text") && p.getLog().joinIntoString ("\n").contains ("stop end_turn"),
               "scrittore AI: il modello pensa prima di scrivere e il testo arriva lo stesso (il difetto della 0.4.0)");
        p.aiKey = "ai-noeffort"; p.writeScript(); waitIdle (p);
        check (! p.statusIsError() && p.script.text.contains ("concrete") && p.getLog().joinIntoString ("\n").contains ("trying again without"),
               "scrittore AI: un modello che non conosce 'effort' viene richiamato senza, e scrive");
        p.aiKey = "ai-deep"; p.writeScript(); waitIdle (p);
        check (! p.statusIsError() && p.script.text.contains ("concrete") && p.getLog().joinIntoString ("\n").contains ("trying again with more"),
               "scrittore AI: se il pensiero consuma tutto lo spazio, riprova con più spazio e scrive");
        const auto beforeBad = p.script.text;
        p.aiKey = "bad"; p.writeScript(); waitIdle (p);
        check (beforeBad.isNotEmpty() && p.script.text == beforeBad && p.statusIsError() && p.getStatus().contains ("nothing was written"),
               "scrittore AI non disponibile: non scrive nessuno e il testo resta com'era (dalla 0.6.4 lo scrittore interno non scrive al posto di Claude)");
        check (p.getStatus().contains ("not accepted"), "chiave AI sbagliata: il messaggio dice che la chiave non è stata accettata");
        check (p.report().contains ("Claude did not answer") && p.report().contains ("nothing was written") && ! p.report().contains ("FIRST DRAFT"),
               "COPY LOG: se Claude non risponde, il rapporto dice che niente è stato scritto");
        p.aiKey = "ai-nocredit"; p.writeScript(); waitIdle (p);
        check (p.statusIsError() && p.getStatus().contains ("No credit left"), "credito AI finito: il messaggio lo dice e dice dove ricaricare");
        p.aiKey = "ai-org"; p.writeScript(); waitIdle (p);
        check (p.statusIsError() && p.getStatus().contains ("one workspace"), "chiave AI valida in più workspace: il messaggio dice come crearne una giusta");
        p.aiKey = "ai-good"; p.aiModel = "no-such-model"; p.writeScript(); waitIdle (p);
        check (p.statusIsError() && p.getStatus().contains ("model name"), "nome del modello sbagliato: il messaggio dice di svuotare il campo");
        p.aiModel = "claude-sonnet-5-5";

        // il pezzo raccontato: Claude scrive per quel pezzo
        p.script.brief = "deep house notturna: si torna a casa all'alba, strade bagnate";
        p.writeScript(); waitIdle (p);
        {
            const auto log = juce::URL ("http://127.0.0.1:8765/log").readEntireTextStream();
            check (p.script.text.contains ("first tram") && p.getStatus().contains ("for your track"), "TRACK: con il pezzo raccontato Claude scrive per quel pezzo");
            check (log.contains ("strade bagnate") && log.contains ("Tempo of the track"), "TRACK: il racconto e il tempo del progetto arrivano a Claude");
            check (! log.contains ("THE VOICE WILL SING"), "senza SING acceso il testo viene chiesto per essere detto, non cantato");
        }
        p.script.brief = {};
        {
            // FLOW con una metrica fissa + METER: a Claude arrivano i colpi forti e deboli, battuta per battuta
            p.setParam (id::mode, (float) modeFlow); p.setParam (id::pattern, (float) patternNames().indexOf ("TRESILLO")); p.script.meter = true;
            check (p.patternShape().joinIntoString (" | ") == "S w w S w w" && p.meterHint() == "6", "metrica TRESILLO: sei colpi per battuta, forti il primo e il quarto");
            p.writeScript(); waitIdle (p);
            const auto log = juce::URL ("http://127.0.0.1:8765/log").readEntireTextStream();
            check (log.contains ("THE METRE of this track (pattern TRESILLO)") && log.contains ("bar 1: S w w S w w"), "METER con l'AI: la metrica scelta in FLOW arriva a Claude con i colpi forti e deboli");
            p.setParam (id::pattern, (float) patternNames().indexOf ("PREACHER"));
            check (p.meterHint() == "5 / 3", "metrica su due battute (PREACHER): una riga da cinque sillabe e una da tre");
            p.script.meter = false;
            check (Writer::aiSystemPrompt (0).contains ("WHAT SOUNDS CHEESY") && Writer::aiSystemPrompt (5).contains ("Dub techno"), "le regole di stile per genere arrivano a Claude in tutte le lingue");
        }

        // METER + melodia + AI: il testo è chiesto per essere cantato, e le righe fuori metrica tornano indietro una volta
        {
            Melody::Ptr m = new Melody();
            const int per[4] = { 8, 6, 8, 5 };
            double beat = 0.0;
            for (int ph = 0; ph < 4; ++ph)
            {
                for (int i = 0; i < per[ph]; ++i) { m->notes.push_back ({ beat, i + 1 == per[ph] ? 1.0 : 0.5, 57 + (i % 3), i == 0 }); beat += i + 1 == per[ph] ? 1.0 : 0.5; }
                beat = std::ceil (beat / 4.0) * 4.0;
            }
            m->lengthBeats = beat;
            p.melody = m; p.setParam (id::melodyOn, 1.0f); p.script.meter = true; p.script.word = "night";
            check (p.meterHint() == "8 / 6 / 8 / 5", "METER sulla melodia: sillabe volute 8 / 6 / 8 / 5");
            p.writeScript(); waitIdle (p);
            const auto log = juce::URL ("http://127.0.0.1:8765/log").readEntireTextStream();
            std::cout << "  " << p.getStatus() << "\n    " << p.script.text.replace ("\n", "\n    ") << std::endl;
            WriterRequest rq; rq.meter = { 8, 6, 8, 5 };
            check (Writer::meterMisses (p.script.text, rq).empty() && p.getStatus().contains ("1 line corrected"),
                   "METER con l'AI: la riga con una sillaba di troppo è tornata a Claude ed è stata corretta");
            check (log.contains ("THE VOICE WILL SING") && log.contains ("phrase 1: s s s s s s s L") && log.contains ("needs exactly 6"),
                   "METER con l'AI: a Claude arrivano le regole per il canto, la forma della melodia e le righe da correggere");
            check (p.getLog().joinIntoString ("\n").contains ("effort medium"), "METER con l'AI: più ragionamento quando ci sono le sillabe da contare");
            p.melody = nullptr; p.setParam (id::melodyOn, 0.0f); p.script.meter = false; p.rebuildScore();
        }
        p.script.useAi = false;

        {
            // voce B accesa (interruttore) con un testo normale: le righe si alternano fra A e B
            const auto before = p.takes.size();
            p.script.text = "[low] One word.\nOne room.\nOne sound."; p.script.duo = true;
            p.talk(); waitIdle (p);
            auto tk = p.takes.getLast();
            check (p.takes.size() == before + 1 && tk != nullptr && tk->voiceName.contains ("+"), "voce B ON senza A:/B: le righe si alternano fra le due voci (" + (tk != nullptr ? tk->voiceName : juce::String()) + ")");
            p.script.duo = false;
            p.talk(); waitIdle (p);
            tk = p.takes.getLast();
            check (tk != nullptr && ! tk->voiceName.contains ("+"), "voce B OFF: parla solo la A");

            // i tagli spostati a mano, salvati, e ripristinati
            p.selectTake (p.takes.size() - 1);
            tk = p.currentTake();
            const int s1 = tk->words[1].start, e0 = tk->words[0].end;
            const int moved = p.moveCut (1, false, s1 - 2400);
            const bool joined = std::abs (e0 - s1) < 480;
            p.saveTakeMap();
            auto back = TakeStore::load (tk->file);
            check (moved == s1 - 2400 && tk->words[1].start == moved && (! joined || tk->words[0].end == moved) && back != nullptr && back->words[1].start == moved && ! back->autoWords.empty(),
                   "taglio spostato a mano (50 ms prima): la parola prima si accorcia, e il take riaperto lo ricorda");
            p.restoreCuts();
            check (tk->words[1].start == s1 && tk->autoWords.empty(), "RESTORE: tornano i tagli automatici");
            const int clamped = p.moveCut (1, false, -100000);
            check (clamped > tk->words[0].start, "un taglio non può scavalcare la parola prima");
            p.restoreCuts();
        }

        // anteprima di una voce
        p.previewVoice (p.myVoices[0]); waitIdle (p);
        { juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; float pk = 0; for (int i = 0; i < 100; ++i) { p.processBlock (b, m); pk = juce::jmax (pk, b.getMagnitude (0, 0, 256)); }
          check (pk > 0.02f, "anteprima della voce: si sente (picco " + juce::String (pk, 2) + ")"); p.stopPreview(); }

        // riproduzione dal plugin intero + trascinamento
        p.selectTake (0);
        p.setParam (id::mode, (float) modeFlow); p.setParam (id::pattern, (float) patternNames().indexOf ("STRAIGHT 8"));
        {
            juce::AudioBuffer<float> all (2, 48000 * 3); all.clear();
            juce::AudioBuffer<float> b (2, 256);
            for (int pos = 0; pos + 256 <= all.getNumSamples(); pos += 256)
            {
                juce::MidiBuffer m; if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
                ph.ppq = (double) pos / 48000.0 * 2.0;
                p.processBlock (b, m);
                all.copyFrom (0, pos, b, 0, 0, 256); all.copyFrom (1, pos, b, 1, 0, 256);
            }
            bool finite = true; float pk = 0;
            for (int i = 0; i < all.getNumSamples(); ++i) { finite = finite && std::isfinite (all.getSample (0, i)); pk = juce::jmax (pk, std::abs (all.getSample (0, i))); }
            check (finite && pk > 0.05f && pk <= 1.0f, "plugin intero in FLOW con carattere TAPE: suona (picco " + juce::String (pk, 2) + ")");
            juce::String err; TakeStore::writeWav (outDir.getChildFile ("flow_demo.wav"), all, 48000.0, err);
        }
        {
            juce::String err;
            auto f = p.makeDragFile (err);
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
            const bool ok = rd != nullptr && rd->numChannels == 2 && rd->sampleRate == 48000.0 && rd->bitsPerSample == 24;
            const double bars = rd != nullptr ? (double) rd->lengthInSamples / (4.0 * 60.0 / 120.0 * 48000.0) : 0.0;
            std::cout << "  file da trascinare (flow): " << f.getFileName() << "  " << juce::String (bars, 3) << " battute" << std::endl;
            check (ok && std::abs (bars - std::round (bars)) < 0.001, "trascinamento FLOW: WAV stereo 48k/24, battute intere");
            p.setParam (id::mode, (float) modeOneShot); p.dragWet = false;
            auto f2 = p.makeDragFile (err);
            check (f2 == p.currentTake()->file, "trascinamento del take senza carattere: il file originale");
            p.dragWet = true;
            auto f3 = p.makeDragFile (err);
            check (f3.existsAsFile() && f3 != f2 && f3.getFileName().contains ("TAPE"), "trascinamento del take con carattere: file stampato a parte");
        }

        // SING dal plugin intero: melodia canticchiata da un file, adattamenti, metrica, cantilena
        {
            std::cout << "\n== SING DAL PLUGIN INTERO ==" << std::endl;
            const std::vector<MelNote> hn = { { 0, 0.5, 50 }, { 0.5, 0.5, 52 }, { 1, 1, 53 }, { 2, 0.5, 57 }, { 2.5, 0.5, 55 }, { 3, 1, 53 }, { 4, 1, 52 }, { 5, 2, 50 } };
            auto hum = makeHum (hn, 120.0);
            auto hf = outDir.getChildFile ("canticchiata.wav"); hf.deleteFile();
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::AudioFormatWriter> wr (wav.createWriterFor (new juce::FileOutputStream (hf), 48000.0, 1, 24, {}, 0));
                wr->writeFromAudioSampleBuffer (hum, 0, hum.getNumSamples());
            }
            p.selectTake (0); pump (50);
            p.setParam (id::mode, (float) modeFlow);
            p.importMelody (hf); pump (50);
            const bool got = p.melody != nullptr && p.melody->notes.size() == hn.size();
            bool notesOk = got;
            for (size_t i = 0; notesOk && i < hn.size(); ++i) notesOk = p.melody->notes[i].midi == hn[i].midi && std::abs (p.melody->notes[i].beat - hn[i].beat) < 0.01;
            std::cout << "  " << p.getStatus() << std::endl;
            check (notesOk, "melodia da file: otto note riconosciute, giuste e al posto giusto");
            check (p.getParam (id::melodyOn) > 0.5f && p.scoreEventCount() > 0, "melodia caricata: MELODY si accende e la partitura è pronta");
            juce::StringArray fits;
            for (int f = 0; f < 4; ++f) { p.setFit (f); fits.add (juce::String (p.scoreEventCount())); }
            std::cout << "  scatti della partitura per i quattro adattamenti: " << fits.joinIntoString (" / ") << std::endl;
            check (! fits.contains ("0"), "i quattro adattamenti (FIT) danno tutti una partitura");
            p.setFit (1);
            {
                juce::AudioBuffer<float> all (2, 48000 * 4); all.clear();
                juce::AudioBuffer<float> b (2, 256);
                for (int pos = 0; pos + 256 <= all.getNumSamples(); pos += 256)
                {
                    juce::MidiBuffer m; if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
                    ph.ppq = (double) pos / 48000.0 * 2.0;
                    p.processBlock (b, m);
                    all.copyFrom (0, pos, b, 0, 0, 256); all.copyFrom (1, pos, b, 1, 0, 256);
                }
                bool finite = true; float pk = 0;
                for (int i = 0; i < all.getNumSamples(); ++i) { finite = finite && std::isfinite (all.getSample (0, i)); pk = juce::jmax (pk, std::abs (all.getSample (0, i))); }
                check (finite && pk > 0.05f && pk <= 1.0f, "plugin intero in FLOW con MELODY: canta (picco " + juce::String (pk, 2) + ")");
            }
            // ritocco a mano: una nota in meno, e ritorno
            {
                const int before = (int) p.melody->notes.size();
                p.simplifyMelody();
                const int after = (int) p.melody->notes.size();
                const bool marked = ! p.melody->recognised.empty();
                auto again = Melody::fromJson (p.melody->toJson());
                const bool kept = again != nullptr && (int) again->notes.size() == after && ! again->recognised.empty();
                p.restoreMelody();
                check (after == before - 1 && marked && kept && (int) p.melody->notes.size() == before && p.melody->recognised.empty(),
                       "melodia ritoccata a mano: una nota in meno, si salva così, e si torna a quella riconosciuta");
            }
            // il file da trascinare in Live contiene la voce che canta la melodia
            {
                juce::String err;
                auto f = p.makeDragFile (err);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
                const double bars = rd != nullptr ? (double) rd->lengthInSamples / (4.0 * 60.0 / 120.0 * 48000.0) : 0.0;
                std::cout << "  file da trascinare (melodia): " << f.getFileName() << "  " << juce::String (bars, 3) << " battute" << std::endl;
                check (rd != nullptr && f.getFileName().contains ("FLOW_MELODY") && std::abs (bars - std::round (bars)) < 0.001 && bars >= 2.0, "trascinamento con MELODY: il file porta la melodia cantata, a battute intere");
                const auto first = f;
                p.setParam (id::tune, 1.0f);
                auto f2 = p.makeDragFile (err);
                check (f2 != first && f2.existsAsFile(), "trascinamento: cambiando TUNE si stampa un file nuovo (non quello di prima)");
                p.setParam (id::tune, 0.0f);
            }
            // METER: lo scrittore conta le sillabe sulle frasi della melodia
            const auto targets = p.meterTargets();
            p.script.meter = true; p.script.style = 0; p.script.language = 0; p.script.word = "freedom"; p.script.useAi = false;
            p.writeScript(); pump (50);
            {
                juce::StringArray ls; ls.addLines (p.script.text); int li = 0, exact = 0, lines = 0;
                for (auto& l : ls)
                {
                    if (l.trim().isEmpty()) continue;
                    ++lines; if (countSyllables (l, 0) == targets[(size_t) (li % (int) targets.size())]) ++exact;
                    ++li;
                }
                std::cout << "  METER sulla melodia (sillabe per frase: " << p.meterHint() << "): righe esatte " << exact << " su " << lines << std::endl;
                std::cout << "    " << p.script.text.replace ("\n", "\n    ") << std::endl;
                check (lines > 0 && exact == lines, "METER con melodia: ogni riga ha tante sillabe quante note ha la sua frase");
            }
            // CHANT: al TALK la richiesta di cantilena arriva al servizio delle voci
            p.script.chant = true;
            p.talk(); waitIdle (p);
            const auto log = juce::URL ("http://127.0.0.1:8765/log").readEntireTextStream();
            check (log.contains ("chanting rhythmically"), "CHANT: al TALK il testo parte con la richiesta di lettura a cantilena");
            p.script.chant = false;

            // tutto questo torna col progetto
            p.setFit (2); p.setMelodyRhythm (2);
            juce::MemoryBlock mb; p.getStateInformation (mb);
            auto q = std::make_unique<TalkProcessor>();
            q->setStateInformation (mb.getData(), (int) mb.getSize());
            pump (200);
            bool same = q->melody != nullptr && p.melody != nullptr && q->melody->notes.size() == p.melody->notes.size() && q->fit == 2 && q->melody->rhythm == 2
                        && q->script.meter && q->getParam (id::melodyOn) > 0.5f;
            for (size_t i = 0; same && i < p.melody->notes.size(); ++i) same = q->melody->notes[i].midi == p.melody->notes[i].midi && std::abs (q->melody->notes[i].beat - p.melody->notes[i].beat) < 1.0e-6;
            check (same, "progetto riaperto: melodia, adattamento, ritmo e METER tornano uguali");
            check (q->scoreEventCount() > 0, "progetto riaperto: la partitura è di nuovo pronta");
            p.clearMelody();
            check (p.melody == nullptr && p.getParam (id::melodyOn) < 0.5f && p.scoreEventCount() == 0, "melodia tolta: MELODY si spegne");
            p.script.meter = false; p.setParam (id::mode, (float) modeFlow);
        }

        // salvataggio e riapertura del progetto
        {
            p.script.word = "sweat"; p.script.style = 3; p.selectTake (1);
            juce::MemoryBlock mb; p.getStateInformation (mb);
            auto proc2 = std::make_unique<TalkProcessor>();
            proc2->setStateInformation (mb.getData(), (int) mb.getSize());
            pump (200);
            check (proc2->script.word == "sweat" && proc2->script.style == 3 && proc2->voiceA.name == p.voiceA.name
                   && proc2->takes.size() == p.takes.size() && proc2->selectedTake == 1
                   && proc2->currentTake() != nullptr && proc2->currentTake()->words.size() == p.currentTake()->words.size(),
                   "progetto salvato e riaperto: testo, voce, take e parole tornano uguali");
            check (stateText (mb).contains ("sweat") && ! stateHasValue (mb, p.elevenKey) && p.elevenKey.isNotEmpty() && ! stateText (mb).contains ("xi-api-key"),
                   "la chiave non finisce nel progetto (e nel progetto si riesce a leggere: c'è la parola)");
        }

        // cancellazione di un take
        { const int before = p.takes.size(); p.deleteTake (0); check (p.takes.size() == before - 1 && p.currentTake() != nullptr, "cancellazione di un take"); }

        //==============================================================================
        // 0.5.0 dal plugin intero
        //==============================================================================
        {
            std::cout << "\n== 0.5.0 DAL PLUGIN INTERO: STYLE, UNDO, KEEP MINE, AUTO ==" << std::endl;
            auto fresh = std::make_unique<TalkProcessor>();
            auto& s = *fresh;
            s.takesFolder = outDir.getChildFile ("takes050").getFullPathName();
            outDir.getChildFile ("takes050").deleteRecursively();
            FakePlayHead ph5; ph5.bpm = 120.0; s.setPlayHead (&ph5);
            s.setPlayConfigDetails (0, 2, 48000.0, 256);
            s.prepareToPlay (48000.0, 256);
            { juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m; s.processBlock (b, m); }       // il tempo del progetto arriva al plugin
            s.elevenKey = "good"; s.refreshAccount(); s.refreshVoices(); waitIdle (s);
            const auto names = patternNames();
            auto par = [&s] (const char* pid) { return s.getParam (pid); };
            auto mockLog = [] { return juce::URL ("http://127.0.0.1:8765/log").readEntireTextStream(); };
            auto countOf = [] (const juce::String& hay, const juce::String& needle) { int n = 0, at = 0; while ((at = hay.indexOf (at, needle)) >= 0) { ++n; at += needle.length(); } return n; };

            check (std::abs (par (id::human) - 0.25f) < 1.0e-4f && par (id::feel) == 0.0f && (int) par (id::harmony) == 0 && par (id::dub) < 0.5f,
                   "plugin nuovo: HUMAN al 25%, FEEL a zero, HARMONY e DUB spenti");

            // uno stile scelto a mano imposta i comandi, e UNDO li rimette com'erano
            s.setParam (id::pattern, (float) names.indexOf ("CLAVE")); s.setParam (id::gate, 0.5f); s.script.mood = 7; s.applyCharacter (5);
            const int charBefore = s.characterIndex;
            s.setStyle (styles::first + styles::indexOfCode ("P3"));
            std::cout << "  " << s.getStatus() << std::endl;
            check ((int) par (id::pattern) == names.indexOf ("LAZY FLOW") && (int) par (id::mode) == modeFlow && par (id::tune) > 0.5f && par (id::stretch) > 0.5f
                   && (int) par (id::tuneScale) == scale::names().indexOf ("MINOR PENTA") && std::abs (par (id::tuneLock) - 0.35f) < 0.01f
                   && std::abs (par (id::feel) - 18.0f) < 0.1f && std::abs (par (id::gate) - 1.0f) < 0.01f
                   && Writer::moodNames()[s.script.mood] == "LOW & SLOW" && Writer::styleNames()[s.script.style] == "STREET" && s.characterIndex == 1,
                   "stile P3 LAZY FLOW: metrica, SING, FEEL, tono, tipo di testo e carattere impostati come dice l'Atlante");
            check (s.getStatus().contains ("P3 LAZY FLOW") && s.getStatus().contains ("TUNE MINOR PENTA 35%") && s.getStatus().contains ("UNDO") && s.canUndoStyle(),
                   "una riga dice che cosa è cambiato, e UNDO è pronto");
            check (s.styleLine().contains ("low and late") && s.styleLine().contains ("Voices:"), "la fascia STYLE dice che cos'è lo stile e che voce ci vuole");
            s.setStyle (styles::first + styles::indexOfCode ("C2"));          // si prova un altro stile...
            check ((int) par (id::pattern) == names.indexOf ("MANTRA") && (int) par (id::harmony) == 3 && s.script.chant && ! s.script.meter, "stile C2 SOUL: MANTRA, terza e quinta dietro, CHANT");
            s.undoStyle();                                                    // ...e UNDO torna a com'era prima di tutti e due
            check ((int) par (id::pattern) == names.indexOf ("CLAVE") && std::abs (par (id::gate) - 0.5f) < 0.01f && s.script.mood == 7 && s.characterIndex == charBefore
                   && par (id::tune) < 0.5f && (int) par (id::harmony) == 0 && ! s.script.chant && s.styleProfile == styles::off && ! s.canUndoStyle(),
                   "UNDO dopo due stili provati di fila: tutto torna com'era prima del primo");

            // KEEP MINE: quello che è stato regolato a mano resta
            s.setKeepMine (true);
            s.setParam (id::pattern, (float) names.indexOf ("TRESILLO"));     // a mano
            s.script.mood = 3; s.touch (TalkProcessor::cMood);                // a mano (come fa l'interfaccia)
            s.setStyle (styles::first + styles::indexOfCode ("C1"));
            std::cout << "  " << s.getStatus() << std::endl;
            check ((int) par (id::pattern) == names.indexOf ("TRESILLO") && s.script.mood == 3 && par (id::tune) > 0.5f && (int) par (id::harmony) == 1
                   && s.getStatus().contains ("Kept yours") && s.getStatus().contains ("PATTERN") && s.getStatus().contains ("TONE"),
                   "KEEP MINE: lo stile imposta il resto e lascia stare metrica e tono regolati a mano, e lo dice");
            s.setKeepMine (false);
            s.setStyle (styles::first + styles::indexOfCode ("C1"));
            check ((int) par (id::pattern) == names.indexOf ("HOOK"), "KEEP MINE spento: lo stile imposta tutto");
            s.undoStyle(); s.setStyle (styles::off);

            // AUTO senza l'AI: sceglie dalle note
            s.script.useAi = false; s.script.word = "water"; s.script.language = 0;
            s.script.brief = "un pezzo dub reggae lento, voce giamaicana, eco lunga";
            s.setStyle (styles::automatic);
            check (s.activeProfile() == -1 && s.styleLine().contains ("next WRITE"), "AUTO: prima del WRITE non ha ancora scelto, e lo dice");
            s.writeScript();
            std::cout << "  " << s.getStatus() << std::endl;
            check (s.autoProfile == styles::indexOfCode ("D1") && (int) par (id::pattern) == names.indexOf ("ONE DROP") && s.characterIndex == 13
                   && s.getStatus().contains ("AUTO: D1 DUB VOICE") && s.script.text.isNotEmpty(),
                   "AUTO senza l'AI: dalle note sul pezzo sceglie D1 DUB VOICE, imposta i comandi e scrive");
            s.setParam (id::gate, 0.42f);                                     // un ritocco a mano dopo AUTO
            s.writeScript();
            check (std::abs (par (id::gate) - 0.42f) < 0.01f && s.autoProfile == styles::indexOfCode ("D1"), "AUTO: al WRITE dopo, se il pezzo è lo stesso, i comandi ritoccati a mano restano");

            // AUTO con Claude
            s.aiKey = "ai-good"; s.aiModel = "claude-sonnet-5-5"; s.script.useAi = true;
            s.script.brief = "accordi gospel a 120, una cosa calda, da domenica mattina";
            const int choicesBefore = countOf (mockLog(), "CHOOSE THE STYLE");
            s.writeScript(); waitIdle (s); waitIdle (s);
            std::cout << "  " << s.getStatus() << std::endl;
            {
                const auto log = mockLog();
                check (s.autoProfile == styles::indexOfCode ("C2") && (int) par (id::pattern) == names.indexOf ("MANTRA") && s.autoWhy.contains ("Gospel"),
                       "AUTO con Claude: sceglie C2 SOUL e imposta i comandi");
                check (countOf (log, "CHOOSE THE STYLE") == choicesBefore + 1 && log.contains ("THE STYLE of this vocal (C2 SOUL)") && log.contains ("domenica mattina"),
                       "AUTO con Claude: prima la scelta dello stile, poi il testo scritto in quello stile, per quel pezzo");
                check (s.getStatus().contains ("AUTO: C2 SOUL") && s.getStatus().contains ("Written by Claude") && s.script.text.contains ("first tram"), "AUTO con Claude: la riga di stato dice stile scelto e perché");
                s.writeScript(); waitIdle (s);
                check (countOf (mockLog(), "CHOOSE THE STYLE") == choicesBefore + 1, "AUTO: se il pezzo non è cambiato, al WRITE dopo non si richiede la scelta");
                s.script.brief = "nochoice"; s.writeScript(); waitIdle (s); waitIdle (s);
                check (s.autoProfile >= 0 && s.getStatus().contains ("AUTO:"), "AUTO: se Claude non dà un codice, sceglie il plugin dalle note e dal tempo");
            }
            s.undoStyle(); s.setStyle (styles::off);

            std::cout << "\n== 0.5.0 DAL PLUGIN INTERO: NON DEVE SEMBRARE GENERATO, RIGHE DI RICAMBIO, PAROLE TUE ==" << std::endl;
            s.setParam (id::mode, (float) modeOneShot); s.script.meter = false; s.script.chant = false; s.script.brief = {}; s.script.length = 1;
            s.myWords = "Piazza Tasso\nil 23 barrato"; s.saveSettings();
            s.script.word = "tapestrytest"; s.writeScript(); waitIdle (s);
            std::cout << "  " << s.getStatus() << "\n    " << s.script.text.replace ("\n", "\n    ") << std::endl;
            {
                const auto log = mockLog();
                check (! s.script.text.contains ("tapestry") && ! s.script.text.contains ("Not a street") && s.script.text.contains ("A street, then the river"),
                       "le righe che suonano scritte da una macchina tornano a Claude e vengono riscritte");
                check (s.getStatus().contains ("2 lines rewritten to sound less written") && log.contains ("read like generated text") && log.contains ("a stock image (neon)") && log.contains ("the frame 'not X, but Y'"),
                       "il plugin dice quante righe ha fatto riscrivere, e a Claude dice perché");
                check (log.contains ("THE PRODUCER'S OWN WORDS") && log.contains ("il 23 barrato"), "MY WORDS: il quaderno dell'utente arriva a Claude");
                check (Writer::alternatesPart (s.script.text).contains ("Count the stairs again") && s.getStatus().contains ("Spare lines"), "righe di ricambio: arrivano sotto la riga di trattini");
            }
            { auto q = std::make_unique<TalkProcessor>(); check (q->myWords == "Piazza Tasso\nil 23 barrato", "MY WORDS: il quaderno resta sul computer, per tutti i progetti"); }
            // TALK non dice le righe di ricambio
            s.voiceA = s.myVoices[0];
            s.talk(); waitIdle (s);
            {
                auto t = s.currentTake();
                juce::String said; if (t != nullptr) for (auto& w : t->words) said << w.text << " ";
                check (t != nullptr && ! said.contains ("latch") && ! said.contains ("stairs") && said.contains ("wait") && ! t->text.contains ("---"),
                       "TALK: le righe di ricambio non vengono dette (" + said.trim() + ")");
            }
            // rap: il flow naturale, le barre, le rime, la passata dell'editor, la voce che rappa
            s.setStyle (styles::first + styles::indexOfCode ("R1"));
            check ((int) par (id::pattern) == names.indexOf ("RAP BARS") && (int) par (id::unit) == 0 && par (id::stretch) > 0.5f && par (id::tune) < 0.5f
                   && s.script.chant && s.script.meter && s.meterIsRange() && s.meterHint().startsWith ("about 9"),
                   "stile rap: RAP BARS, a parole, STRETCH acceso, e le sillabe per battuta vengono dal tempo (9 a 120 BPM)");
            s.script.word = "corner"; s.script.length = 1; s.writeScript(); waitIdle (s);
            std::cout << "  " << s.getStatus() << "\n    " << s.script.text.replace ("\n", "\n    ") << std::endl;
            {
                const auto log = mockLog(), mine = s.getLog().joinIntoString ("\n");
                check (log.contains ("RHYME: this is rap") && log.contains ("A Tribe Called Quest") && log.contains ("ONE LINE = ONE BAR") && log.contains ("about 9 syllables")
                       && mine.contains ("effort high") && mine.contains ("R1 JAZZ RAP"),
                       "stile rap: a Claude arrivano le istruzioni da MC, le barre e le rime, con più ragionamento");
                check (log.contains ("EDITOR'S PASS") && s.script.text.contains ("I count what I owe") && s.script.text.contains ("An edited bar that carries the thought")
                       && s.getStatus().contains ("Edited: 1 line rewritten"),
                       "stile rap: la bozza torna a Claude per la passata dell'editor, e il plugin dice quante righe sono cambiate");
            }
            s.script.brief = "dropline"; s.writeScript(); waitIdle (s);
            check (! s.script.text.contains ("An edited bar") && s.script.text.contains ("I count what I owe") && s.getLog().joinIntoString ("\n").contains ("the edited version was not kept"),
                   "stile rap: se la passata dell'editor torna con una riga in meno, resta la bozza");
            // l'attesa: la riga di stato dice quanto può durare, e quando la prima stesura c'è dice che è alla seconda passata
            s.script.brief = "slowedit"; s.writeScript();
            {
                const bool told = s.getStatus().contains ("minute or two");
                bool second = false;
                for (int i = 0; i < 80 && s.isWorking(); ++i) { pump (50); if (s.getStatus().contains ("second pass")) second = true; }
                waitIdle (s);
                check (told && second && s.getStatus().contains ("Written by Claude") && s.getStatus().contains ("Edited: 1 line rewritten"),
                       "stile rap: la riga di stato dice quanto può durare, poi che Claude è alla seconda passata, poi che ha finito");
            }
            {
                // 0.6.2, COPY LOG: un solo incolla dice la versione, com'è regolato il plugin, che cosa è stato chiesto,
                // la prima stesura e la seconda, e il registro. Le chiavi non ci sono mai.
                const auto rep = s.report();
                check (rep.startsWith (juce::String ("TALKTOME ") + TTM_VERSION) && rep.contains ("R1 JAZZ RAP") && rep.contains ("TRACK notes: slowedit")
                       && rep.contains ("== SCRIPT") && rep.contains (s.script.text.trim()) && rep.contains ("mode: FLOW") && rep.contains ("pattern: RAP BARS"),
                       "COPY LOG: nel rapporto ci sono la versione, lo stile, le note sul pezzo, il copione e come si suona");
                check (rep.contains ("FIRST DRAFT (R1 JAZZ RAP, effort high)") && rep.contains ("I count what I owe") && rep.contains ("SECOND PASS (editor), kept")
                       && rep.contains ("An edited bar that carries the thought") && rep.contains ("== LOG ==") && rep.contains ("ai writer: R1 JAZZ RAP"),
                       "COPY LOG: nel rapporto ci sono la prima stesura di Claude, la seconda e il registro");
                check (s.aiKey.isNotEmpty() && s.elevenKey.isNotEmpty() && ! rep.contains (s.aiKey) && ! rep.contains (s.elevenKey)
                       && ! rep.containsIgnoreCase ("api-key") && ! rep.containsIgnoreCase ("sk-ant"),
                       "COPY LOG: nel rapporto le chiavi non ci sono");
            }
            s.script.brief = "dropline"; s.writeScript(); waitIdle (s);
            check (s.report().contains ("SECOND PASS (editor), NOT kept"), "COPY LOG: se la seconda stesura non è stata tenuta, il rapporto lo dice");
            s.script.brief = {};
            s.talk(); waitIdle (s);
            {
                const auto sent = mockLog();
                check (sent.contains ("rapping, relaxed and conversational, steady rhythm") && s.currentTake() != nullptr && s.currentTake()->words.back().line >= 3,
                       "stile rap: TALK chiede alla voce di rappare, e il take sa le sue righe");
                const auto rep = s.report();
                outDir.getChildFile ("rapporto_esempio.txt").replaceWithText (rep);           // da rileggere a occhio
                check (rep.contains ("== TAKE ==") && rep.contains (" words on ") && rep.contains ("voice " + s.currentTake()->voiceName) && rep.contains ("text spoken: "),
                       "COPY LOG: nel rapporto c'è il take (voce, durata, parole, righe)");
            }

            // 0.6.3, dal plugin intero: SPEED è un comando come gli altri; WORD gira la parola scelta e resta scritta nel take
            {
                auto t = s.currentTake();
                check (t != nullptr && t->words.size() >= 4 && ! t->rated, "SPEED / WORD: c'è un take con le sue parole, tutte alla loro velocità");
                if (t != nullptr && t->words.size() >= 4)
                {
                    // i comandi: 100% al centro della corsa, il valore scritto in percento
                    auto* sp = s.apvts.getParameter (id::speed); auto* wsp = s.apvts.getParameter (id::wordSpeed);
                    check (sp != nullptr && wsp != nullptr && std::abs (sp->convertTo0to1 (1.0f) - 0.5f) < 1.0e-4f && std::abs (wsp->convertTo0to1 (1.0f) - 0.5f) < 1.0e-4f
                           && std::abs (sp->convertFrom0to1 (0.0f) - 0.5f) < 1.0e-4f && std::abs (sp->convertFrom0to1 (1.0f) - 2.0f) < 1.0e-4f
                           && std::abs (wsp->convertFrom0to1 (0.0f) - 0.25f) < 1.0e-4f && std::abs (wsp->convertFrom0to1 (1.0f) - 4.0f) < 1.0e-4f,
                           "SPEED va dal 50% al 200%, WORD dal 25% al 400%, e il 100% sta al centro della manopola");
                    check (sp != nullptr && sp->getText (sp->convertTo0to1 (0.85f), 16) == "85%" && std::abs (sp->convertFrom0to1 (sp->getValueForText ("70%")) - 0.7f) < 1.0e-3f,
                           "SPEED: Live mostra il valore in percento, e lo si può scrivere");

                    // scegliere una parola: WORD si mette sul suo valore, e girarlo cambia solo lei
                    t->words[2].rate = 0.75f; t->updateRated();
                    s.selectWord (2);
                    check (s.selWord.load() == 2 && std::abs (s.getParam (id::wordSpeed) - 0.75f) < 1.0e-3f, "WORD: scegliendo una parola il comando si mette sulla sua velocità");
                    s.setParam (id::wordSpeed, 0.5f);
                    check (std::abs (s.wordSpeedOf (2) - 0.5f) < 1.0e-3f && std::abs (s.wordSpeedOf (1) - 1.0f) < 1.0e-4f, "WORD: girando il comando cambia la parola scelta, non le altre");
                    s.selectWord (1);                                // si passa a un'altra: quella di prima resta scritta
                    check (std::abs (t->words[2].rate - 0.5f) < 1.0e-3f && std::abs (s.getParam (id::wordSpeed) - 1.0f) < 1.0e-4f && s.selWord.load() == 1,
                           "WORD: passando a un'altra parola, la velocità della prima resta scritta nel take e il comando torna al valore della nuova");
                    s.setParam (id::wordSpeed, 1.5f); s.setParam (id::speed, 0.8f);

                    // il rapporto lo dice
                    const auto rep = s.report();
                    check (rep.contains ("speed: 80%") && rep.contains ("words with their own speed:") && rep.contains (t->words[2].text + " 50%") && rep.contains (t->words[1].text + " 150%"),
                           "COPY LOG: nel rapporto ci sono SPEED e le parole con una velocità loro");

                    // il motore riceve tutto
                    {
                        juce::AudioBuffer<float> buf (2, 256); juce::MidiBuffer none;
                        s.processBlock (buf, none);
                        check (s.engine.getTake() == t.get(), "SPEED / WORD: il take che suona è quello regolato");
                    }

                    // salvare il progetto: la velocità della parola scelta finisce nel take (file .json accanto al wav) e SPEED nel progetto
                    juce::MemoryBlock mb; s.getStateInformation (mb);
                    check (std::abs (t->words[1].rate - 1.5f) < 1.0e-3f && t->rated, "salvando il progetto, la velocità della parola scelta viene scritta nel take");
                    const auto json = t->file.withFileExtension ("json").loadFileAsString();
                    auto again = juce::JSON::parse (json);
                    Take::Ptr back = new Take(); back->fromJson (again);
                    check (back->words.size() == t->words.size() && std::abs (back->words[2].rate - 0.5f) < 1.0e-3f && std::abs (back->words[1].rate - 1.5f) < 1.0e-3f
                           && std::abs (back->words[0].rate - 1.0f) < 1.0e-6f && back->rated,
                           "le velocità delle parole restano nel file del take, e si rileggono");
                    check (stateText (mb).contains ("speed"), "SPEED resta nel progetto di Live");
                    {
                        auto q = std::make_unique<TalkProcessor>();
                        q->setStateInformation (mb.getData(), (int) mb.getSize()); pump (150);
                        check (std::abs (q->getParam (id::speed) - 0.8f) < 1.0e-3f && q->selWord.load() == -1, "riaprendo il progetto SPEED torna com'era, e nessuna parola è scelta");
                        auto qt = q->currentTake();
                        check (qt != nullptr && qt->words.size() == t->words.size() && std::abs (qt->words[2].rate - 0.5f) < 1.0e-3f && qt->rated,
                               "riaprendo il progetto le parole hanno la velocità che avevano");
                    }

                    // DRAG TO LIVE: quello che si trascina è quello che si sente (più lungo, e un file diverso da quello senza SPEED)
                    {
                        const float modeWas = s.getParam (id::mode); const bool wetWas = s.dragWet;
                        s.setParam (id::mode, (float) modeOneShot); s.dragWet = false;
                        juce::String e1, e2;
                        auto slowFile = s.makeDragFile (e1);
                        s.resetWordSpeeds(); s.selectWord (-1); s.setParam (id::speed, 1.0f);
                        auto plainFile = s.makeDragFile (e2);
                        juce::AudioFormatManager fm; fm.registerBasicFormats();
                        std::unique_ptr<juce::AudioFormatReader> ra (fm.createReaderFor (slowFile)), rb (fm.createReaderFor (plainFile));
                        const double la = ra != nullptr ? (double) ra->lengthInSamples / ra->sampleRate : 0.0, lb = rb != nullptr ? (double) rb->lengthInSamples / rb->sampleRate : 0.0;
                        std::cout << "  DRAG TO LIVE: il take dura " << juce::String (lb, 2) << " s; con SPEED 80% e due parole regolate " << juce::String (la, 2) << " s" << std::endl;
                        check (slowFile != plainFile && plainFile == t->file && la > lb * 1.15, "DRAG TO LIVE: con SPEED e WORD si trascina la voce com'è adesso, non il file di partenza");
                        // di nuovo come prima, per le prove che seguono
                        t->words[2].rate = 0.5f; t->words[1].rate = 1.5f; t->updateRated(); s.setParam (id::speed, 0.8f);
                        s.setParam (id::mode, modeWas); s.dragWet = wetWas;
                    }

                    // i tagli rimessi automatici non cancellano le velocità
                    s.moveCut (0, true, t->words[0].end - 480);
                    s.restoreCuts();
                    check (std::abs (t->words[2].rate - 0.5f) < 1.0e-3f, "rimettere i tagli automatici non tocca le velocità delle parole");

                    // cambiare take: WORD si stacca
                    const int cur = s.selectedTake;
                    if (s.takes.size() > 1)
                    {
                        s.selectTake (cur == 0 ? 1 : 0);
                        check (s.selWord.load() == -1, "cambiando take nessuna parola resta scelta");
                        s.selectTake (cur);
                    }
                    // tutto com'era, per le prove dopo
                    s.resetWordSpeeds(); s.selectWord (-1); s.setParam (id::speed, 1.0f);
                    check (! t->rated && ! s.report().contains ("words with their own speed"), "\"ogni parola alla sua velocità\": tutto torna al 100%");
                }
            }
            s.script.useAi = false; s.writeScript();
            check (s.getStatus().contains ("need the AI writer"), "stile rap senza l'AI: il plugin dice che per il rap serve lo scrittore AI");
            check (s.report().contains ("built-in writer (AI was off)") && ! s.report().contains ("FIRST DRAFT"),
                   "COPY LOG: dopo un WRITE senza AI il rapporto non mostra le stesure di prima");
            s.script.useAi = true;

            // un progetto salvato con la 0.5.0 e uno stile rap aveva il disegno fisso di allora: riaperto, passa da solo al
            // flow nuovo. Ma non tocca quello che era stato scelto a mano, né i progetti salvati dalla 0.6.0 in poi.
            {
                auto reopened = [&] (const char* code, const juce::String& patName, bool savedBy060, bool patternByHand)
                {
                    s.setStyle (styles::first + styles::indexOfCode (code));
                    juce::MemoryBlock mb; s.getStateInformation (mb);
                    auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
                    for (auto* c : xml->getChildIterator())
                    {
                        const auto pid = c->getStringAttribute ("id");
                        if (pid == id::pattern) c->setAttribute ("value", (double) names.indexOf (patName));
                        if (pid == id::unit)    c->setAttribute ("value", 2.0);
                        if (pid == id::stretch) c->setAttribute ("value", 0.0);
                    }
                    if (auto* e = xml->getChildByName ("TTM"))
                    {
                        if (! savedBy060) e->removeAttribute ("ver");
                        e->setAttribute ("chant", 0);
                        auto t = e->getStringAttribute ("touched");
                        if (patternByHand && t.length() > (int) TalkProcessor::cPattern) t = t.replaceSection ((int) TalkProcessor::cPattern, 1, "1");
                        e->setAttribute ("touched", t);
                    }
                    juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
                    auto o = std::make_unique<TalkProcessor>();
                    o->setStateInformation (old.getData(), (int) old.getSize()); pump (300);
                    return o;
                };
                const int bars = names.indexOf ("RAP BARS");
                {
                    juce::MemoryBlock mb; s.getStateInformation (mb);
                    check (stateText (mb).contains (juce::String ("ver=\"") + TTM_VERSION + "\""), "nel progetto resta scritto con quale versione è stato salvato");
                }
                auto a = reopened ("R1", "BOOM BAP", false, false);
                std::cout << "  " << a->getStatus() << std::endl;
                check ((int) a->getParam (id::pattern) == bars && (int) a->getParam (id::unit) == 0 && a->getParam (id::stretch) > 0.5f && a->script.chant
                       && ! a->isTouched (TalkProcessor::cPattern) && ! a->isTouched (TalkProcessor::cStretch)
                       && a->getStatus().contains ("new rap flow") && a->getLog().joinIntoString ("\n").contains ("saved with an older TALKTOME"),
                       "progetto della 0.5.0 con JAZZ RAP riaperto: passa da solo a RAP BARS (a parole, STRETCH e CHANT accesi) e lo dice");
                auto b = reopened ("R2", "RHYME CHAIN", false, false);
                check ((int) b->getParam (id::pattern) == bars && (int) b->getParam (id::unit) == 0 && b->getParam (id::stretch) > 0.5f && b->getStatus().contains ("R2 RHYME CHAIN"),
                       "progetto della 0.5.0 con RHYME CHAIN riaperto: anche lui passa a RAP BARS");
                auto c = reopened ("R1", "BOOM BAP", false, true);
                check ((int) c->getParam (id::pattern) == names.indexOf ("BOOM BAP") && (int) c->getParam (id::unit) == 2 && c->getParam (id::stretch) < 0.5f
                       && ! c->getStatus().contains ("new rap flow"),
                       "progetto della 0.5.0 con la metrica scelta a mano: resta com'era");
                auto d = reopened ("R1", "BOOM BAP", true, false);
                check ((int) d->getParam (id::pattern) == names.indexOf ("BOOM BAP") && (int) d->getParam (id::unit) == 2 && ! d->getStatus().contains ("new rap flow"),
                       "progetto salvato dalla 0.6.0 con BOOM BAP su uno stile rap: è una scelta, resta com'è");
                auto e = reopened ("R1", "NATURAL 1/8", false, false);
                check ((int) e->getParam (id::pattern) == names.indexOf ("NATURAL 1/8") && ! e->getStatus().contains ("new rap flow"),
                       "progetto della 0.5.0 con un'altra metrica su uno stile rap: resta com'è");
                auto f = reopened ("C1", "BOOM BAP", false, false);
                check ((int) f->getParam (id::pattern) == names.indexOf ("BOOM BAP") && ! f->getStatus().contains ("new rap flow"),
                       "progetto della 0.5.0 con uno stile non rap: nessun cambio");
            }
            s.undoStyle(); s.setStyle (styles::off);

            std::cout << "\n== 0.5.0 DAL PLUGIN INTERO: RIGHE CANTATE, CUSTOM, CHIUSURA PIANA, AD-LIB ==" << std::endl;
            s.script.useAi = false;
            s.script.text = "Keys on the table.\n~ We wait for the morning.\nThe bus is late again.\n---\nA spare line.";
            const int logBefore = mockLog().length();
            s.talk(); waitIdle (s);
            {
                auto t = s.currentTake();
                const auto sent = mockLog().substring (logBefore);
                juce::String lineOf; if (t != nullptr) for (auto& w : t->words) lineOf << w.line;
                std::cout << "  righe delle parole: " << lineOf << std::endl;
                check (t != nullptr && t->lineSung.size() == 3 && t->lineSung[0] == 0 && t->lineSung[1] == 1 && t->lineSung[2] == 0 && t->mixed() && lineOf == "0000" "11111" "22222",
                       "~ davanti a una riga: il take sa quale riga è cantata e a che riga sta ogni parola");
                check (countOf (sent, "chanting rhythmically") == 1 && ! sent.contains ("~") && ! sent.contains ("spare"), "la riga cantata viene chiesta alla voce a cantilena (solo lei), e il segno ~ non viene letto");
                check (t != nullptr && ! t->text.contains ("~") && t->wordIsSaid (0) && ! t->wordIsSaid (5), "nel take il testo resta pulito; le parole della prima riga sono dette, quelle della seconda cantate");
                // i segni si possono cambiare dopo, e valgono subito sul take
                s.markLines (0, 0, 2);
                check (s.script.text.startsWith ("~ Keys on the table.") && t->lineSung[0] == 1 && s.getStatus().contains ("applies to this take already"),
                       "SING su una riga già registrata: vale subito sul take, senza un altro TALK");
                s.markLines (0, 0, 0);
                check (s.script.text.startsWith ("Keys on the table.") && t->lineSung[0] == 0, "SAY: toglie il segno");
                s.markLines (0, 0, 1);
                check (s.script.text.startsWith ("[whispering] Keys on the table."), "WHISPER: mette il tag davanti alla riga");
                s.markLines (0, 0, 1);
                check (s.script.text.startsWith ("Keys on the table."), "WHISPER di nuovo: lo toglie");
                s.script.text = "A: Where is it?\nB: On the stairs."; s.markLines (0, 0, 2);
                check (s.script.text.startsWith ("A: ~ Where is it?"), "in un dialogo il segno ~ va dopo A: / B:");
                auto back = TakeStore::load (t->file);
                check (back != nullptr && back->lineSung.size() == 3 && back->words.size() == t->words.size() && back->words[5].line == 1, "le righe cantate restano nel take salvato");
            }

            // CUSTOM e chiusura piana
            s.setParam (id::mode, (float) modeFlow); s.setParam (id::unit, 2.0f); s.script.language = 0;
            s.setCustomSteps ("X...x...X...x...", true);
            check ((int) par (id::pattern) == customPatternIndex() && s.patternShape().joinIntoString (" | ") == "S w S w" && s.meterHint() == "4",
                   "CUSTOM: il disegno dell'utente è la metrica, e METER conta i suoi colpi");
            check (juce::String (s.readPlaySettings().stepsOverride) == "X...x...X...x...", "CUSTOM: il motore riceve quel disegno");
            s.setParam (id::pattern, (float) names.indexOf ("HOOK"));
            check (s.meterHint() == "4" && s.readPlaySettings().stepsOverride == nullptr && ! s.softEndActive(), "in inglese HOOK ha quattro colpi e resta com'è");
            s.script.language = 5; s.housekeeping();
            check (s.softEndActive() && s.effectiveSteps() == "X..x..x.X.x....." && s.meterHint() == "5" && juce::String (s.readPlaySettings().stepsOverride) == "X..x..x.X.x.....",
                   "in italiano, BY SYLLABLE: HOOK prende la chiusura piana (cinque colpi), nel motore e nel conto delle sillabe");
            s.setParam (id::unit, 0.0f);
            check (! s.softEndActive() && s.readPlaySettings().stepsOverride == nullptr && s.meterHint() == "4", "a parole intere la chiusura piana non serve, e non c'è");
            s.setParam (id::unit, 2.0f); s.setSoftEnd (false);
            check (! s.softEndActive() && s.meterHint() == "4", "SOFT END spento: la metrica resta esattamente com'è disegnata");
            s.setSoftEnd (true); s.script.language = 0; s.housekeeping();
            // la metrica scritta da Claude
            s.script.useAi = true; s.askPattern(); waitIdle (s); pump (100);
            std::cout << "  " << s.getStatus() << std::endl;
            check ((int) par (id::pattern) == customPatternIndex() && s.customSteps == "X..x..x.X.x.......x.X.....x.X..." && mockLog().contains ("WRITE THE PATTERN"),
                   "metrica scritta da Claude: diventa CUSTOM (due battute)");
            s.script.useAi = false;

            // AD-LIB
            s.script.useAi = true; s.script.brief = "deep house, late";
            const int takesBefore = s.takes.size();
            s.makeAdlibs(); waitIdle (s); pump (100);
            std::cout << "  " << s.getStatus() << std::endl;
            check (s.takes.size() == takesBefore + 1 && s.adlibTake != nullptr && s.adlibTake->adlib && s.adlibTake->phrases.size() == 6 && mockLog().contains ("WRITE THE AD-LIBS")
                   && s.selectedTake != s.takes.size() - 1,
                   "AD-LIB: Claude scrive sei esclamazioni, la voce le registra, e il take principale resta selezionato");
            {
                s.setParam (id::mode, (float) modeOneShot);
                juce::AudioBuffer<float> b (2, 256); float pkHigh = 0, pkLow = 0;
                for (int i = 0; i < 80; ++i) { juce::MidiBuffer m; if (i == 0) m.addEvent (juce::MidiMessage::noteOn (1, 86, 1.0f), 0); s.processBlock (b, m); pkHigh = juce::jmax (pkHigh, b.getMagnitude (0, 0, 256)); }
                for (int i = 0; i < 400; ++i) { juce::MidiBuffer m; s.processBlock (b, m); }
                s.clearAdlib();
                for (int i = 0; i < 20; ++i) { juce::MidiBuffer m; s.processBlock (b, m); }
                check (pkHigh > 0.02f && s.adlibTake == nullptr, "AD-LIB: il tasto D5 fa sentire un'esclamazione; e si possono togliere dai tasti");
                juce::ignoreUnused (pkLow);
                s.useTakeAsAdlib (s.takes.size() - 1);
                check (s.adlibTake == s.takes.getLast(), "AD-LIB: qualunque take si può mettere sui tasti alti");
            }
            s.script.useAi = false;

            // tutto questo torna col progetto
            s.setStyle (styles::first + styles::indexOfCode ("D1")); s.setKeepMine (true); s.setParam (id::feel, 11.0f); s.setCustomSteps ("X.x.....X.......", false);
            s.setSoftEnd (false);
            {
                juce::MemoryBlock mb; s.getStateInformation (mb);
                auto q = std::make_unique<TalkProcessor>();
                q->setStateInformation (mb.getData(), (int) mb.getSize()); pump (300);
                check (q->styleProfile == s.styleProfile && q->keepMine && std::abs (q->getParam (id::feel) - 11.0f) < 0.01f && q->customSteps == "X.x.....X......." && ! q->softEnd
                       && q->isTouched (TalkProcessor::cFeel) && ! q->isTouched (TalkProcessor::cPattern)
                       && q->adlibTake != nullptr && q->adlibTake->file == s.adlibTake->file && std::abs (q->getParam (id::human) - s.getParam (id::human)) < 1.0e-4f,
                       "progetto riaperto: stile, KEEP MINE, comandi toccati a mano, FEEL, HUMAN, CUSTOM, SOFT END e AD-LIB tornano uguali");
                check (stateText (mb).contains ("styleProfile") && ! stateText (mb).contains ("ai-good") && ! stateText (mb).contains ("Piazza Tasso")
                       && ! stateHasValue (mb, s.elevenKey) && s.elevenKey.isNotEmpty(),
                       "nel progetto non finiscono né le chiavi né il quaderno");

                // un progetto salvato con la 0.4.1 non ha FEEL e HUMAN: deve suonare com'era
                auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
                juce::Array<juce::XmlElement*> gone;
                for (auto* c : xml->getChildIterator())
                    if (c->getStringAttribute ("id") == "human" || c->getStringAttribute ("id") == "feel" || c->getStringAttribute ("id") == "harmony"
                        || c->getStringAttribute ("id") == "harmLevel" || c->getStringAttribute ("id") == "dub") gone.add (c);
                for (auto* c : gone) xml->removeChildElement (c, true);
                if (auto* ttmEl = xml->getChildByName ("TTM")) for (auto* a : { "styleProfile", "autoProfile", "keepMine", "touched", "customSteps", "softEnd", "adlib" }) ttmEl->removeAttribute (a);
                juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
                auto o = std::make_unique<TalkProcessor>();
                o->setStateInformation (old.getData(), (int) old.getSize()); pump (300);
                check (o->getParam (id::human) == 0.0f && o->getParam (id::feel) == 0.0f && o->styleProfile == styles::off && ! o->keepMine && o->adlibTake == nullptr && ! o->softEnd
                       && (int) o->getParam (id::pattern) == (int) s.getParam (id::pattern) && ! o->isTouched (TalkProcessor::cHuman),
                       "progetto della 0.4.1 riaperto: HUMAN, FEEL e SOFT END restano spenti (suona com'era), nessuno stile, la metrica è quella salvata");
            }
            s.setKeepMine (false); s.undoStyle(); s.setStyle (styles::off);

            // note troppo lunghe
            {
                Melody::Ptr m = new Melody();
                m->notes.push_back ({ 0.0, 0.5, 57, true }); m->notes.push_back ({ 0.5, 0.5, 59, false }); m->notes.push_back ({ 1.0, 14.0, 60, false });
                m->lengthBeats = 16.0;
                s.selectTake (0); s.melody = m; s.setParam (id::melodyOn, 1.0f); s.setFit (0);
                std::cout << "  note troppo lunghe trovate: " << s.longNotes << std::endl;
                check (s.longNotes >= 1, "una nota di tre battute e mezza su una sillaba corta: il plugin avvisa che è troppo lunga da tenere");
                s.clearMelody();
                check (s.longNotes == 0, "senza melodia, nessun avviso");
            }
            s.setPlayHead (nullptr);
        }

        if (shots)
        {
            std::cout << "\n== INTERFACCIA ==" << std::endl;
            p.elevenKey = "good"; p.refreshAccount(); waitIdle (p);
            p.script.word = "freedom"; p.script.style = 0; p.script.mood = 4; p.script.length = 2; p.script.takesPerGo = 2;
            p.script.text = Writer::write ({ "freedom", 0, 4, 2, 4242 });
            p.voiceA = p.myVoices[0];
            p.selectTake (0);
            p.setParam (id::mode, (float) modeFlow);
            p.setParam (id::pattern, (float) patternNames().indexOf ("PREACHER"));
            p.applyCharacter (8);
            std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
            ed->setVisible (true);
            // un po' di audio, così testina e ON AIR sono accesi
            { juce::AudioBuffer<float> b (2, 256); for (int i = 0; i < 260; ++i) { juce::MidiBuffer m; if (i == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0); ph.ppq = i * 256 / 48000.0 * 2.0; p.processBlock (b, m); } }
            pump (300);
            savePng (*ed, outDir.getChildFile ("ui_main.png"));
            p.setParam (id::mode, (float) modeSlice); p.setParam (id::unit, 0.0f); p.setParam (id::slicePlay, 2.0f);
            pump (300);
            savePng (*ed, outDir.getChildFile ("ui_slice.png"));
            // 0.6.3: SPEED e WORD. Una parola scelta e rallentata, tutta la voce un po' più lenta
            if (auto t = p.currentTake(); t != nullptr && t->words.size() > 4)
            {
                p.selectWord (3);
                p.setParam (id::wordSpeed, 0.6f); p.setParam (id::speed, 0.85f);
                pump (300);
                savePng (*ed, outDir.getChildFile ("ui_speed.png"));
                check (p.commitWordSpeed() && t->rated && std::abs (t->words[3].rate - 0.6f) < 1.0e-3f, "WORD: la velocità girata sul comando viene scritta nella parola scelta");
                p.resetWordSpeeds(); p.selectWord (-1); p.setParam (id::speed, 1.0f);
                check (! t->rated && std::abs (p.getParam (id::wordSpeed) - 1.0f) < 1.0e-4f, "WORD: \"ogni parola alla sua velocità\" rimette tutto al 100%");
                pump (100);
            }
            p.setParam (id::mode, (float) modeClassic); p.setParam (id::start, 0.12f); p.setParam (id::end, 0.8f);
            p.script.text = "A: [low] What do you call this?\nB: Freedom.\nA: Where did you get it?\nB: It was in the room when I came in.";
            p.voiceB = p.myVoices[1]; p.changed();
            pump (300);
            savePng (*ed, outDir.getChildFile ("ui_take.png"));
            if (auto* te = dynamic_cast<TalkEditor*> (ed.get()))
            {
                p.searchLibrary ("", "", "", "en", 0); waitIdle (p);
                std::cout << "  clic sulla voce B arriva a: " << te->testHitB() << std::endl;
                te->testOpen (1); pump (300);
                savePng (*ed, outDir.getChildFile ("ui_voices.png"));
                te->testOpen (2); pump (300);
                savePng (*ed, outDir.getChildFile ("ui_library.png"));
                te->testOpen (3); pump (300);
                // SETUP: la chiave dell'AI si salva anche solo chiudendo, e SAVE & TEST AI la prova davvero
                {
                    const auto before = p.aiKey;
                    te->testSetup().testTypeAiKey ("bad"); te->testSetup().testClose();
                    check (p.aiKey == "bad" && ! p.aiOk, "SETUP: la chiave dell'AI resta salvata anche chiudendo senza premere SAVE");
                    te->testOpen (3); te->testSetup().testAi(); waitIdle (p); pump (100);
                    check (! p.aiOk && p.aiCheck.contains ("not accepted"), "SETUP, SAVE & TEST AI con una chiave sbagliata: dice che non è stata accettata");
                    p.script.useAi = false;
                    te->testSetup().testTypeAiKey ("ai-good"); te->testSetup().testAi(); waitIdle (p); pump (100);
                    check (p.aiKey == "ai-good" && p.aiOk && p.script.useAi && p.getStatus().contains ("AI writer connected"),
                           "SETUP, SAVE & TEST AI con una chiave buona: collegato, e il pulsante AI si accende da solo");
                    auto q = std::make_unique<TalkProcessor>();
                    check (q->aiKey == "ai-good" && q->aiOk, "la chiave dell'AI provata resta valida alla riapertura del plugin");
                    pump (200);
                }
                savePng (*ed, outDir.getChildFile ("ui_setup.png"));
                // TRACK: il pezzo raccontato a parole
                te->testOpen (5); pump (100);
                te->testTrack().testType ("deep house, 122 BPM, notturna. Parla di tornare a casa all'alba dopo il club, stanchi e felici. Voce di donna, bassa, vicina al microfono.");
                pump (200);
                check (p.script.brief.contains ("tornare a casa"), "TRACK: quello che si scrive nel pannello resta nel progetto");
                savePng (*ed, outDir.getChildFile ("ui_track.png"));
                {
                    juce::MemoryBlock mb; p.getStateInformation (mb);
                    auto q = std::make_unique<TalkProcessor>();
                    q->setStateInformation (mb.getData(), (int) mb.getSize()); pump (100);
                    check (q->script.brief == p.script.brief, "TRACK: il racconto del pezzo torna col progetto di Live");
                    check (stateText (mb).contains ("tornare a casa") && ! stateText (mb).contains ("ai-good") && ! stateHasValue (mb, p.elevenKey),
                          "le chiavi non finiscono nel progetto");
                }
                te->testOpen (0);
                // giapponese: i caratteri devono vedersi (non quadratini) nel testo e sotto la forma d'onda
                p.script.language = 3; p.script.word = "time"; p.writeScript(); waitIdle (p);
                p.talk(); waitIdle (p); p.selectTake (p.takes.size() - 1);
                te->testOpen (4); pump (400);
                savePng (*ed, outDir.getChildFile ("ui_japanese_zoom.png"));
                te->testOpen (0); p.script.language = 0;
                // SING acceso: melodia caricata, TUNE, sillabe, mentre canta
                p.selectTake (0); pump (100);
                p.importMelody (outDir.getChildFile ("canticchiata.wav"));
                p.setParam (id::mode, (float) modeFlow); p.setParam (id::unit, 2.0f); p.setParam (id::tune, 1.0f); p.setParam (id::stretch, 1.0f);
                p.script.meter = true; p.changed();
                { juce::AudioBuffer<float> b (2, 256); for (int i = 0; i < 300; ++i) { juce::MidiBuffer m; if (i == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0); ph.ppq = i * 256 / 48000.0 * 2.0; p.processBlock (b, m); } }
                pump (400);
                savePng (*ed, outDir.getChildFile ("ui_sing.png"));
                p.clearMelody(); p.setParam (id::tune, 0.0f); p.setParam (id::stretch, 0.0f); p.setParam (id::unit, 0.0f); p.script.meter = false;

                // 0.5.0: uno stile scelto, righe segnate, metrica propria, quaderno
                p.script.brief = "deep house notturna, si torna a casa all'alba"; p.script.useAi = false;
                p.setStyle (styles::first + styles::indexOfCode ("C2"));
                p.script.text = "[warm, close to the microphone] Keys on the table.\nWe wait for the morning.\nThe bus is late again.\nI am still here.\n---\nLeave the door on the latch.";
                p.changed(); pump (200);
                te->testMarkLine (1, 2); te->testMarkLine (3, 2); pump (100);
                check (p.script.text.contains ("\n~ We wait for the morning.") && p.script.text.contains ("\n~ I am still here.") && ! p.script.text.contains ("~ Leave"),
                       "interfaccia: SING segna la riga dov'è il cursore (e solo quella)");
                p.useTakeAsAdlib (1);
                { juce::AudioBuffer<float> b (2, 256); for (int i = 0; i < 200; ++i) { juce::MidiBuffer m; if (i == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0); ph.ppq = i * 256 / 48000.0 * 2.0; p.processBlock (b, m); } }
                pump (400);
                savePng (*ed, outDir.getChildFile ("ui_style.png"));
                // CUSTOM: i punti si cliccano
                p.setCustomSteps ("X...............", true); pump (100);
                te->testPattern().testClick (0, 4); te->testPattern().testClick (0, 4); te->testPattern().testClick (0, 10);
                check (p.customSteps == "X...X.....x....." && p.isTouched (TalkProcessor::cPattern), "interfaccia: un clic su un punto di CUSTOM mette un colpo, un altro lo fa forte");
                te->testPattern().testClick (0, 4);
                check (p.customSteps == "X.........x.....", "interfaccia: il terzo clic toglie il colpo");
                p.script.language = 5; p.setParam (id::unit, 2.0f); p.setParam (id::pattern, (float) patternNames().indexOf ("HOOK")); p.housekeeping(); p.changed();
                pump (300);
                savePng (*ed, outDir.getChildFile ("ui_soft_end.png"));
                p.script.language = 0; p.setParam (id::unit, 0.0f);
                te->testOpen (6); pump (100);
                te->testWords().testType ("Piazza Tasso\nil 23 barrato\nbuonanotte ai suonatori"); pump (100);
                savePng (*ed, outDir.getChildFile ("ui_words.png"));
                te->testWords().testClose(); pump (100);
                check (p.myWords.contains ("buonanotte ai suonatori"), "interfaccia: quello che si scrive in MY WORDS resta");
                // 0.6.0: VOICES apre la libreria sulle voci adatte allo stile, e la prima ricerca parte da sola
                {
                    p.setStyle (styles::first + styles::indexOfCode ("R1")); pump (100);
                    const auto before = juce::URL ("http://127.0.0.1:8765/log").readEntireTextStream();
                    te->testOpen (7); waitIdle (p); pump (300);
                    const auto after = juce::URL ("http://127.0.0.1:8765/log").readEntireTextStream();
                    const auto added = after.substring (juce::jmax (0, before.length() - 2));
                    check (added.contains ("shared-voices") && added.contains ("hip"),
                           "interfaccia: VOICES cerca subito le voci adatte allo stile (per il rap: hip hop)");
                    savePng (*ed, outDir.getChildFile ("ui_style_voices.png"));
                    p.script.language = 5; p.changed(); pump (300);
                    savePng (*ed, outDir.getChildFile ("ui_style_voices_it.png"));
                    p.script.language = 0; te->testOpen (0); pump (100);
                    savePng (*ed, outDir.getChildFile ("ui_rap.png"));
                    p.undoStyle(); p.setStyle (styles::first + styles::indexOfCode ("C2"));
                }
                { auto q2 = std::make_unique<TalkProcessor>(); check (q2->myWords.contains ("buonanotte ai suonatori"), "MY WORDS: chiudendo il foglio il quaderno è salvato sul computer"); }
                p.undoStyle(); p.setStyle (styles::off); p.clearAdlib();
            }
            ed.reset();
            // prima apertura: niente chiave, niente take
            auto fresh = std::make_unique<TalkProcessor>();
            fresh->elevenKey = {};
            std::unique_ptr<juce::AudioProcessorEditor> ed2 (fresh->createEditor());
            pump (200);
            savePng (*ed2, outDir.getChildFile ("ui_empty.png"));
            ed2.reset();
        }

        std::cout << "\n== 0.6.4: SI VEDE CHI SCRIVE, L'AI PARTE ACCESA, IL TONO VALE ANCHE CON TALK ==" << std::endl;
        {
            const auto keepAi = p.aiKey, keepEleven = p.elevenKey;
            auto mockLogNow = [] { return juce::URL ("http://127.0.0.1:8765/log").readEntireTextStream(); };
            int k = 0;

            // -- con una chiave salvata l'AI parte accesa in ogni istanza nuova (prima partiva spenta)
            p.aiKey = "ai-good"; p.aiModel = "claude-sonnet-5-5"; p.saveSettings();
            {
                // appena aperto il plugin sta ancora caricando: WRITE lo dice, invece di non fare niente
                auto q0 = std::make_unique<TalkProcessor>();
                if (q0->isWorking())
                {
                    q0->script.word = "concrete"; q0->writeScript();
                    check (q0->getStatus().contains ("Still busy") && q0->statusIsError() && q0->script.text.isEmpty(),
                           "WRITE mentre il plugin sta ancora caricando: lo dice, invece di non fare niente in silenzio");
                    waitIdle (*q0);
                    q0->writeScript(); waitIdle (*q0);
                    check (q0->script.text.isNotEmpty() && ! q0->statusIsError(), "… e un attimo dopo WRITE scrive");
                }
                else std::cout << "  (il plugin di prova non stava caricando: prova saltata)" << std::endl;
            }
            {
                auto q = std::make_unique<TalkProcessor>();
                waitIdle (*q);                                   // all'apertura il plugin carica account e voci
                check (q->aiKey == "ai-good" && q->script.useAi, "istanza nuova con una chiave AI salvata: l'AI parte accesa");
                check (q->getLog().joinIntoString ("\n").contains ("ai writer: ON in this instance"), "istanza nuova: il registro dice se l'AI è accesa");
                q->script.word = "concrete"; q->script.brief = "techno, a man at the booth keeps asking for his tune";
                const auto before = mockLogNow();
                q->writeScript(); waitIdle (*q);
                const auto added = mockLogNow().substring (juce::jmax (0, before.length() - 2));
                const auto tag = q->authorTag (k);
                std::cout << "  stato: " << q->getStatus() << "\n  cartellino: " << tag << std::endl;
                check (! q->statusIsError() && q->getStatus().contains ("Written by Claude") && added.contains ("a man at the booth"),
                       "istanza nuova: WRITE lo scrive Claude, e le note di TRACK gli arrivano");
                check (k == 3 && tag == "BY CLAUDE", "il cartellino accanto a THE SCRIPT dice BY CLAUDE");
                {
                    std::unique_ptr<juce::AudioProcessorEditor> edq (q->createEditor());
                    pump (400);
                    savePng (*edq, outDir.getChildFile ("ui_author_claude.png"));
                }
                check (q->report().contains ("the text in the box: BY CLAUDE"), "COPY LOG dice chi ha scritto il testo nel riquadro");
                const auto was = q->script.text;
                q->script.text = was + "\nOne more line of mine.";
                check (q->authorTag (k) == "BY CLAUDE, EDITED" && k == 3, "una riga aggiunta a mano: BY CLAUDE, EDITED");
                q->script.text = "all of this is mine now";
                check (q->authorTag (k) == "YOUR TEXT" && k == 1, "testo riscritto tutto a mano: YOUR TEXT");
                q->script.text = {};
                check (q->authorTag (k).isEmpty() && k == 0, "riquadro vuoto: nessun cartellino");
                q->script.text = was;

                juce::MemoryBlock mb; q->getStateInformation (mb);
                auto r = std::make_unique<TalkProcessor>(); r->setStateInformation (mb.getData(), (int) mb.getSize()); pump (200);
                check (r->authorTag (k) == "BY CLAUDE" && r->script.useAi, "riaperto il progetto: chi ha scritto resta scritto, e l'AI resta accesa");

                q->script.useAi = false;
                juce::MemoryBlock off; q->getStateInformation (off);
                auto r2 = std::make_unique<TalkProcessor>(); r2->setStateInformation (off.getData(), (int) off.getSize()); pump (200);
                check (! r2->script.useAi, "AI spenta apposta e progetto salvato: alla riapertura resta spenta");

                // un progetto salvato prima della 0.6.4 ha l'AI spenta solo perché partiva spenta
                auto xml = juce::AudioProcessor::getXmlFromBinary (off.getData(), (int) off.getSize());
                bool foundTtm = false;
                if (auto* e = xml->getChildByName ("TTM"))
                {
                    foundTtm = e->hasAttribute ("aiChoice") && e->hasAttribute ("author");
                    e->removeAttribute ("aiChoice"); e->removeAttribute ("author"); e->removeAttribute ("written");
                    e->setAttribute ("useAi", 0); e->setAttribute ("ver", "0.6.3");
                }
                check (foundTtm, "nel progetto restano scritte la scelta dell'AI e chi ha scritto il testo");
                juce::MemoryBlock old; juce::AudioProcessor::copyXmlToBinary (*xml, old);
                auto r3 = std::make_unique<TalkProcessor>(); r3->setStateInformation (old.getData(), (int) old.getSize()); pump (200);
                check (r3->script.useAi, "progetto salvato con la 0.6.3 (AI spenta di partenza): con la chiave salvata si riaccende");
                check (r3->authorTag (k) == "YOUR TEXT", "progetto vecchio: chi ha scritto il testo non si sa, quindi YOUR TEXT");
            }

            // -- la ricetta per un pezzo fuori dai dodici stili (un canto techno in giamaicano, otto colpi uguali per battuta):
            //    STYLE OFF, tipo CHANT, lingua PATOIS, FLOW + STRAIGHT 8 + WORD, METER acceso, la scena in TRACK
            {
                auto q = std::make_unique<TalkProcessor>();
                waitIdle (*q);
                q->setStyle (styles::off);
                q->script.style = Writer::styleNames().indexOf ("CHANT");
                q->script.language = Writer::languageNames().indexOf ("PATOIS");
                q->script.mood = Writer::moodNames().indexOf ("DEADPAN");
                q->script.length = 1; q->script.meter = true; q->script.word = "tune";
                q->script.brief = "Hard, dark techno. The scene, told by the DJ: one man at the booth will not stop asking for his tune. One-syllable words only.";
                q->setParam (id::mode, (float) modeFlow);
                q->setParam (id::pattern, (float) patternNames().indexOf ("STRAIGHT 8"));
                q->setParam (id::unit, 0.0f);
                check (q->meterHint() == "8", "ricetta del canto: con STRAIGHT 8 e METER lo scrittore deve contare otto sillabe per riga");
                const auto before = mockLogNow();
                q->writeScript(); waitIdle (*q);
                const auto added = mockLogNow().substring (juce::jmax (0, before.length() - 2));
                check (added.contains ("Form: CHANT") && added.contains ("Language: Jamaican Patois") && added.contains ("will not stop asking for his tune"),
                       "ricetta del canto: a Claude arrivano la forma CHANT, la lingua e la scena scritta in TRACK");
                check (added.contains ("THE METRE of this track (pattern STRAIGHT 8)") && added.contains ("one word per hit") && added.contains ("bar 1: S w S w S w S w"),
                       "ricetta del canto: a Claude arriva la metrica, una parola per colpo, otto colpi per battuta");
                check (added.contains ("syllable counts must be exactly: 8, 8, 8, 8") && added.contains ("Write exactly 4 lines"),
                       "ricetta del canto: a Claude viene chiesto di contare otto sillabe per riga, quattro righe");
                check (added.contains ("open with the tag [flat, matter-of-fact]"), "ricetta del canto: il tono DEADPAN arriva a Claude");
                check (! added.contains ("THE STYLE of this vocal"), "ricetta del canto: con STYLE OFF nessuno stile mette i suoi temi");
                check (added.contains ("THE PRODUCER DECIDES THE SUBJECT") && added.contains ("(the DJ, the booth, the dance floor, a party), write it"),
                       "ricetta del canto: a Claude viene detto che il soggetto lo decide il produttore, anche se è il DJ in consolle");
                check (added.contains ("THE METRE WINS over the look of the lines") && added.contains ("THE FORM IS A CHANT"),
                       "ricetta del canto: la metrica vince sulla regola delle righe tutte uguali, e un canto può ripetere una riga");
                {
                    // senza note, senza METER e con un'altra forma, quelle precisazioni non ci sono
                    WriterRequest plain; plain.word = "water"; plain.style = Writer::styleNames().indexOf ("STREET");
                    const auto sys = Writer::aiSystemPrompt (plain);
                    check (! sys.contains ("THE PRODUCER DECIDES") && ! sys.contains ("THE METRE WINS") && ! sys.contains ("THE FORM IS A CHANT"),
                           "senza note di TRACK, senza METER e senza CHANT le regole date a Claude restano quelle di prima");
                    WriterRequest rapRq; rapRq.family = "RAP"; rapRq.brief = "a man at the booth"; rapRq.meter = { 10 }; rapRq.meterRange = true;
                    const auto sysRap = Writer::aiSystemPrompt (rapRq);
                    check (sysRap.contains ("THE PRODUCER DECIDES THE SUBJECT") && ! sysRap.contains ("THE METRE WINS"),
                           "anche con uno stile rap il soggetto lo decidono le note; il conto 'circa' di RAP BARS non chiede righe uguali");
                }
            }

            // -- AI accesa ma Claude non risponde: non scrive nessuno (prima scriveva lo scrittore interno al suo posto)
            {
                auto q = std::make_unique<TalkProcessor>();
                waitIdle (*q);
                q->script.word = "concrete"; q->writeScript(); waitIdle (*q);
                const auto good = q->script.text;
                q->aiKey = "bad"; q->writeScript(); waitIdle (*q);
                std::cout << "  stato: " << q->getStatus() << std::endl;
                check (good.isNotEmpty() && q->script.text == good && q->statusIsError() && q->getStatus().contains ("nothing was written") && q->getStatus().contains ("not accepted"),
                       "Claude non risponde (chiave rifiutata): non scrive nessuno, il testo resta com'era e lo stato dice perché");
                check (q->authorTag (k) == "BY CLAUDE", "Claude non risponde: il cartellino resta quello del testo che c'è");
                check (q->report().contains ("Claude did not answer") && q->report().contains ("nothing was written"), "COPY LOG: Claude non ha risposto, niente è stato scritto");
                q->script.text = {}; q->script.author = 0; q->script.written = {};
                q->writeScript(); waitIdle (*q);
                check (q->script.text.isEmpty() && q->statusIsError(), "riquadro vuoto e Claude non risponde: resta vuoto, niente righe dello scrittore interno al suo posto");
            }

            // -- senza chiave l'AI resta spenta, e lo scrittore interno si dichiara per primo
            {
                p.aiKey = {}; p.saveSettings();
                auto q = std::make_unique<TalkProcessor>();
                check (! q->script.useAi, "istanza nuova senza chiave AI: l'AI resta spenta");
                q->script.word = "water"; q->script.brief = "techno, the man at the booth"; q->writeScript(); pump (100);
                std::cout << "  stato: " << q->getStatus() << std::endl;
                check (q->getStatus().startsWith ("BUILT-IN WRITER (no AI key saved)") && q->statusIsError() && q->getStatus().contains ("did not read your TRACK notes"),
                       "AI spenta con le note di TRACK scritte: lo stato comincia con BUILT-IN WRITER e avvisa che le note non sono state lette");
                check (q->authorTag (k) == "BUILT-IN WRITER" && k == 2, "scrittore interno: il cartellino dice BUILT-IN WRITER");
                {
                    std::unique_ptr<juce::AudioProcessorEditor> edq (q->createEditor());
                    pump (400);
                    savePng (*edq, outDir.getChildFile ("ui_author_builtin.png"));
                }
                q->script.brief = {}; q->writeScript(); pump (100);
                check (q->getStatus().startsWith ("BUILT-IN WRITER") && ! q->statusIsError(), "AI spenta senza note: lo dice, ma non è un avviso");
                p.aiKey = "ai-good"; p.saveSettings();
                // chiave salvata ma AI spenta a mano: lo dice con le parole giuste
                auto q2 = std::make_unique<TalkProcessor>();
                q2->script.useAi = false; q2->script.word = "water"; q2->script.brief = "techno"; q2->writeScript(); pump (100);
                check (q2->getStatus().startsWith ("BUILT-IN WRITER (AI is off)") && q2->statusIsError(), "chiave salvata ma AI spenta a mano: BUILT-IN WRITER (AI is off), con l'avviso sulle note");
            }

            // -- il tono scelto vale anche per un testo scritto a mano: TALK lo mette in testa
            {
                p.elevenKey = "good"; p.refreshAccount(); waitIdle (p);
                p.setStyle (styles::off); p.script.chant = false; p.script.duo = false; p.voiceModel = "eleven_v4";
                const int keepTakes = p.script.takesPerGo; p.script.takesPerGo = 1;
                const int deadpan = Writer::moodNames().indexOf ("DEADPAN");
                p.script.mood = deadpan;
                p.script.text = "you can mark my height in chalk.\nyou can plot me as a dot.";
                auto before = mockLogNow();
                p.talk(); waitIdle (p);
                auto added = mockLogNow().substring (juce::jmax (0, before.length() - 2));
                check (deadpan >= 0 && ! p.statusIsError() && added.contains ("[flat, matter-of-fact] you can mark my height"),
                       "testo scritto a mano + tono DEADPAN: alla voce arriva il tag del tono in testa");
                check (p.getLog().joinIntoString ("\n").contains ("talk: tone DEADPAN"), "il registro dice che TALK ha messo il tono");
                check (p.currentTake() != nullptr && ! p.currentTake()->words.empty() && p.currentTake()->words[0].text.startsWithIgnoreCase ("you"),
                       "il tag del tono non diventa una parola del take");

                p.script.text = "[deadpan, low] you can mark my height in chalk.";
                before = mockLogNow();
                p.talk(); waitIdle (p);
                added = mockLogNow().substring (juce::jmax (0, before.length() - 2));
                check (added.contains ("[deadpan, low] you can mark") && ! added.contains ("[flat, matter-of-fact]"), "un testo che apre già con un tag tuo: TALK non ne aggiunge un altro");

                p.voiceModel = "eleven_multilingual_v2";
                p.script.text = "plain words for an older model.";
                before = mockLogNow();
                p.talk(); waitIdle (p);
                added = mockLogNow().substring (juce::jmax (0, before.length() - 2));
                check (added.contains ("plain words for an older model") && ! added.contains ("[flat"), "un modello di voce che non legge i tag: il tono non viene aggiunto");
                p.voiceModel = "eleven_v4";

                // due voci: il tono una volta per voce, non a ogni battuta del dialogo
                if (p.myVoices.size() > 1)
                {
                    p.voiceB = p.myVoices[1];
                    p.script.text = "A: you again.\nB: play my tune.\nA: no.\nB: play my tune.";
                    before = mockLogNow();
                    p.talk(); waitIdle (p);
                    added = mockLogNow().substring (juce::jmax (0, before.length() - 2));
                    int n = 0; for (int at = added.indexOf ("[flat, matter-of-fact]"); at >= 0; at = added.indexOf (at + 5, "[flat, matter-of-fact]")) ++n;
                    check (n == 2, "dialogo a due voci: il tono va in testa una volta per voce (" + juce::String (n) + " volte)");
                }
                p.script.takesPerGo = keepTakes;
            }
            p.aiKey = keepAi; p.elevenKey = keepEleven; p.saveSettings();
        }
        p.setPlayHead (nullptr);
    }

    std::cout << "\n" << (fails == 0 ? "TUTTE LE PROVE SUPERATE" : ("PROVE FALLITE: " + juce::String (fails)).toStdString()) << std::endl;
    return fails == 0 ? 0 : 1;
}
