#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace ttm;

//======================================================================================
juce::AudioProcessorValueTreeState::ParameterLayout ttm::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto F = [&] (const char* pid, const char* name, NormalisableRange<float> r, float def)
    { p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { pid, 1 }, name, r, def)); };
    auto C = [&] (const char* pid, const char* name, const StringArray& ch, int def)
    { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { pid, 1 }, name, ch, def)); };
    auto B = [&] (const char* pid, const char* name, bool def)
    { p.push_back (std::make_unique<AudioParameterBool> (ParameterID { pid, 1 }, name, def)); };
    auto logRange = [] (float a, float b, float centre) { NormalisableRange<float> r (a, b); r.setSkewForCentre (centre); return r; };

    C (id::mode, "Mode", modeNames(), 1);
    F (id::pitch, "Pitch", { -24.0f, 24.0f, 1.0f }, 0.0f);
    F (id::start, "Start", { 0.0f, 1.0f }, 0.0f);
    F (id::end, "End", { 0.0f, 1.0f }, 1.0f);
    B (id::reverse, "Reverse", false);
    C (id::slicePlay, "Slice Playback", slicePlayNames(), 0);
    F (id::attack, "Attack", logRange (0.5f, 200.0f, 12.0f), 1.5f);
    F (id::release, "Release", logRange (5.0f, 3000.0f, 250.0f), 80.0f);

    C (id::pattern, "Flow Pattern", ttm::patternNames(), 0);
    C (id::rate, "Flow Rate", rateNames(), 1);
    F (id::swing, "Flow Swing", { 0.0f, 1.0f }, 0.0f);
    F (id::gate, "Flow Gate", { 0.1f, 2.0f }, 1.0f);
    C (id::breath, "Flow Breath", breathNames(), 0);
    F (id::accent, "Flow Accent", { 0.0f, 1.0f }, 0.35f);
    B (id::flowLoop, "Flow Loop", false);
    C (id::unit, "Flow Unit", unitNames(), 0);
    B (id::fit, "Flow Whole Words", true);
    F (id::fluid, "Flow Fluid", { 0.0f, 1.0f }, 0.45f);
    B (id::stretch, "Sing Stretch", false);
    B (id::tune, "Sing Tune", false);
    C (id::tuneKey, "Sing Key", scale::keyNames(), 9);
    C (id::tuneScale, "Sing Scale", scale::names(), 6);
    F (id::tuneLock, "Sing Lock", { 0.0f, 1.0f }, 0.7f);
    F (id::formant, "Sing Formant", { -7.0f, 7.0f }, 0.0f);
    B (id::melodyOn, "Sing Melody", false);

    F (id::loCut, "Low Cut", logRange (20.0f, 2000.0f, 250.0f), 45.0f);
    F (id::hiCut, "High Cut", logRange (800.0f, 20000.0f, 5000.0f), 11000.0f);
    F (id::grit, "Grit", { 0.0f, 1.0f }, 0.0f);
    F (id::drive, "Drive", { 0.0f, 1.0f }, 0.22f);
    F (id::wobble, "Wobble", { 0.0f, 1.0f }, 0.16f);
    F (id::squash, "Squash", { 0.0f, 1.0f }, 0.25f);
    F (id::noise, "Noise", { 0.0f, 1.0f }, 0.22f);
    C (id::noiseType, "Noise Type", noiseNames(), 0);
    F (id::echo, "Echo", { 0.0f, 1.0f }, 0.0f);
    C (id::echoDiv, "Echo Time", echoDivNames(), 3);
    F (id::echoFb, "Echo Feedback", { 0.0f, 0.92f }, 0.35f);
    F (id::space, "Space", { 0.0f, 1.0f }, 0.06f);
    F (id::size, "Space Size", { 0.0f, 1.0f }, 0.35f);
    F (id::out, "Output", { -24.0f, 12.0f, 0.1f }, 0.0f);
    return { p.begin(), p.end() };
}

const Character* ttm::characterTable (int& count)
{
    //   name                 lo    hi      grit  drive wob   squash noise type  echo  div  fb    space size
    static const Character c[] = {
        { "CLEAN",            20,   20000,  0.00f,0.00f,0.00f,0.00f, 0.00f, 0,   0.00f, 3, 0.35f,0.00f,0.50f },
        { "TAPE",             45,   11000,  0.00f,0.22f,0.16f,0.25f, 0.22f, 0,   0.00f, 3, 0.35f,0.06f,0.35f },
        { "CASSETTE",         90,   7000,   0.05f,0.32f,0.38f,0.35f, 0.40f, 0,   0.00f, 3, 0.35f,0.00f,0.40f },
        { "PIRATE FM",        160,  6500,   0.00f,0.45f,0.08f,0.75f, 0.35f, 2,   0.00f, 3, 0.30f,0.05f,0.30f },
        { "AM RADIO",         320,  3400,   0.08f,0.55f,0.12f,0.80f, 0.55f, 2,   0.00f, 3, 0.30f,0.00f,0.30f },
        { "TELEPHONE",        420,  3000,   0.15f,0.40f,0.00f,0.60f, 0.15f, 0,   0.00f, 3, 0.30f,0.00f,0.30f },
        { "ANSWERING MACHINE",300,  3600,   0.30f,0.35f,0.30f,0.50f, 0.40f, 0,   0.00f, 3, 0.30f,0.10f,0.25f },
        { "MEGAPHONE",        500,  4200,   0.00f,0.80f,0.00f,0.70f, 0.10f, 0,   0.12f, 0, 0.20f,0.12f,0.45f },
        { "CHURCH",           80,   9000,   0.00f,0.15f,0.05f,0.30f, 0.12f, 0,   0.00f, 3, 0.30f,0.42f,0.85f },
        { "BASEMENT",         60,   7500,   0.00f,0.30f,0.08f,0.45f, 0.18f, 0,   0.10f, 2, 0.25f,0.28f,0.40f },
        { "DUSTY 12\"",       55,   9500,   0.10f,0.28f,0.14f,0.40f, 0.50f, 1,   0.00f, 3, 0.30f,0.08f,0.40f },
        { "SP-12",            40,   12000,  0.18f,0.25f,0.00f,0.35f, 0.10f, 1,   0.00f, 3, 0.30f,0.00f,0.40f },
        { "VHS",              110,  5500,   0.06f,0.38f,0.48f,0.45f, 0.45f, 0,   0.00f, 3, 0.30f,0.10f,0.35f },
        { "DUB PLATE",        70,   6000,   0.05f,0.40f,0.12f,0.50f, 0.30f, 1,   0.38f, 3, 0.62f,0.22f,0.60f },
        { "NIGHT BUS",        200,  4800,   0.00f,0.30f,0.20f,0.55f, 0.30f, 2,   0.18f, 4, 0.45f,0.30f,0.70f },
    };
    count = (int) (sizeof (c) / sizeof (c[0]));
    return c;
}

//======================================================================================
TalkProcessor::TalkProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", ttm::createLayout())
{
    eleven.log = [this] (const juce::String& s) { addLog (s); };
    loadSettings();
    if (elevenKey.isNotEmpty()) { refreshAccount(); refreshVoices(); }
}

TalkProcessor::~TalkProcessor()
{
    eleven.cancel();
    pool.removeAllJobs (true, 10000);
    masterReference.clear();
    engine.setTake (nullptr);
    previewEngine.setTake (nullptr);
}

//======================================================================================
void TalkProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    previewEngine.prepare (sampleRate);
    fx.prepare (sampleRate, samplesPerBlock);
    previewBuf.setSize (2, juce::jmax (64, samplesPerBlock));
}

PlaySettings TalkProcessor::readPlaySettings() const
{
    PlaySettings s;
    s.mode     = (int) pv (id::mode)->load();
    s.pitch    = pv (id::pitch)->load();
    s.start    = pv (id::start)->load();
    s.end      = pv (id::end)->load();
    if (s.end < s.start + 0.005f) { s.start = 0.0f; s.end = 1.0f; }
    s.reverse  = pv (id::reverse)->load() > 0.5f;
    s.slicePlay= (int) pv (id::slicePlay)->load();
    s.attackMs = pv (id::attack)->load();
    s.releaseMs= pv (id::release)->load();
    s.pattern  = (int) pv (id::pattern)->load();
    s.rate     = (int) pv (id::rate)->load();
    s.swing    = pv (id::swing)->load();
    s.gate     = pv (id::gate)->load();
    s.breath   = (int) pv (id::breath)->load();
    s.accent   = pv (id::accent)->load();
    s.loop     = pv (id::flowLoop)->load() > 0.5f;
    s.unit     = (int) pv (id::unit)->load();
    s.fit      = pv (id::fit)->load() > 0.5f;
    s.fluid    = pv (id::fluid)->load();
    s.stretch  = pv (id::stretch)->load() > 0.5f;
    s.tune     = pv (id::tune)->load() > 0.5f;
    s.key      = (int) pv (id::tuneKey)->load();
    s.scale    = (int) pv (id::tuneScale)->load();
    s.lock     = pv (id::tuneLock)->load();
    s.formant  = pv (id::formant)->load();
    s.melody   = pv (id::melodyOn)->load() > 0.5f;
    return s;
}

FxParams TalkProcessor::readFxParams() const
{
    FxParams f;
    f.loCut = pv (id::loCut)->load();   f.hiCut = pv (id::hiCut)->load();
    f.grit = pv (id::grit)->load();     f.drive = pv (id::drive)->load();
    f.wobble = pv (id::wobble)->load(); f.squash = pv (id::squash)->load();
    f.noise = pv (id::noise)->load();   f.noiseType = (int) pv (id::noiseType)->load();
    f.echo = pv (id::echo)->load();     f.echoDiv = (int) pv (id::echoDiv)->load();
    f.echoFb = pv (id::echoFb)->load(); f.space = pv (id::space)->load();
    f.size = pv (id::size)->load();     f.outDb = pv (id::out)->load();
    f.bpm = hostBpm.load();
    return f;
}

void TalkProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() < 2 || n == 0) return;

    Transport tr;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())          tr.bpm = *b;
            if (auto q = pos->getPpqPosition())  tr.ppq = *q;
            tr.playing = pos->getIsPlaying();
            if (auto ts = pos->getTimeSignature())
                tr.barBeats = juce::jlimit (1.0, 16.0, (double) ts->numerator * 4.0 / (double) juce::jmax (1, ts->denominator));
        }
    hostBpm.store (tr.bpm);

    const auto ps = readPlaySettings();
    auto fp = readFxParams();
    fp.bpm = tr.bpm;

    engine.process (buffer, midi, tr, ps);
    fx.process (buffer, fp);

    // anteprima delle voci: passa pulita, fuori dal carattere
    if (n <= previewBuf.getNumSamples())
    {
        juce::AudioBuffer<float> view (previewBuf.getArrayOfWritePointers(), 2, n);
        view.clear();
        PlaySettings pp; pp.mode = modeOneShot;
        juce::MidiBuffer none;
        Transport still;
        previewEngine.process (view, none, still, pp);
        buffer.addFrom (0, 0, view, 0, 0, n, 0.8f);
        buffer.addFrom (1, 0, view, 1, 0, n, 0.8f);
    }

    const float pk = juce::jmax (buffer.getMagnitude (0, 0, n), buffer.getMagnitude (1, 0, n));
    outLevel.store (juce::jmax (pk, outLevel.load() * 0.92f));
}

//======================================================================================
void TalkProcessor::setParam (const char* paramId, float value)
{
    if (auto* prm = apvts.getParameter (paramId))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (value));
        prm->endChangeGesture();
    }
}

float TalkProcessor::getParam (const char* paramId) const
{
    if (auto* v = apvts.getRawParameterValue (paramId)) return v->load();
    return 0.0f;
}

void TalkProcessor::applyCharacter (int index)
{
    int n; auto* tab = characterTable (n);
    characterIndex = juce::jlimit (0, n - 1, index);
    const auto& c = tab[characterIndex];
    setParam (id::loCut, c.loCut);   setParam (id::hiCut, c.hiCut);
    setParam (id::grit, c.grit);     setParam (id::drive, c.drive);
    setParam (id::wobble, c.wobble); setParam (id::squash, c.squash);
    setParam (id::noise, c.noise);   setParam (id::noiseType, (float) c.noiseType);
    setParam (id::echo, c.echo);     setParam (id::echoDiv, (float) c.echoDiv);
    setParam (id::echoFb, c.echoFb); setParam (id::space, c.space);
    setParam (id::size, c.size);
    changed();
}

//======================================================================================
static juce::PropertiesFile::Options settingsOptions()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "TALKTOME";
    o.filenameSuffix = ".settings";
    o.folderName = juce::String ("Black Loops") + juce::File::getSeparatorString() + "TALKTOME";
    o.osxLibrarySubFolder = "Application Support";
    o.commonToAllUsers = false;
    o.ignoreCaseOfKeyNames = true;
    return o;
}

// per le prove il file può stare altrove (così non si tocca quello vero)
static juce::File settingsFile()
{
    const auto env = juce::SystemStats::getEnvironmentVariable ("TALKTOME_SETTINGS", {});
    return env.isNotEmpty() ? juce::File (env) : settingsOptions().getDefaultFile();
}

void TalkProcessor::loadSettings()
{
    juce::PropertiesFile pf (settingsFile(), settingsOptions());
    elevenKey   = pf.getValue ("elevenKey").trim();
    aiKey       = pf.getValue ("aiKey").trim();
    aiModel     = pf.getValue ("aiModel", "claude-sonnet-5-5");
    voiceModel  = pf.getValue ("voiceModel", "eleven_v4");
    takesFolder = pf.getValue ("takesFolder");
    aiTestedSig = pf.getValue ("aiTested");
    aiOk = aiKey.isNotEmpty() && aiTestedSig == aiSignature();
    // per le prove: la chiave può arrivare dall'ambiente
    auto envKey = juce::SystemStats::getEnvironmentVariable ("TALKTOME_KEY", {});
    if (envKey.isNotEmpty()) elevenKey = envKey;
    eleven.setKey (elevenKey);
}

void TalkProcessor::saveSettings()
{
    juce::PropertiesFile pf (settingsFile(), settingsOptions());
    pf.setValue ("elevenKey", elevenKey.trim());
    pf.setValue ("aiKey", aiKey.trim());
    pf.setValue ("aiModel", aiModel);
    pf.setValue ("voiceModel", voiceModel);
    pf.setValue ("takesFolder", takesFolder);
    pf.setValue ("aiTested", aiTestedSig);
    pf.saveIfNeeded();
    eleven.setKey (elevenKey);
}

juce::String TalkProcessor::aiSignature() const
{
    return juce::String::toHexString ((aiKey.trim() + "|" + aiModel.trim()).hashCode64());
}

void TalkProcessor::aiSettingsChanged()
{
    const bool ok = aiKey.isNotEmpty() && aiTestedSig == aiSignature();
    if (ok != aiOk || aiKey.isEmpty()) { aiOk = ok; aiCheck = {}; }
    if (aiKey.isEmpty()) script.useAi = false;
    changed();
}

void TalkProcessor::checkAi (bool force)
{
    if (aiKey.isEmpty()) { aiOk = false; aiCheck = {}; changed(); return; }
    const auto sig = aiSignature();
    if (! force && sig == aiTestedSig) { aiOk = true; changed(); return; }
    if (aiChecking) return;
    aiChecking = true; aiOk = false; aiCheck = {};
    const auto key = aiKey, model = aiModel;
    juce::WeakReference<TalkProcessor> weak (this);
    runJob ([this, weak, key, model, sig, force]
    {
        juce::String err;
        const bool ok = eleven.aiTest (key, model, err);
        juce::MessageManager::callAsync ([weak, ok, err, sig, model, force]
        {
            if (weak == nullptr) return;
            auto& p = *weak;
            p.aiChecking = false;
            if (p.aiSignature() != sig) { p.changed(); return; }          // nel frattempo chiave o modello sono cambiati
            const bool isNew = p.aiTestedSig != sig;
            p.aiOk = ok;
            if (ok)
            {
                p.aiTestedSig = sig; p.aiCheck = {};
                if (isNew || force) p.script.useAi = true;                 // chiave appena provata e buona: l'AI si accende da sola
                p.saveSettings();
                p.setStatus ("AI writer connected (" + model + ")." + (p.script.useAi ? juce::String (" The AI button is ON: press WRITE.") : juce::String (" Press AI next to WRITE to use it.")));
            }
            else
            {
                p.aiCheck = err;
                p.setStatus ("AI writer not connected: " + err, true);
            }
            p.changed();
        });
    });
}

juce::File TalkProcessor::getTakesFolder() const
{
    if (takesFolder.isNotEmpty() && juce::File::isAbsolutePath (takesFolder)) return juce::File (takesFolder);
    return TakeStore::defaultFolder();
}

//======================================================================================
void TalkProcessor::setStatus (const juce::String& s, bool isError)
{
    { const juce::ScopedLock sl (statusLock); status = s; }
    statusError.store (isError);
    if (isError) addLog ("! " + s);
    changed();
}

void TalkProcessor::addLog (const juce::String& s)
{
    const juce::ScopedLock sl (statusLock);
    logLines.add (juce::Time::getCurrentTime().toString (false, true, true, true) + "  " + s);
    while (logLines.size() > 200) logLines.remove (0);
}

void TalkProcessor::runJob (std::function<void()> job)
{
    ++jobsQueued;
    working.store (true);
    changed();
    pool.addJob ([this, job = std::move (job)]
    {
        job();
        if (--jobsQueued <= 0) { jobsQueued.store (0); working.store (false); }
        changed();
    });
}

void TalkProcessor::housekeeping()
{
    const auto now = juce::Time::currentTimeMillis();
    retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (const Retired& r) { return now - r.when > 3000; }), retired.end());
    retiredScores.erase (std::remove_if (retiredScores.begin(), retiredScores.end(), [now] (const RetiredScore& r) { return now - r.when > 3000; }), retiredScores.end());
}

void TalkProcessor::swapEngineTake (Take::Ptr t)
{
    housekeeping();
    if (engineTake != nullptr) retired.push_back ({ engineTake, juce::Time::currentTimeMillis() });
    if (t != nullptr) ensureSing (*t);                     // altezza, periodi e sillabe: prima che il motore lo veda
    engineTake = t;
    engine.setTake (t.get());
    rebuildScore();
}

//======================================================================================
// MELODY
//======================================================================================
void TalkProcessor::rebuildScore()
{
    housekeeping();
    SingScore::Ptr sc;
    if (melody != nullptr && engineTake != nullptr && engineTake->pitch != nullptr)
        sc = buildScore (*engineTake, *melody, fit);
    if (sc != nullptr && sc->events.empty()) sc = nullptr;
    if (engineScore != nullptr) retiredScores.push_back ({ engineScore, juce::Time::currentTimeMillis() });
    engineScore = sc;
    engine.setScore (sc.get());
}

void TalkProcessor::importMelody (const juce::File& f)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (f));
    if (rd == nullptr || rd->lengthInSamples < 2000) { setStatus ("Could not read " + f.getFileName() + " as a melody.", true); return; }
    const int n = (int) std::min<juce::int64> (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 90.0));     // al massimo un minuto e mezzo
    juce::AudioBuffer<float> buf ((int) juce::jmax (1u, rd->numChannels), n);
    rd->read (&buf, 0, n, 0, true, true);
    juce::AudioBuffer<float> mono (1, n);
    mono.clear();
    for (int c = 0; c < buf.getNumChannels(); ++c) mono.addFrom (0, 0, buf, c, 0, n, 1.0f / (float) buf.getNumChannels());
    juce::String rep;
    auto m = melodyFromAudio (mono, rd->sampleRate, hostBpm.load(), melody != nullptr ? melody->rhythm : 0, rep);
    if (m == nullptr) { setStatus (rep, true); return; }
    m->name = f.getFileNameWithoutExtension();
    melody = m;
    setParam (id::melodyOn, 1.0f);
    script.meter = true;                       // d'ora in poi WRITE conta le sillabe sulle note della melodia
    rebuildScore();
    setStatus ("Melody: " + rep + " MELODY and METER are ON: pick FLOW and hold a key. WRITE now counts one syllable per note.");
    changed();
}

void TalkProcessor::clearMelody()
{
    melody = nullptr;
    setParam (id::melodyOn, 0.0f);
    rebuildScore();
    setStatus ("Melody removed.");
    changed();
}

void TalkProcessor::simplifyMelody()
{
    if (melody == nullptr) return;
    Melody::Ptr m = new Melody (*melody);                 // una copia nuova: quella vecchia può essere ancora in lettura
    if (! m->mergeShortest()) { setStatus ("The melody is already down to two notes."); return; }
    melody = m;
    rebuildScore();
    setStatus ("Melody: shortest note merged into its neighbour. " + m->describe() + ".");
    changed();
}

void TalkProcessor::restoreMelody()
{
    if (melody == nullptr) return;
    Melody::Ptr m = new Melody (*melody);
    if (! m->restoreRecognised()) { setStatus ("The melody is as it was recognised."); return; }
    melody = m;
    rebuildScore();
    setStatus ("Melody back as recognised. " + m->describe() + ".");
    changed();
}

void TalkProcessor::setMelodyRhythm (int mode)
{
    if (melody == nullptr) return;
    // una copia nuova: quella vecchia può essere ancora in lettura
    Melody::Ptr m = new Melody (*melody);
    m->layout (hostBpm.load(), mode);
    melody = m;
    rebuildScore();
    setStatus ("Melody rhythm: " + rhythmNames()[m->rhythm] + ". " + m->describe() + ".");
    changed();
}

void TalkProcessor::setFit (int f)
{
    fit = juce::jlimit (0, fitNames().size() - 1, f);
    rebuildScore();
    static const char* const hint[] = { "one syllable on each note, in a row",
                                        "each phrase of the text on a phrase of the melody; the last vowel holds the extra notes",
                                        "each phrase on a phrase; the longest vowels hold the extra notes",
                                        "one word on each note" };
    setStatus (juce::String ("Fit: ") + fitNames()[fit] + " = " + hint[fit] + ".");
    changed();
}

std::vector<int> TalkProcessor::meterTargets() const
{
    if (melody != nullptr && getParam (id::melodyOn) > 0.5f) return melody->notesPerPhrase();
    // senza melodia: i colpi di ogni battuta della metrica scelta (le metriche "naturali" non hanno colpi fissi: otto)
    const auto shape = patternShape();
    if (shape.isEmpty()) return { 8 };
    std::vector<int> out;
    for (auto& bar : shape) out.push_back (juce::jmax (2, juce::StringArray::fromTokens (bar, " ", "").size()));
    return out;
}

juce::StringArray TalkProcessor::patternShape() const
{
    // per ogni battuta della metrica: i colpi in fila, S = pallino grande (forte), w = pallino piccolo (debole)
    juce::StringArray out;
    const auto& pat = pattern ((int) getParam (id::pattern));
    if (pat.natural || pat.steps == nullptr) return out;
    const int len = (int) std::strlen (pat.steps), spb = juce::jmax (1, pat.stepsPerBar);
    for (int b = 0; b * spb < len; ++b)
    {
        juce::String bar;
        for (int i = b * spb; i < juce::jmin (len, (b + 1) * spb); ++i)
            if (pat.steps[i] == 'X') bar << "S "; else if (pat.steps[i] == 'x') bar << "w ";
        if (bar.isNotEmpty()) out.add (bar.trim());
    }
    return out;
}

juce::String TalkProcessor::meterHint() const
{
    auto t = meterTargets();
    juce::StringArray a; for (size_t i = 0; i < t.size() && i < 8; ++i) a.add (juce::String (t[i]));
    return a.joinIntoString (" / ");
}

//======================================================================================
void TalkProcessor::refreshAccount()
{
    if (elevenKey.isEmpty()) return;
    eleven.setKey (elevenKey);
    juce::WeakReference<TalkProcessor> weak (this);
    runJob ([this, weak]
    {
        auto acc = eleven.account();
        juce::MessageManager::callAsync ([weak, acc]
        {
            if (weak == nullptr) return;
            weak->account = acc;
            if (! acc.ok) weak->setStatus ("ElevenLabs: " + acc.error, true);
            weak->changed();
        });
    });
}

void TalkProcessor::refreshVoices()
{
    if (elevenKey.isEmpty()) return;
    eleven.setKey (elevenKey);
    juce::WeakReference<TalkProcessor> weak (this);
    runJob ([this, weak]
    {
        juce::String err;
        auto list = eleven.myVoices (err);
        juce::MessageManager::callAsync ([weak, list, err]
        {
            if (weak == nullptr) return;
            if (err.isEmpty()) weak->myVoices = list;
            if (! weak->voiceA.isValid() && ! list.empty()) weak->voiceA = list.front();
            if (! weak->voiceB.isValid() && list.size() > 1) weak->voiceB = list[1];
            weak->changed();
        });
    });
}

void TalkProcessor::searchLibrary (const juce::String& query, const juce::String& gender, const juce::String& age,
                                   const juce::String& language, int page, const juce::String& fallback)
{
    if (elevenKey.isEmpty()) { setStatus ("Add your ElevenLabs key in SETUP first.", true); return; }
    eleven.setKey (elevenKey);
    juce::WeakReference<TalkProcessor> weak (this);
    runJob ([this, weak, query, gender, age, language, page, fallback]
    {
        juce::String err; bool more = false;
        auto list = eleven.searchLibrary (query, gender, age, language, page, more, err);
        if (page == 0 && list.size() < 5 && fallback.isNotEmpty() && err.isEmpty())
        {
            // poche voci con le parole precise: si aggiungono quelle della ricerca più larga
            juce::String err2; bool more2 = false;
            auto extra = eleven.searchLibrary (fallback, gender, {}, language, 0, more2, err2);
            for (auto& v : extra)
            {
                bool dup = false; for (auto& x : list) dup = dup || x.id == v.id;
                if (! dup) list.push_back (v);
            }
        }
        juce::MessageManager::callAsync ([weak, list, err, more, page]
        {
            if (weak == nullptr) return;
            if (page == 0) weak->libraryResults = list;
            else           weak->libraryResults.insert (weak->libraryResults.end(), list.begin(), list.end());
            weak->libraryHasMore = more;
            weak->libraryError = err;
            weak->changed();
        });
    });
}

void TalkProcessor::previewVoice (const VoiceInfo& v)
{
    if (v.previewUrl.isEmpty()) { setStatus ("This voice has no preview.", true); return; }
    juce::WeakReference<TalkProcessor> weak (this);
    const auto url = v.previewUrl;
    runJob ([this, weak, url]
    {
        juce::String err;
        auto data = eleven.download (url, err);
        Take::Ptr t;
        if (data.getSize() > 256)
        {
            t = new Take();
            double sr = 44100.0;
            if (audio::decode (data, "mp3", t->audio, sr, err)) { audio::resample (t->audio, sr, 48000.0); t->sampleRate = 48000.0; }
            else t = nullptr;
        }
        juce::MessageManager::callAsync ([weak, t, err]
        {
            if (weak == nullptr) return;
            if (t == nullptr) { weak->setStatus ("Could not play the preview. " + err, true); return; }
            weak->housekeeping();
            if (weak->previewTake != nullptr) weak->retired.push_back ({ weak->previewTake, juce::Time::currentTimeMillis() });
            weak->previewTake = t;
            weak->previewEngine.setTake (t.get());
            weak->previewEngine.audition (true);
        });
    });
}

void TalkProcessor::stopPreview() { previewEngine.audition (false); }

//======================================================================================
void TalkProcessor::writeScript()
{
    WriterRequest rq;
    rq.word = script.word; rq.style = script.style; rq.mood = script.mood; rq.length = script.length; rq.language = script.language;
    if (script.meter) rq.meter = meterTargets();
    rq.seed = juce::Random::getSystemRandom().nextInt64();

    // il pezzo, per lo scrittore AI: quello che ha raccontato l'utente e quello che il plugin sa già
    const bool melOn = melody != nullptr && getParam (id::melodyOn) > 0.5f;
    rq.brief = script.brief.trim();
    rq.bpm = hostBpm.load();
    rq.sung = melOn || getParam (id::tune) > 0.5f || getParam (id::stretch) > 0.5f || script.chant;
    if (getParam (id::tune) > 0.5f && (int) getParam (id::tuneScale) >= 1)
        rq.keyScale = scale::keyNames()[(int) getParam (id::tuneKey)] + " " + scale::names()[(int) getParam (id::tuneScale)];
    if (melOn) rq.melodyShape = melody->phraseShapes();
    else if ((int) getParam (id::mode) == modeFlow) { rq.patternName = pattern ((int) getParam (id::pattern)).name; rq.patternShape = patternShape(); }

    if (script.useAi && aiKey.isNotEmpty())
    {
        if (isWorking()) return;
        setStatus (rq.meter.empty() ? "Claude is writing..." : "Claude is writing and counting the syllables (this takes a little longer)...");
        const bool forFlow = (int) getParam (id::mode) == modeFlow && ! melOn;
        const auto patName = juce::String (pattern ((int) getParam (id::pattern)).name);
        const auto key = aiKey, model = aiModel;
        const auto hint = meterHint();
        juce::WeakReference<TalkProcessor> weak (this);
        runJob ([this, weak, rq, forFlow, patName, key, model, hint]
        {
            juce::String err;
            // con la metrica c'è da contare: un po' più di ragionamento
            const juce::String effort = rq.meter.empty() ? "low" : "medium";
            const auto sys = Writer::aiSystemPrompt (rq.language);
            const auto first = Writer::aiUserPrompt (rq, forFlow, patName);
            auto text = Writer::tidy (eleven.aiWrite (key, model, sys, first, err, effort));
            int fixedLines = 0;
            if (text.isNotEmpty() && ! rq.meter.empty())
            {
                // le righe fuori metrica (contate come le conta il plugin) tornano indietro una volta per essere riscritte
                const auto misses = Writer::meterMisses (text, rq);
                if (! misses.empty())
                {
                    juce::String err2;
                    const auto again = Writer::tidy (eleven.aiWrite (key, model, sys, Writer::aiFixPrompt (first, text, misses), err2, effort));
                    if (again.isNotEmpty())
                    {
                        const auto left = Writer::meterMisses (again, rq);
                        if (left.size() < misses.size()) { fixedLines = (int) (misses.size() - left.size()); text = again; }
                    }
                }
            }
            const bool failed = text.isEmpty();
            if (failed) text = Writer::write (rq);
            juce::MessageManager::callAsync ([weak, text, failed, err, rq, hint, fixedLines]
            {
                if (weak == nullptr) return;
                auto& p = *weak;
                p.script.text = text;
                p.script.intensity = Writer::moodIntensity (rq.mood);
                if (failed) { p.aiCheck = err; p.setStatus ("Claude did not write this one, so the built-in writer did. " + err, true); }
                else
                {
                    if (! p.aiOk) { p.aiOk = true; p.aiCheck = {}; p.aiTestedSig = p.aiSignature(); p.saveSettings(); }
                    juce::String st = "Written by Claude";
                    if (rq.brief.isNotEmpty()) st << " for your track";
                    if (! rq.meter.empty())
                        st << ". Syllables per line " << Writer::syllableCounts (text, rq.language) << " (wanted " << hint << ")"
                           << (fixedLines > 0 ? ", " + juce::String (fixedLines) + (fixedLines == 1 ? " line" : " lines") + " corrected" : juce::String());
                    p.setStatus (st + ". Edit it if you like, then press TALK.");
                }
                p.changed();
            });
        });
        return;
    }

    script.text = Writer::write (rq);
    script.intensity = Writer::moodIntensity (rq.mood);
    const juce::String tail = rq.brief.isNotEmpty() ? " (Your TRACK notes are used only with AI on.)" : "";
    if (script.meter) setStatus ("Written in metre: syllables per line " + Writer::syllableCounts (script.text, script.language) + " (wanted " + meterHint() + "). Edit it if you like, then press TALK." + tail);
    else              setStatus ("Written. Edit it if you like, then press TALK." + tail);
}

static juce::String formatForTier (const juce::String& tier)
{
    const auto t = tier.toLowerCase();
    if (t.contains ("pro") || t.contains ("scale") || t.contains ("business") || t.contains ("enterprise")) return "pcm_44100";
    if (t.contains ("creator")) return "mp3_44100_192";
    return "mp3_44100_128";
}

int TalkProcessor::moveCut (int idx, bool isEnd, int ns)
{
    auto t = currentTake();
    if (t == nullptr || ! juce::isPositiveAndBelow (idx, (int) t->words.size())) return ns;
    auto& W = t->words;
    if (t->autoWords.empty()) t->autoWords = W;                    // la prima modifica: si conservano i tagli automatici
    const int minLen = (int) (0.010 * t->sampleRate);
    auto& w = W[(size_t) idx];
    if (! isEnd)
    {
        const int lo = idx > 0 ? W[(size_t) (idx - 1)].start + minLen : 0;
        const int hi = juce::jmax (lo, w.end - minLen);
        ns = juce::jlimit (lo, hi, ns);
        const bool joined = idx > 0 && std::abs (W[(size_t) (idx - 1)].end - w.start) < minLen;
        if (idx > 0 && (joined || W[(size_t) (idx - 1)].end > ns)) W[(size_t) (idx - 1)].end = ns;
        for (auto& p : t->phrases)
        {
            if (p.firstWord == idx) p.start = ns;
            if (p.lastWord == idx - 1 && (joined || p.end > ns)) p.end = ns;
        }
        w.start = ns;
    }
    else
    {
        const int lo = w.start + minLen;
        const int hi = idx + 1 < (int) W.size() ? W[(size_t) (idx + 1)].end - minLen : t->length();
        ns = juce::jlimit (lo, juce::jmax (lo, hi), ns);
        const bool joined = idx + 1 < (int) W.size() && std::abs (W[(size_t) (idx + 1)].start - w.end) < minLen;
        if (idx + 1 < (int) W.size() && (joined || W[(size_t) (idx + 1)].start < ns)) W[(size_t) (idx + 1)].start = ns;
        for (auto& p : t->phrases)
        {
            if (p.lastWord == idx) p.end = ns;
            if (p.firstWord == idx + 1 && (joined || p.start < ns)) p.start = ns;
        }
        w.end = ns;
    }
    for (auto& x : W) x.anchor = juce::jlimit (x.start, juce::jmax (x.start, x.end - 1), x.anchor);
    return ns;
}

void TalkProcessor::restoreCuts()
{
    auto t = currentTake();
    if (t == nullptr || t->autoWords.empty()) return;
    if (t->autoWords.size() != t->words.size()) return;
    // stesso numero di parole: si copiano i numeri al loro posto (nessuna riallocazione mentre il suono legge)
    for (size_t i = 0; i < t->words.size(); ++i) t->words[i] = t->autoWords[i];
    for (auto& p : t->phrases)
        if (juce::isPositiveAndBelow (p.firstWord, (int) t->words.size()) && juce::isPositiveAndBelow (p.lastWord, (int) t->words.size()))
        { p.start = t->words[(size_t) p.firstWord].start; p.end = t->words[(size_t) p.lastWord].end; }
    t->autoWords.clear();
    saveTakeMap();
    setStatus ("Automatic cuts restored.");
}

void TalkProcessor::saveTakeMap()
{
    auto t = currentTake();
    if (t == nullptr || ! t->file.existsAsFile()) return;
    t->file.withFileExtension ("json").replaceWithText (juce::JSON::toString (t->toJson()));
    if (t->pitch != nullptr) { buildSyllables (*t->pitch, *t); rebuildScore(); }      // i tagli sono cambiati: sillabe e partitura si rifanno
}

/** CHANT: chiede alla voce una lettura a cantilena. Il tag va sulla prima riga e poi ogni tre (costa caratteri). */
juce::String chantText (const juce::String& text)
{
    static const char* const tag = "chanting rhythmically, steady beat, every syllable even";
    juce::StringArray in; in.addLines (text);
    int n = 0;
    for (auto& l : in)
    {
        if (l.trim().isEmpty()) continue;
        if (n++ % 3 != 0) continue;
        auto t = l.trimStart();
        const auto low = t.toLowerCase();
        if (t.startsWithChar ('[') && t.containsChar (']'))
        {
            const int close = t.indexOfChar (']');
            if (! (low.substring (0, close).contains ("chant") || low.substring (0, close).contains ("rhythm") || low.substring (0, close).contains ("sing")))
                t = t.substring (0, close) + ", " + tag + t.substring (close);
        }
        else t = juce::String ("[") + tag + "] " + t;
        l = t;
    }
    return in.joinIntoString ("\n");
}

void TalkProcessor::talk()
{
    if (isWorking()) return;
    const auto text = script.text.trim();
    if (elevenKey.isEmpty())   { setStatus ("Add your ElevenLabs key in SETUP first.", true); return; }
    if (text.isEmpty())        { setStatus ("Nothing to say yet: press WRITE or type your own text.", true); return; }
    if (! voiceA.isValid())    { setStatus ("Choose a voice first (VOICES).", true); return; }
    eleven.setKey (elevenKey);

    // "A:" / "B:" a inizio riga = dialogo a due voci
    juce::StringArray raw; raw.addLines (text);
    bool dialogue = false;
    for (auto& l : raw) { auto t = l.trim(); if (t.startsWithIgnoreCase ("A:") || t.startsWithIgnoreCase ("B:")) dialogue = true; }

    const bool haveB = voiceB.isValid() && voiceB.id != voiceA.id;
    if (! dialogue && script.duo && haveB)
    {
        // voce B accesa ma testo senza A:/B: le righe si alternano (una riga sola: si alternano le frasi)
        juce::StringArray parts;
        for (auto& l : raw) if (l.trim().isNotEmpty()) parts.add (l.trim());
        if (parts.size() == 1)
        {
            juce::StringArray sent; juce::String cur;
            const auto one = parts[0];
            for (int i = 0; i < one.length(); ++i)
            {
                const auto c = one[i];
                cur << juce::String::charToString (c);
                const bool end = c == '.' || c == '?' || c == '!' || c == 0x3002 || c == 0xFF1F || c == 0xFF01;
                if (end && (i + 1 >= one.length() || one[i + 1] == ' ' || c > 0x7f)) { if (cur.trim().isNotEmpty()) sent.add (cur.trim()); cur.clear(); }
            }
            if (cur.trim().isNotEmpty()) sent.add (cur.trim());
            if (sent.size() > 1) parts = sent;
        }
        raw.clear();
        for (int i = 0; i < parts.size(); ++i) raw.add ((i % 2 == 0 ? "A: " : "B: ") + parts[i]);
        dialogue = parts.size() > 1;
    }

    SpeechRequest rq;
    if (dialogue && haveB)
    {
        bool speakerB = false;
        for (auto& l : raw)
        {
            auto t = l.trim();
            if (t.isEmpty()) continue;
            if (t.startsWithIgnoreCase ("A:"))      { speakerB = false; t = t.substring (2).trim(); }
            else if (t.startsWithIgnoreCase ("B:")) { speakerB = true;  t = t.substring (2).trim(); }
            if (t.isEmpty()) continue;
            const auto& v = speakerB ? voiceB : voiceA;
            if (! rq.lines.empty() && rq.lines.back().voice.id == v.id) rq.lines.back().text << "\n" << t;
            else rq.lines.push_back ({ v, t });
        }
    }
    else
    {
        juce::StringArray clean;
        for (auto& l : raw)
        {
            auto t = l.trim();
            if (t.startsWithIgnoreCase ("A:") || t.startsWithIgnoreCase ("B:")) t = t.substring (2).trim();
            if (t.isNotEmpty()) clean.add (t);
        }
        rq.lines.push_back ({ voiceA, clean.joinIntoString ("\n") });
    }
    if (rq.lines.empty()) { setStatus ("Nothing to say yet.", true); return; }
    if (script.chant) for (auto& l : rq.lines) l.text = chantText (l.text);

    rq.model = voiceModel;
    rq.format = formatForTier (account.tier);
    rq.stability = juce::jlimit (0.0f, 1.0f, 1.0f - script.intensity);

    const int count = juce::jlimit (1, 3, script.takesPerGo);
    const auto folder = getTakesFolder();
    auto baseName = script.word.trim().isNotEmpty() ? script.word.trim() : stripTags (text).substring (0, 24);
    const auto styleName = Writer::styleNames()[juce::jlimit (0, Writer::styleNames().size() - 1, script.style)];
    juce::String voiceNames = rq.lines.size() > 1 ? voiceA.name + " + " + voiceB.name : voiceA.name;

    int chars = 0; for (auto& l : rq.lines) chars += l.text.length();
    setStatus ("Talking... (" + juce::String (chars * count) + " characters)");
    juce::WeakReference<TalkProcessor> weak (this);

    runJob ([this, weak, rq, count, folder, baseName, styleName, voiceNames, text] () mutable
    {
        bool first = true;
        for (int k = 0; k < count; ++k)
        {
            rq.seed = (juce::int64) juce::Random::getSystemRandom().nextInt (0x7fffffff);
            auto res = eleven.speak (rq);
            if (! res.ok) { setStatus (res.error, true); break; }

            juce::String err;
            auto take = buildTake (res.audio, res.formatUsed, res.alignment.isValid() ? &res.alignment : nullptr, text, err);
            if (take == nullptr) { setStatus (err, true); break; }
            take->name = baseName + " " + styleName.toLowerCase();
            take->voiceName = voiceNames; take->model = res.modelUsed; take->style = styleName;
            juce::String saveErr;
            const bool saved = TakeStore::save (*take, folder, saveErr);
            if (! saved) addLog ("save: " + saveErr);

            // le voci di libreria aggiunte all'account cambiano id: aggiorno anche la richiesta per i take successivi
            for (auto& p : res.addedVoices)
                for (auto& l : rq.lines) if (l.voice.id == p.first) { l.voice.id = p.second; l.voice.shared = false; }

            const bool selectIt = first; first = false;
            const auto added = res.addedVoices;
            const int kk = k + 1;
            const bool timed = take->wordsFromAlignment;
            juce::MessageManager::callAsync ([weak, take, selectIt, added, kk, count, saved, saveErr, timed]
            {
                if (weak == nullptr) return;
                auto& p = *weak;
                for (auto& a : added)
                {
                    if (p.voiceA.id == a.first) { p.voiceA.id = a.second; p.voiceA.shared = false; }
                    if (p.voiceB.id == a.first) { p.voiceB.id = a.second; p.voiceB.shared = false; }
                }
                p.takes.add (take);
                if (selectIt) p.selectTake (p.takes.size() - 1);
                juce::String s = "Take " + juce::String (kk) + " of " + juce::String (count) + " ready";
                s << " (" << (int) take->words.size() << " words" << (timed ? "" : ", timing estimated") << ").";
                if (! saved) s << " Not saved to disk: " << saveErr;
                p.setStatus (s, ! saved);
            });
        }
        auto acc = eleven.account();
        juce::MessageManager::callAsync ([weak, acc] { if (weak != nullptr && acc.ok) { weak->account = acc; weak->changed(); } });
    });
}

//======================================================================================
void TalkProcessor::selectTake (int index)
{
    selectedTake = takes.isEmpty() ? -1 : juce::jlimit (0, takes.size() - 1, index);
    swapEngineTake (currentTake());
    changed();
}

void TalkProcessor::deleteTake (int index)
{
    if (! juce::isPositiveAndBelow (index, takes.size())) return;
    Take::Ptr t = takes[index];
    const bool wasSelected = (index == selectedTake);
    takes.remove (index);
    retired.push_back ({ t, juce::Time::currentTimeMillis() });
    if (t->file.existsAsFile())
    {
        t->file.withFileExtension ("json").moveToTrash();
        t->file.moveToTrash();
    }
    if (takes.isEmpty())            { selectedTake = -1; swapEngineTake (nullptr); }
    else
    {
        if (index < selectedTake) --selectedTake;
        selectedTake = juce::jlimit (0, takes.size() - 1, selectedTake);
        if (wasSelected) swapEngineTake (currentTake());
    }
    changed();
}

void TalkProcessor::importTake (const juce::File& wav)
{
    juce::WeakReference<TalkProcessor> weak (this);
    setStatus ("Loading " + wav.getFileName() + "...");
    runJob ([weak, wav]
    {
        auto t = TakeStore::load (wav);
        juce::MessageManager::callAsync ([weak, t, wav]
        {
            if (weak == nullptr) return;
            if (t == nullptr) { weak->setStatus ("Could not read " + wav.getFileName(), true); return; }
            weak->takes.add (t);
            weak->selectTake (weak->takes.size() - 1);
            weak->setStatus ("Loaded " + wav.getFileName() + " (" + juce::String ((int) t->words.size()) + " pieces found).");
        });
    });
}

void TalkProcessor::audition (bool start)
{
    engine.audition (start);
}

juce::File TalkProcessor::makeDragFile (juce::String& error)
{
    auto t = currentTake();
    if (t == nullptr) { error = "No take yet."; return {}; }
    auto ps = readPlaySettings();
    auto fp = readFxParams();
    const double bpm = juce::jlimit (40.0, 300.0, hostBpm.load());
    const bool flow = ps.mode == modeFlow;
    const bool untouched = std::abs (ps.pitch) < 0.01f && ps.start < 0.001f && ps.end > 0.999f && ! ps.reverse
                           && ! ps.tune && std::abs (ps.formant) < 0.02f;
    const bool sung = flow && ps.melody && engineScore != nullptr && melody != nullptr;

    if (! flow && ! dragWet && untouched && t->file.existsAsFile()) return t->file;

    if (! flow) ps.mode = modeOneShot;

    int n; auto* chars = characterTable (n);
    juce::String name = TakeStore::safeName (t->name);
    if (flow) name << "_FLOW_" << (sung ? juce::String ("MELODY") : TakeStore::safeName (pattern (ps.pattern).name)) << "_" << juce::String (bpm, 1).replace (".", "-") << "bpm";
    else      name << "_PRINT";
    if (dragWet) name << "_" << TakeStore::safeName (chars[juce::jlimit (0, n - 1, characterIndex)].name);

    // stesse regolazioni = stesso file: trascinare due volte la stessa cosa non riempie la cartella di doppioni
    juce::String sig;
    sig << t->id << "|" << ps.mode << "|" << ps.pitch << "|" << ps.start << "|" << ps.end << "|" << (int) ps.reverse << "|" << ps.attackMs << "|"
        << ps.pattern << "|" << ps.rate << "|" << ps.swing << "|" << ps.gate << "|" << ps.breath << "|" << ps.accent << "|" << ps.unit << "|" << (int) ps.fit << "|" << bpm << "|" << (int) dragWet;
    sig << "|" << ps.fluid << "|" << (int) ps.stretch << "|" << (int) ps.tune << "|" << ps.key << "|" << ps.scale << "|" << ps.lock << "|" << ps.formant;
    if (sung) sig << "|mel|" << fit << "|" << juce::JSON::toString (melody->toJson(), true).hashCode64();
    if (dragWet)
        sig << "|" << fp.loCut << "|" << fp.hiCut << "|" << fp.grit << "|" << fp.drive << "|" << fp.wobble << "|" << fp.squash << "|" << fp.noise << "|" << fp.noiseType
            << "|" << fp.echo << "|" << fp.echoDiv << "|" << fp.echoFb << "|" << fp.space << "|" << fp.size << "|" << fp.outDb;
    name << "_" << juce::String::toHexString ((int) (sig.hashCode64() & 0xffffff));
    auto f = getTakesFolder().getChildFile ("Prints").getChildFile (name + ".wav");
    if (f.existsAsFile() && f.getSize() > 1024) return f;

    ensureSing (*t);
    ttm::SingScore::Ptr score = sung ? engineScore : nullptr;          // tenuta viva per tutta la stampa
    auto buf = renderOffline (*t, ps, dragWet ? &fp : nullptr, bpm, 48000.0, score.get());
    if (! TakeStore::writeWav (f, buf, 48000.0, error)) return {};
    return f;
}

//======================================================================================
void TalkProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("TTM"), nullptr);
    juce::ValueTree x ("TTM");
    x.setProperty ("word", script.word, nullptr);     x.setProperty ("text", script.text, nullptr);
    x.setProperty ("style", script.style, nullptr);   x.setProperty ("mood", script.mood, nullptr);
    x.setProperty ("length", script.length, nullptr); x.setProperty ("takesPerGo", script.takesPerGo, nullptr);
    x.setProperty ("intensity", script.intensity, nullptr);
    x.setProperty ("useAi", script.useAi, nullptr);
    x.setProperty ("language", script.language, nullptr);
    x.setProperty ("duo", script.duo, nullptr);
    x.setProperty ("meter", script.meter, nullptr);
    x.setProperty ("brief", script.brief, nullptr);
    x.setProperty ("chant", script.chant, nullptr);
    x.setProperty ("fit", fit, nullptr);
    x.setProperty ("melody", melody != nullptr ? juce::JSON::toString (melody->toJson(), true) : juce::String(), nullptr);
    x.setProperty ("voiceA", juce::JSON::toString (voiceA.toVar(), true), nullptr);
    x.setProperty ("voiceB", juce::JSON::toString (voiceB.toVar(), true), nullptr);
    x.setProperty ("character", characterIndex, nullptr);
    x.setProperty ("dragWet", dragWet, nullptr);
    x.setProperty ("selected", selectedTake, nullptr);
    juce::StringArray files;
    for (auto* t : takes) if (t->file.existsAsFile()) files.add (t->file.getFullPathName());
    x.setProperty ("takes", files.joinIntoString ("\n"), nullptr);
    state.appendChild (x, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void TalkProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    if (! state.isValid()) return;
    auto x = state.getChildWithName ("TTM");
    apvts.replaceState (state);

    if (x.isValid())
    {
        script.word = x["word"].toString();        script.text = x["text"].toString();
        script.style = (int) x["style"];           script.mood = (int) x["mood"];
        script.length = x.hasProperty ("length") ? (int) x["length"] : 1;
        script.takesPerGo = juce::jlimit (1, 3, x.hasProperty ("takesPerGo") ? (int) x["takesPerGo"] : 1);
        script.intensity = x.hasProperty ("intensity") ? (float) x["intensity"] : 0.5f;
        script.useAi = (bool) x["useAi"];
        script.language = juce::jlimit (0, Writer::languageNames().size() - 1, (int) x["language"]);
        script.duo = (bool) x["duo"];
        script.meter = (bool) x["meter"];
        script.brief = x["brief"].toString();
        script.chant = (bool) x["chant"];
        fit = juce::jlimit (0, fitNames().size() - 1, x.hasProperty ("fit") ? (int) x["fit"] : 1);
        melody = Melody::fromJson (juce::JSON::parse (x["melody"].toString()));
        auto a = VoiceInfo::fromVar (juce::JSON::parse (x["voiceA"].toString()));
        auto b = VoiceInfo::fromVar (juce::JSON::parse (x["voiceB"].toString()));
        if (a.isValid()) voiceA = a;
        if (b.isValid()) voiceB = b;
        characterIndex = (int) x["character"];
        dragWet = x.hasProperty ("dragWet") ? (bool) x["dragWet"] : true;
        pendingTakeFiles.clear();
        pendingTakeFiles.addLines (x["takes"].toString());
        pendingTakeFiles.removeEmptyStrings();
        pendingSelected = (int) x["selected"];
    }

    if (juce::MessageManager::getInstance()->isThisTheMessageThread()) applyRestoredState();
    else
    {
        juce::WeakReference<TalkProcessor> weak (this);
        juce::MessageManager::callAsync ([weak] { if (weak != nullptr) weak->applyRestoredState(); });
    }
}

void TalkProcessor::applyRestoredState()
{
    takes.clear();
    for (auto& path : pendingTakeFiles)
        if (auto t = TakeStore::load (juce::File (path))) takes.add (t);
    pendingTakeFiles.clear();
    selectTake (pendingSelected);
    changed();
}

//======================================================================================
juce::AudioProcessorEditor* TalkProcessor::createEditor() { return new TalkEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TalkProcessor(); }
