// Banco di prova (solo per le verifiche, non entra nel plugin):
//   TTMTest <cartella-uscita> [--mock]     con --mock usa il finto server avviato su TALKTOME_API_BASE
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/Melody.h"

using namespace ttm;

static int fails = 0;
static void check (bool cond, const juce::String& msg)
{
    if (! cond) ++fails;
    std::cout << (cond ? "  ok   " : "  FAIL ") << msg << std::endl;
}

static void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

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
        auto out = renderOffline (*t, ps, nullptr, get ("bpm", 120), 48000.0);
        juce::File of (argv[4]); of.deleteFile();
        juce::WavAudioFormat wav;
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (new juce::FileOutputStream (of), 48000.0, 1, 16, {}, 0)))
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
            std::vector<double> exp; for (int i = 0; i < 6; ++i) exp.push_back (beat * (0.5 + i));
            check (on.size() >= 6 && maxGridError (on, exp) < 0.003, "OFFBEAT a 124 bpm: parole in levare");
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
            // nota suonata a metà fra due passi: la prima parola aspetta il passo successivo
            auto out = runEngine (*take, ps, 120.0, 3.0, 60, 0.10);
            auto on = onsetsOf (out, 48000.0);
            check (! on.empty() && std::abs (on[0] - 0.25) < 0.003, "nota fuori tempo: la prima parola cade sul passo successivo");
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
        p.aiKey = "bad"; p.writeScript(); waitIdle (p);
        check (p.script.text.isNotEmpty() && p.statusIsError(), "scrittore AI non disponibile: ripiega sullo scrittore interno");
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
            check (! mb.toString().contains ("good") && ! mb.toString().contains ("creator"), "la chiave non finisce nel progetto");
        }

        // cancellazione di un take
        { const int before = p.takes.size(); p.deleteTake (0); check (p.takes.size() == before - 1 && p.currentTake() != nullptr, "cancellazione di un take"); }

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
                savePng (*ed, outDir.getChildFile ("ui_setup.png"));
                te->testOpen (0);
                // giapponese: i caratteri devono vedersi (non quadratini) nel testo e sotto la forma d'onda
                p.script.language = 3; p.script.word = "time"; p.writeScript(); waitIdle (p);
                p.talk(); waitIdle (p); p.selectTake (p.takes.size() - 1);
                te->testOpen (4); pump (400);
                savePng (*ed, outDir.getChildFile ("ui_japanese_zoom.png"));
                te->testOpen (0); p.script.language = 0;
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
        p.setPlayHead (nullptr);
    }

    std::cout << "\n" << (fails == 0 ? "TUTTE LE PROVE SUPERATE" : ("PROVE FALLITE: " + juce::String (fails)).toStdString()) << std::endl;
    return fails == 0 ? 0 : 1;
}
