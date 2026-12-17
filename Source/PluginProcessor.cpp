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

    // 0.5.0 (in coda: i parametri di prima restano al loro posto)
    F (id::feel, "Flow Feel", { 0.0f, 40.0f }, 0.0f);
    F (id::human, "Human", { 0.0f, 1.0f }, 0.25f);
    C (id::harmony, "Sing Harmony", harmonyNames(), 0);
    F (id::harmLevel, "Sing Harmony Level", { 0.0f, 1.0f }, 0.45f);
    B (id::dub, "Flow Dub Version", false);

    // 0.6.3: SPEED e WORD. La manopola è "a ottave": 100% sta al centro, metà corsa a sinistra = metà velocità
    auto speedRange = [] (float a, float b)
    {
        return NormalisableRange<float> (a, b,
                                         [] (float lo, float hi, float n) { return lo * std::pow (hi / lo, n); },
                                         [] (float lo, float hi, float v) { return std::log (jlimit (lo, hi, v) / lo) / std::log (hi / lo); });
    };
    auto percent = AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; })
                       .withValueFromStringFunction ([] (const String& t) { return t.retainCharacters ("0123456789.").getFloatValue() / 100.0f; });
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id::speed, 1 }, "Speed", speedRange (ttm::speed::allMin, ttm::speed::allMax), 1.0f, percent));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id::wordSpeed, 1 }, "Word Speed (the picked word)", speedRange (ttm::speed::wordMin, ttm::speed::wordMax), 1.0f, percent));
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
// i parametri che un profilo imposta: se cambiano fuori da un profilo, sono stati toccati a mano
static const char* const touchIds[] = {
    id::mode, id::pattern, id::unit, id::swing, id::gate, id::accent, id::fluid, id::feel, id::human,
    id::stretch, id::tune, id::tuneScale, id::tuneLock, id::harmony, id::harmLevel, id::dub, id::melodyOn,
    id::loCut, id::hiCut, id::grit, id::drive, id::wobble, id::squash, id::noise, id::noiseType,
    id::echo, id::echoDiv, id::echoFb, id::space, id::size
};

void TalkProcessor::TouchListener::parameterChanged (const juce::String& pid, float)
{
    if (owner.applying.load()) return;
    struct M { const char* id; Ctl c; };
    static const M map[] = {
        { id::mode, cMode }, { id::pattern, cPattern }, { id::unit, cUnit }, { id::swing, cSwing }, { id::gate, cGate },
        { id::accent, cAccent }, { id::fluid, cFluid }, { id::feel, cFeel }, { id::human, cHuman }, { id::stretch, cStretch },
        { id::tune, cTune }, { id::tuneScale, cScale }, { id::tuneLock, cLock }, { id::harmony, cHarmony },
        { id::harmLevel, cHarmony }, { id::dub, cDub }, { id::melodyOn, cMelody }
    };
    owner.dirtySinceStyle.store (true);
    for (auto& m : map) if (pid == m.id) { owner.touched[m.c].store (true); return; }
    owner.touched[cCharacter].store (true);                // gli altri parametri ascoltati sono quelli di CHARACTER
}

TalkProcessor::TalkProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", ttm::createLayout())
{
    for (auto& t : touched) t.store (false);
    softEndFor (0);                                        // la tabella delle chiusure piane si prepara qui, non mentre si suona
    customPtr.store (poolSteps (customSteps));
    customSoftPtr.store (poolSteps (softEndSteps (customSteps, 16)));
    for (auto* pid : touchIds) apvts.addParameterListener (pid, &touchListener);
    eleven.log = [this] (const juce::String& s) { addLog (s); };
    addLog (juce::String ("TALKTOME ") + TTM_VERSION);       // da un COPY LOG si vede subito quale versione sta girando
    loadSettings();
    // 0.6.4: con una chiave salvata l'AI parte accesa in ogni istanza nuova. Prima partiva spenta, e in un progetto
    // nuovo WRITE usava lo scrittore interno (che le note di TRACK non le legge) senza che si capisse.
    script.useAi = aiKey.isNotEmpty();
    addLog (aiKey.isEmpty() ? juce::String ("ai writer: no key saved") : juce::String (aiOk ? "ai writer: key saved and tried" : "ai writer: key saved, not tried yet"));
    addLog (juce::String ("ai writer: ") + (script.useAi ? "ON" : "OFF") + " in this instance");
    if (elevenKey.isNotEmpty()) { refreshAccount(); refreshVoices(); }
}

TalkProcessor::~TalkProcessor()
{
    eleven.cancel();
    pool.removeAllJobs (true, 10000);
    masterReference.clear();
    for (auto* pid : touchIds) apvts.removeParameterListener (pid, &touchListener);
    engine.setTake (nullptr);
    engine.setAdlib (nullptr);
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
    s.feelMs   = pv (id::feel)->load();
    s.human    = pv (id::human)->load();
    s.harmony  = (int) pv (id::harmony)->load();
    s.harmonyLevel = pv (id::harmLevel)->load();
    s.dub      = pv (id::dub)->load() > 0.5f;
    s.speed    = ttm::speed::all (pv (id::speed)->load());
    s.selWord  = selWord.load();
    s.wordSpeed= ttm::speed::word (pv (id::wordSpeed)->load());
    // il disegno: quello della tabella, oppure CUSTOM, oppure la sua versione con la chiusura piana
    const bool soft = softActive.load() && s.unit == 2;
    if (s.pattern == customPatternIndex()) s.stepsOverride = soft ? customSoftPtr.load() : customPtr.load();
    else if (soft)                         s.stepsOverride = softEndFor (s.pattern);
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
    f.dub = pv (id::dub)->load() > 0.5f && (int) pv (id::mode)->load() == modeFlow;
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
    myWords     = pf.getValue ("myWords");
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
    pf.setValue ("myWords", myWords);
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
    // un take (o una partitura) sostituito si libera quando sono passati tre secondi E il motore ha suonato almeno un
    // secondo di audio da allora: se l'audio è fermo le sue voci non hanno ancora smesso di leggerlo
    const auto mainDone = engine.processed(), prevDone = previewEngine.processed();
    retired.erase (std::remove_if (retired.begin(), retired.end(), [=] (const Retired& r)
                   { return now - r.when > 3000 && (r.preview ? prevDone : mainDone) - r.mark > 48000; }), retired.end());
    retiredScores.erase (std::remove_if (retiredScores.begin(), retiredScores.end(), [=] (const RetiredScore& r)
                   { return now - r.when > 3000 && mainDone - r.mark > 48000; }), retiredScores.end());
    updateSteps();
}

void TalkProcessor::retire (Take::Ptr t, bool preview)
{
    if (t != nullptr) retired.push_back ({ t, juce::Time::currentTimeMillis(), (preview ? previewEngine : engine).processed(), preview });
}

void TalkProcessor::swapEngineTake (Take::Ptr t)
{
    housekeeping();
    if (t != engineTake)
    {
        // la parola scelta (WORD) è del take che esce: quello che il comando dice adesso resta scritto lì
        if (commitWordSpeed()) saveTakeRates();
        selWord.store (-1);
    }
    retire (engineTake);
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
    if (engineScore != nullptr) retiredScores.push_back ({ engineScore, juce::Time::currentTimeMillis(), engine.processed() });
    engineScore = sc;
    engine.setScore (sc.get());

    // note troppo lunghe: una vocale si può tenere a lungo, ma oltre otto volte la sua durata si sente che è ferma
    longNotes = 0;
    if (sc != nullptr && engineTake != nullptr && engineTake->pitch != nullptr)
    {
        const auto& pm = *engineTake->pitch;
        const int count = pm.syllCount.load();
        const double secPerBeat = 60.0 / juce::jlimit (40.0, 300.0, hostBpm.load());
        for (size_t i = 0; i < sc->events.size(); ++i)
        {
            const auto& e = sc->events[i];
            if (e.syl < 0 || e.syl >= count) continue;
            double beats = e.len;
            for (size_t k = i + 1; k < sc->events.size() && sc->events[k].syl < 0; ++k) beats += sc->events[k].len;      // la vocale tenuta sulle note dopo
            const auto& sy = pm.sylls[(size_t) e.syl];
            double vSec = 0, uSec = 0;
            pm.voicedUnvoiced (sy.anchor, sy.end, engineTake->sampleRate, vSec, uSec);
            const double target = beats * secPerBeat;
            if (vSec < 0.03 ? target > 0.8 : (target - uSec) / vSec > 8.0) ++longNotes;
        }
    }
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
    setStatus ("Melody: " + rep + " MELODY and METER are ON: pick FLOW and hold a key. WRITE now counts one syllable per note."
               + (longNotes > 0 ? " " + juce::String (longNotes) + (longNotes == 1 ? " note is" : " notes are") + " longer than this take can hold well: try the FIT options." : juce::String()));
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
    setStatus (juce::String ("Fit: ") + fitNames()[fit] + " = " + hint[fit] + "."
               + (longNotes > 0 ? " " + juce::String (longNotes) + (longNotes == 1 ? " note is" : " notes are") + " still too long to hold well." : juce::String()));
    changed();
}

bool TalkProcessor::meterIsRange() const
{
    // RAP BARS: ogni riga viene adattata alla sua battuta, quindi il conto è "circa", non esatto
    const bool melOn = melody != nullptr && getParam (id::melodyOn) > 0.5f;
    return ! melOn && pattern ((int) getParam (id::pattern)).bars;
}

std::vector<int> TalkProcessor::meterTargets() const
{
    if (melody != nullptr && getParam (id::melodyOn) > 0.5f) return melody->notesPerPhrase();
    if (meterIsRange()) return { juce::jmax (5, Writer::rapBarSyllables (hostBpm.load(), 4.0, (int) getParam (id::rate))) };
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
    int spb = 16;
    const auto steps = effectiveSteps (&spb);              // con CUSTOM e con la chiusura piana: quello che suona davvero
    const int len = steps.length();
    for (int b = 0; b * spb < len; ++b)
    {
        juce::String bar;
        for (int i = b * spb; i < juce::jmin (len, (b + 1) * spb); ++i)
            if (steps[i] == 'X') bar << "S "; else if (steps[i] == 'x') bar << "w ";
        if (bar.isNotEmpty()) out.add (bar.trim());
    }
    return out;
}

juce::String TalkProcessor::meterHint() const
{
    auto t = meterTargets();
    if (meterIsRange() && ! t.empty()) return "about " + juce::String (t[0]) + " (a bar at this tempo)";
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
            // ("*" = senza parole: tutte le voci di quella lingua e di quel genere)
            juce::String err2; bool more2 = false;
            auto extra = eleven.searchLibrary (fallback == "*" ? juce::String() : fallback, gender, {}, language, 0, more2, err2);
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
            weak->retire (weak->previewTake, true);
            weak->previewTake = t;
            weak->previewEngine.setTake (t.get());
            weak->previewEngine.audition (true);
        });
    });
}

void TalkProcessor::stopPreview() { previewEngine.audition (false); }

//======================================================================================
juce::int64 TalkProcessor::autoSignature() const
{
    const bool melOn = melody != nullptr && getParam (id::melodyOn) > 0.5f;
    juce::String sig;
    sig << script.brief.trim() << "|" << (int) std::lround (hostBpm.load()) << "|" << script.language << "|" << (int) melOn
        << "|" << (int) (script.useAi && aiKey.isNotEmpty());
    return sig.hashCode64();
}

void TalkProcessor::writeScript (bool afterAuto)
{
    const bool aiOn = script.useAi && aiKey.isNotEmpty();
    const bool melOn = melody != nullptr && getParam (id::melodyOn) > 0.5f;
    juce::String keyScale;
    if (getParam (id::tune) > 0.5f && (int) getParam (id::tuneScale) >= 1)
        keyScale = scale::keyNames()[(int) getParam (id::tuneKey)] + " " + scale::names()[(int) getParam (id::tuneScale)];

    // STYLE su AUTO: prima si sceglie lo stile dal pezzo e si impostano i comandi, poi si scrive.
    // Finché note sul pezzo, tempo e lingua restano gli stessi, la scelta resta quella (e i comandi non vengono ritoccati).
    juce::String styleNote;
    if (styleProfile == styles::automatic && ! afterAuto)
    {
        const auto sig = autoSignature();
        if (autoProfile < 0 || sig != autoSig)
        {
            if (aiOn)
            {
                if (isWorking()) { setStatus ("Still busy with the last job (loading, talking or writing): press WRITE again in a moment.", true); return; }
                setStatus ("AUTO: Claude is choosing the style from your track...");
                const auto prompt = styles::chooserPrompt (script.word, script.brief, hostBpm.load(), keyScale,
                                                           Writer::languageNames()[script.language], melOn);
                const auto key = aiKey, model = aiModel;
                juce::WeakReference<TalkProcessor> weak (this);
                runJob ([this, weak, prompt, key, model, sig, melOn]
                {
                    juce::String err;
                    const auto reply = eleven.aiWrite (key, model, {}, prompt, err, "low");
                    juce::MessageManager::callAsync ([weak, reply, sig, melOn]
                    {
                        if (weak == nullptr) return;
                        auto& p = *weak;
                        juce::String why;
                        int pick = styles::parseChoice (reply, why);
                        juce::String lead = "AUTO chose ";
                        if (pick < 0)
                        {
                            pick = styles::guess (p.script.brief, p.hostBpm.load(), p.script.language, melOn, why);
                            lead = "AUTO (Claude did not answer, so by the notes and the tempo) chose ";
                        }
                        if (pick != p.autoProfile) p.applyProfile (pick, lead);       // prima la fotografia per UNDO, poi la scelta nuova
                        p.autoProfile = pick; p.autoSig = sig; p.autoWhy = why;
                        p.writeScript (true);
                    });
                });
                return;
            }
            juce::String why;
            const int pick = styles::guess (script.brief, hostBpm.load(), script.language, melOn, why);
            if (pick != autoProfile) applyProfile (pick, "AUTO chose ");
            autoProfile = pick; autoSig = sig; autoWhy = why;
        }
    }
    if (styleProfile == styles::automatic && autoProfile >= 0)
        styleNote << "AUTO: " << styles::get (autoProfile).code << " " << styles::get (autoProfile).name
                  << (autoWhy.isNotEmpty() ? " (" + autoWhy + ")" : juce::String()) << ". ";

    WriterRequest rq;
    rq.word = script.word; rq.style = script.style; rq.mood = script.mood; rq.length = script.length; rq.language = script.language;
    // RAP BARS: quanto tiene una battuta lo si dice sempre a chi scrive (è un'informazione, non un conto esatto)
    rq.meterRange = meterIsRange();
    if (script.meter || rq.meterRange) rq.meter = meterTargets();
    rq.seed = juce::Random::getSystemRandom().nextInt64();

    // il pezzo, per lo scrittore AI: quello che ha raccontato l'utente e quello che il plugin sa già
    rq.brief = script.brief.trim();
    rq.bpm = hostBpm.load();
    rq.sung = melOn || getParam (id::tune) > 0.5f || getParam (id::stretch) > 0.5f || script.chant;
    rq.keyScale = keyScale;
    if (melOn) rq.melodyShape = melody->phraseShapes();
    else if ((int) getParam (id::mode) == modeFlow) { rq.patternName = pattern ((int) getParam (id::pattern)).name; rq.patternShape = patternShape(); }

    // lo stile e le parole dell'utente
    if (const int prof = activeProfile(); prof >= 0)
    {
        const auto& sp = styles::get (prof);
        rq.styleCode = sp.code; rq.styleName = sp.name; rq.styleBrief = sp.brief; rq.rhyme = sp.rhyme;
        rq.family = sp.family;                               // chi scrive: un MC, un autore di ritornelli, una voce da campionare
        rq.duo = script.duo && voiceB.isValid() && voiceB.id != voiceA.id;
        const auto care = styles::caution (prof, script.language);
        if (care.isNotEmpty()) rq.styleBrief << " In the language asked for, take care: " << care << ".";
    }
    rq.myWords = myWords.trim();
    rq.alternates = true;
    rq.unit = juce::jlimit (0, 2, (int) getParam (id::unit));

    if (aiOn)
    {
        // 0.6.4: prima qui WRITE non faceva niente senza dirlo (appena aperto il plugin sta ancora caricando account e voci)
        if (isWorking() && ! afterAuto) { setStatus ("Still busy with the last job (loading, talking or writing): press WRITE again in a moment.", true); return; }
        const bool twoPasses = rq.family == "RAP" || rq.family == "SUNG";    // due passate, con più ragionamento
        setStatus (styleNote + (twoPasses ? (rq.family == "RAP" ? "Claude is writing the verse and then editing it. This can take a minute or two..."
                                                              : "Claude is writing the hook and then editing it. This can take a minute or two...")
                                        : (rq.meter.empty() ? "Claude is writing..." : "Claude is writing and counting the syllables (this takes a little longer)...")));
        const bool forFlow = (int) getParam (id::mode) == modeFlow && ! melOn;
        const auto patName = juce::String (pattern ((int) getParam (id::pattern)).name);
        const auto key = aiKey, model = aiModel;
        const auto hint = meterHint();
        juce::WeakReference<TalkProcessor> weak (this);
        runJob ([this, weak, rq, forFlow, patName, key, model, hint, styleNote]
        {
            juce::String err;
            // quanto ragionare: di più per un verso rap e per un ritornello (lì la differenza la fa il pensiero)
            const auto effort = Writer::aiEffort (rq);
            const bool crafted = rq.family == "RAP" || rq.family == "SUNG";
            const auto sys = Writer::aiSystemPrompt (rq);
            const auto first = Writer::aiUserPrompt (rq, forFlow, patName);
            addLog ("ai writer: " + (rq.styleCode.isNotEmpty() ? rq.styleCode + " " + rq.styleName : juce::String ("no style"))
                    + ", effort " + effort + (rq.meter.empty() ? juce::String() : (rq.meterRange ? ", bars of about " : ", metre ") + juce::String (rq.meter[0])));
            auto text = Writer::tidy (eleven.aiWrite (key, model, sys, first, err, effort));
            int fixedLines = 0, fixedTells = 0, edited = 0;
            if (text.isNotEmpty())
            {
                // un solo ritorno a Claude. Per tutti: le righe fuori metrica (contate come le conta il plugin) e quelle
                // che suonano scritte da una macchina. Per rap e ritornelli sempre, anche senza difetti segnati: la
                // passata dell'editor (via le due righe più deboli, una riga da citare).
                // Quello che ha scritto l'utente non è mai un difetto.
                const auto allow = rq.brief + "\n" + rq.myWords + "\n" + rq.word;
                const bool metered = ! rq.meter.empty() && ! rq.meterRange;
                const auto misses = Writer::meterMisses (text, rq);
                const auto found = Writer::tells (text, rq.language, allow, metered, rq.family);
                {
                    // per il rapporto (COPY LOG): la prima stesura com'è arrivata, coi difetti che il plugin ci ha trovato
                    juce::String d;
                    d << "FIRST DRAFT (" << (rq.styleCode.isNotEmpty() ? rq.styleCode + " " + rq.styleName : juce::String ("no style")) << ", effort " << effort << "):\n" << text << "\n";
                    for (auto& m : misses) d << "  out of measure: line " << m.line << " has " << m.got << " syllables, wanted " << (m.range ? "about " : "") << m.want << "\n";
                    for (auto& f : found)  d << "  flagged: line " << f.line << ": " << f.why << "\n";
                    if (! (crafted || ! misses.empty() || ! found.empty())) d << "(no second pass: nothing was flagged)\n";
                    setDrafts (d);
                }
                if (crafted || ! misses.empty() || ! found.empty())
                {
                    for (auto& t : found) addLog ("ai writer: line " + juce::String (t.line) + " sounds written: " + t.why);
                    juce::String err2;
                    if (crafted)                // la prima stesura c'è: lo si legge, così l'attesa non sembra un blocco
                        juce::MessageManager::callAsync ([weak, styleNote, rap = rq.family == "RAP"]
                        {
                            if (weak != nullptr && weak->isWorking())
                                weak->setStatus (styleNote + (rap ? "First draft written. Claude is now editing the verse (second pass)..."
                                                                  : "First draft written. Claude is now editing the hook (second pass)..."));
                        });
                    const auto ask = crafted ? Writer::aiEditPrompt (rq, first, text, misses, found) : Writer::aiFixPrompt (first, text, misses, found);
                    const auto again = Writer::tidy (eleven.aiWrite (key, model, sys, ask, err2, crafted ? juce::String ("medium") : effort));
                    if (again.isNotEmpty())
                    {
                        const auto left = Writer::meterMisses (again, rq);
                        const auto leftTells = Writer::tells (again, rq.language, allow, metered, rq.family);
                        juce::StringArray was, now; was.addLines (Writer::mainPart (text)); now.addLines (Writer::mainPart (again));
                        was.removeEmptyStrings(); now.removeEmptyStrings();
                        const bool fewer = left.size() <= misses.size() && left.size() + leftTells.size() < misses.size() + found.size();
                        // la passata dell'editor vale se non peggiora niente e non cambia il numero delle righe
                        const bool sameShape = now.size() == was.size() && left.size() + leftTells.size() <= misses.size() + found.size();
                        if (crafted ? sameShape : fewer)
                        {
                            fixedLines = juce::jmax (0, (int) misses.size() - (int) left.size());
                            fixedTells = juce::jmax (0, (int) found.size() - (int) leftTells.size());
                            for (int i = 0; i < now.size(); ++i) if (now[i].trim() != was[i].trim()) ++edited;
                            text = again;
                        }
                        else if (crafted) addLog ("ai writer: the edited version was not kept (" + juce::String (now.size()) + " lines for " + juce::String (was.size()) + ")");
                        setDrafts (getDrafts() + (crafted ? "SECOND PASS (editor), " : "SECOND PASS (corrections), ") + (text == again ? "kept" : "NOT kept") + ":\n" + again + "\n");
                    }
                    else setDrafts (getDrafts() + "SECOND PASS: no answer. " + err2 + "\n");
                }
            }
            // 0.6.4: se Claude non risponde non scrive nessuno. Prima scriveva lo scrittore interno al suo posto, e nel
            // riquadro finivano righe fatte in casa che sembravano venire da Claude.
            const bool failed = text.isEmpty();
            if (failed) setDrafts ("Claude did not answer (" + err + "): nothing was written.\n");
            juce::MessageManager::callAsync ([weak, text, failed, err, rq, hint, fixedLines, fixedTells, styleNote, edited, crafted]
            {
                if (weak == nullptr) return;
                auto& p = *weak;
                if (failed)
                {
                    p.aiCheck = err;
                    p.setStatus ("Claude did not answer, so nothing was written" + juce::String (p.script.text.trim().isNotEmpty() ? " (your text is as it was)" : "")
                                 + ". " + err + " To use the built-in writer instead, switch AI off next to WRITE.", true);
                }
                else
                {
                    p.script.text = text;
                    p.script.author = 2; p.script.written = text;
                    if (p.activeProfile() < 0) p.script.intensity = Writer::moodIntensity (rq.mood);       // con uno stile l'intensità è la sua (o la tua)
                    if (! p.aiOk) { p.aiOk = true; p.aiCheck = {}; p.aiTestedSig = p.aiSignature(); p.saveSettings(); }
                    juce::String st = styleNote + "Written by Claude";
                    if (rq.brief.isNotEmpty()) st << " for your track";
                    if (! rq.meter.empty())
                        st << ". Syllables per line " << Writer::syllableCounts (text, rq.language)
                           << (rq.meterRange ? " (a bar holds about " + juce::String (rq.meter[0]) : " (wanted " + hint) << ")"
                           << (fixedLines > 0 ? ", " + juce::String (fixedLines) + (fixedLines == 1 ? " line" : " lines") + " corrected" : juce::String());
                    if (crafted && edited > 0) st << ". Edited: " << edited << (edited == 1 ? " line" : " lines") << " rewritten";
                    else if (fixedTells > 0) st << ". " << fixedTells << (fixedTells == 1 ? " line" : " lines") << " rewritten to sound less written";
                    if (Writer::alternatesPart (text).isNotEmpty()) st << ". Spare lines under the ---";
                    p.setStatus (st + ". Edit it if you like, then press TALK.");
                }
                p.changed();
            });
        });
        return;
    }

    script.text = Writer::write (rq);
    script.author = 1; script.written = script.text;
    setDrafts ("The last WRITE was made by the built-in writer (AI was off): there are no drafts.\n");
    if (activeProfile() < 0) script.intensity = Writer::moodIntensity (rq.mood);
    // 0.6.4: chi ha scritto va detto per primo. Lo scrittore interno non legge le note di TRACK: se ci sono, è un avviso.
    const bool notes = rq.brief.isNotEmpty();
    const juce::String who = aiKey.isEmpty() ? "BUILT-IN WRITER (no AI key saved). " : "BUILT-IN WRITER (AI is off). ";
    juce::String tail = notes ? " It did not read your TRACK notes: light AI next to WRITE and Claude writes for your track." : "";
    if (rq.family == "RAP") tail = " The rap styles need the AI writer: the built-in writer has no rhymes and no verses. Light AI next to WRITE.";
    if (script.meter) setStatus (who + styleNote + "Written in metre: syllables per line " + Writer::syllableCounts (script.text, script.language) + " (wanted " + meterHint() + ")." + tail, notes);
    else              setStatus (who + styleNote + "Written." + tail + (notes ? "" : " Edit it if you like, then press TALK."), notes);
}

juce::String TalkProcessor::authorTag (int& kind) const
{
    // chi ha scritto il testo che c'è adesso nel riquadro: Claude, lo scrittore interno, o tu
    kind = 0;
    if (script.text.trim().isEmpty()) return {};
    auto lines = [] (const juce::String& t)
    {
        juce::StringArray in, out; in.addLines (t);
        for (auto& l : in) { const auto x = l.trim(); if (x.isNotEmpty()) out.add (x); }
        return out;
    };
    if (script.author == 0 || script.written.trim().isEmpty()) { kind = 1; return "YOUR TEXT"; }
    const auto was = lines (script.written), is = lines (script.text);
    const bool same = was == is;
    bool shared = same;
    if (! same) for (auto& l : is) if (was.contains (l)) { shared = true; break; }
    if (! shared) { kind = 1; return "YOUR TEXT"; }                 // riscritto tutto a mano: è tuo
    kind = script.author == 2 ? 3 : 2;
    juce::String t = script.author == 2 ? "BY CLAUDE" : "BUILT-IN WRITER";
    if (! same) t << ", EDITED";
    return t;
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
    for (size_t i = 0; i < t->words.size(); ++i) { const float r = t->words[i].rate; t->words[i] = t->autoWords[i]; t->words[i].rate = r; }   // i tagli tornano, le velocità (WORD) restano
    for (auto& p : t->phrases)
        if (juce::isPositiveAndBelow (p.firstWord, (int) t->words.size()) && juce::isPositiveAndBelow (p.lastWord, (int) t->words.size()))
        { p.start = t->words[(size_t) p.firstWord].start; p.end = t->words[(size_t) p.lastWord].end; }
    t->autoWords.clear();
    saveTakeMap();
    setStatus ("Automatic cuts restored.");
}

//======================================================================================
// SPEED / WORD
// La velocità di tutta la voce è un comando come gli altri (SPEED). La velocità di una parola sta scritta nel take,
// parola per parola; il comando WORD è la mano che la gira: vale per la parola scelta (cliccata nell'onda, o suonata
// in SLICE), il suono lo segue subito, e il valore viene scritto nel take quando si lascia il comando o si sceglie
// un'altra parola.
//======================================================================================
void TalkProcessor::selectWord (int index)
{
    if (commitWordSpeed()) saveTakeRates();
    auto t = engineTake;
    selWord.store (-1);                                    // mentre il comando si sposta sul valore della parola nuova, nessuna è "la scelta"
    if (t == nullptr || ! juce::isPositiveAndBelow (index, (int) t->words.size())) { changed(); return; }
    setParam (id::wordSpeed, ttm::speed::word (t->words[(size_t) index].rate));
    selWord.store (index);
    changed();
}

bool TalkProcessor::commitWordSpeed()
{
    auto t = engineTake;
    const int i = selWord.load();
    if (t == nullptr || ! juce::isPositiveAndBelow (i, (int) t->words.size())) return false;
    const float v = ttm::speed::word (getParam (id::wordSpeed));
    auto& w = t->words[(size_t) i];
    if (std::abs (w.rate - v) < 1.0e-4f) return false;
    w.rate = v;
    t->updateRated();
    return true;
}

float TalkProcessor::wordSpeedOf (int index) const
{
    auto t = engineTake;
    if (t == nullptr || ! juce::isPositiveAndBelow (index, (int) t->words.size())) return 1.0f;
    if (index == selWord.load()) return ttm::speed::word (getParam (id::wordSpeed));
    return ttm::speed::word (t->words[(size_t) index].rate);
}

void TalkProcessor::saveTakeRates()
{
    auto t = engineTake;
    if (t == nullptr || ! t->file.existsAsFile()) return;
    t->file.withFileExtension ("json").replaceWithText (juce::JSON::toString (t->toJson()));
}

void TalkProcessor::resetWordSpeeds()
{
    auto t = engineTake;
    if (t == nullptr) return;
    for (auto& w : t->words) w.rate = 1.0f;
    t->updateRated();
    if (selWord.load() >= 0) setParam (id::wordSpeed, 1.0f);
    saveTakeRates();
    setStatus ("Every word is back to its own speed.");
    changed();
}

void TalkProcessor::saveTakeMap()
{
    auto t = currentTake();
    if (t == nullptr || ! t->file.existsAsFile()) return;
    t->file.withFileExtension ("json").replaceWithText (juce::JSON::toString (t->toJson()));
    if (t->pitch != nullptr) { buildSyllables (*t->pitch, *t); rebuildScore(); }      // i tagli sono cambiati: sillabe e partitura si rifanno
}

/** CHANT: chiede alla voce una lettura a cantilena. Il tag va sulla prima riga e poi ogni tre (costa caratteri).
    Con uno stile rap il tag chiede di rappare (rapTag), e va sulla prima riga e poi ogni quattro barre. */
juce::String chantText (const juce::String& text, const juce::String& rapTag)
{
    const juce::String tag = rapTag.isNotEmpty() ? rapTag : juce::String ("chanting rhythmically, steady beat, every syllable even");
    const int every = rapTag.isNotEmpty() ? 4 : 3;
    juce::StringArray in; in.addLines (text);
    int n = 0;
    for (auto& l : in)
    {
        if (l.trim().isEmpty()) continue;
        if (n++ % every != 0) continue;
        auto t = l.trimStart();
        const auto low = t.toLowerCase();
        if (t.startsWithChar ('[') && t.containsChar (']'))
        {
            const int close = t.indexOfChar (']');
            if (! (low.substring (0, close).contains ("chant") || low.substring (0, close).contains ("rhythm") || low.substring (0, close).contains ("sing")
                   || low.substring (0, close).contains ("rap")))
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
    // le righe di ricambio sotto la riga di trattini non vengono dette
    const auto scriptText = Writer::mainPart (script.text).trim();
    if (elevenKey.isEmpty())   { setStatus ("Add your ElevenLabs key in SETUP first.", true); return; }
    if (scriptText.isEmpty())  { setStatus ("Nothing to say yet: press WRITE or type your own text.", true); return; }
    if (! voiceA.isValid())    { setStatus ("Choose a voice first (VOICES).", true); return; }
    eleven.setKey (elevenKey);

    // "A:" / "B:" a inizio riga = dialogo a due voci. Il segno ~ (riga cantata) può stare prima o dopo: qui va dopo.
    juce::StringArray raw; raw.addLines (scriptText);
    bool dialogue = false;
    for (auto& l : raw)
    {
        auto t = l.trim();
        if (t.startsWithChar ('~'))
        {
            const auto rest = t.substring (1).trim();
            if (rest.startsWithIgnoreCase ("A:") || rest.startsWithIgnoreCase ("B:")) { t = rest.substring (0, 2) + " ~ " + rest.substring (2).trim(); l = t; }
        }
        if (t.startsWithIgnoreCase ("A:") || t.startsWithIgnoreCase ("B:")) dialogue = true;
    }
    // il testo come resta scritto nel take: senza i segni delle righe cantate
    juce::String text;
    {
        juce::StringArray noMarks;
        for (auto l : raw)
        {
            auto t = l.trim();
            juce::String pre;
            if (t.startsWithIgnoreCase ("A:") || t.startsWithIgnoreCase ("B:")) { pre = t.substring (0, 2) + " "; t = t.substring (2).trim(); }
            if (t.startsWithChar ('~')) t = t.substring (1).trim();
            noMarks.add (pre + t);
        }
        text = noMarks.joinIntoString ("\n").trim();
    }

    const bool haveB = voiceB.isValid() && voiceB.id != voiceA.id;
    if (! dialogue && script.duo && haveB)
    {
        // voce B accesa ma testo senza A:/B: le righe si alternano (una riga sola: si alternano le frasi)
        juce::StringArray parts;
        for (auto& l : raw) if (l.trim().isNotEmpty()) parts.add (l.trim());
        if (parts.size() == 1)
        {
            juce::StringArray sent; juce::String cur;
            const bool oneSung = parts[0].startsWithChar ('~');
            const auto one = oneSung ? parts[0].substring (1).trim() : parts[0];
            for (int i = 0; i < one.length(); ++i)
            {
                const auto c = one[i];
                cur << juce::String::charToString (c);
                const bool end = c == '.' || c == '?' || c == '!' || c == 0x3002 || c == 0xFF1F || c == 0xFF01;
                if (end && (i + 1 >= one.length() || one[i + 1] == ' ' || c > 0x7f)) { if (cur.trim().isNotEmpty()) sent.add (cur.trim()); cur.clear(); }
            }
            if (cur.trim().isNotEmpty()) sent.add (cur.trim());
            if (oneSung) for (auto& x : sent) x = "~ " + x;
            if (sent.size() > 1) parts = sent;
        }
        raw.clear();
        for (int i = 0; i < parts.size(); ++i) raw.add ((i % 2 == 0 ? "A: " : "B: ") + parts[i]);
        dialogue = parts.size() > 1;
    }

    // le righe dette, in ordine, e quali sono cantate (~): servono al take per sapere a che riga appartiene ogni parola.
    // Una riga cantata viene chiesta alla voce a cantilena (la prima di ogni gruppo), se CHANT non lo fa già per tutte.
    juce::StringArray spokenLines;
    std::vector<unsigned char> sungFlags;
    const bool tagsOk = Eleven::modelTakesTags (voiceModel);
    auto takeLine = [&] (juce::String t) -> juce::String
    {
        bool sung = false;
        if (t.startsWithChar ('~')) { sung = true; t = t.substring (1).trim(); }
        if (t.isEmpty()) return {};
        const bool groupStart = sung && (sungFlags.empty() || sungFlags.back() == 0);
        spokenLines.add (t); sungFlags.push_back (sung ? 1 : 0);
        if (groupStart && ! script.chant && tagsOk) t = chantText (t, {});
        return t;
    };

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
            t = takeLine (t);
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
            t = takeLine (t);
            if (t.isNotEmpty()) clean.add (t);
        }
        if (! clean.isEmpty()) rq.lines.push_back ({ voiceA, clean.joinIntoString ("\n") });
    }
    if (rq.lines.empty()) { setStatus ("Nothing to say yet.", true); return; }
    // 0.6.4: il tono scelto vale anche per un testo scritto a mano. Se la prima riga di una voce non apre già con un tag,
    // TALK ci mette quello del tono (WRITE lo scrive da sé nel testo; un tag messo da te resta il tuo). Prima il tono
    // arrivava alla voce solo passando da WRITE, che però riscrive il testo.
    juce::String toneUsed;
    if (tagsOk)
    {
        const auto tone = Writer::moodTag (script.mood);
        juce::StringArray seen;
        for (auto& l : rq.lines)
        {
            if (seen.contains (l.voice.id)) continue;
            seen.add (l.voice.id);
            if (tone.isNotEmpty() && ! l.text.trimStart().startsWithChar ('['))
            {
                l.text = tone + " " + l.text.trimStart();
                toneUsed = Writer::moodNames()[juce::jlimit (0, Writer::moodNames().size() - 1, script.mood)];
            }
        }
        if (toneUsed.isNotEmpty()) addLog ("talk: tone " + toneUsed + " " + tone + " put in front of your text");
    }
    // CHANT acceso: a cantilena; con uno stile rap, rappato
    if (script.chant) { const auto rapTag = styles::deliveryTag (activeProfile()); for (auto& l : rq.lines) l.text = chantText (l.text, rapTag); }

    rq.model = voiceModel;
    rq.format = formatForTier (account.tier);
    rq.stability = juce::jlimit (0.0f, 1.0f, 1.0f - script.intensity);

    const int count = juce::jlimit (1, 3, script.takesPerGo);
    const auto folder = getTakesFolder();
    auto baseName = script.word.trim().isNotEmpty() ? script.word.trim() : stripTags (text).substring (0, 24);
    const auto styleName = activeProfile() >= 0 ? juce::String (styles::get (activeProfile()).name)
                                                : Writer::styleNames()[juce::jlimit (0, Writer::styleNames().size() - 1, script.style)];
    juce::String voiceNames = rq.lines.size() > 1 ? voiceA.name + " + " + voiceB.name : voiceA.name;

    int chars = 0; for (auto& l : rq.lines) chars += l.text.length();
    setStatus ("Talking... (" + juce::String (chars * count) + " characters" + (toneUsed.isNotEmpty() ? ", tone " + toneUsed : juce::String()) + ")");
    juce::WeakReference<TalkProcessor> weak (this);

    runJob ([this, weak, rq, count, folder, baseName, styleName, voiceNames, text, spokenLines, sungFlags] () mutable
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
            assignLines (*take, spokenLines);                 // ogni parola sa a che riga appartiene
            take->lineSung = sungFlags;                       // e quali righe sono cantate (~)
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
    if (t == adlibTake) setAdlib (nullptr);
    takes.remove (index);
    retire (t);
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
    if (commitWordSpeed()) saveTakeRates();              // quello che si stampa è quello che si sente: anche la parola appena girata
    auto ps = readPlaySettings();
    auto fp = readFxParams();
    const double bpm = juce::jlimit (40.0, 300.0, hostBpm.load());
    const bool flow = ps.mode == modeFlow;
    const bool paced = ttm::speed::on (ps.speed) || t->rated;          // SPEED o WORD: la voce non è più quella del file
    const bool untouched = std::abs (ps.pitch) < 0.01f && ps.start < 0.001f && ps.end > 0.999f && ! ps.reverse
                           && ! ps.tune && std::abs (ps.formant) < 0.02f && ! paced;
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
    // 0.5.0: anche questi cambiano quello che esce
    sig << "|" << ps.feelMs << "|" << ps.human << "|" << ps.harmony << "|" << ps.harmonyLevel << "|" << (int) ps.dub
        << "|" << (ps.stepsOverride != nullptr ? ps.stepsOverride : "");
    for (auto v : t->lineSung) sig << (v != 0 ? "s" : "d");
    // 0.6.3: SPEED e la velocità di ogni parola
    sig << "|sp" << ps.speed;
    for (size_t i = 0; i < t->words.size(); ++i) if (ttm::speed::on (t->words[i].rate)) sig << "|" << (int) i << ":" << t->words[i].rate;
    if (sung) sig << "|mel|" << fit << "|" << juce::JSON::toString (melody->toJson(), true).hashCode64();
    if (dragWet)
        sig << "|" << fp.loCut << "|" << fp.hiCut << "|" << fp.grit << "|" << fp.drive << "|" << fp.wobble << "|" << fp.squash << "|" << fp.noise << "|" << fp.noiseType
            << "|" << fp.echo << "|" << fp.echoDiv << "|" << fp.echoFb << "|" << fp.space << "|" << fp.size << "|" << fp.outDb << "|" << (int) fp.dub;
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
// STYLE: i profili dell'Atlante delle voci
//======================================================================================
int TalkProcessor::activeProfile() const noexcept
{
    if (styleProfile >= styles::first) return juce::jlimit (0, styles::count() - 1, styleProfile - styles::first);
    if (styleProfile == styles::automatic) return autoProfile;
    return -1;
}

/*  IL RAPPORTO (COPY LOG)
    Un solo incolla deve bastare a capire da fuori che cosa è successo: che versione gira, com'è regolato il plugin,
    che cosa è stato chiesto allo scrittore, che cosa ha scritto (la prima stesura, i difetti segnati, la seconda),
    che take c'è, e il registro. Le chiavi non ci sono mai: qui non vengono lette. */
juce::String TalkProcessor::report() const
{
    const auto onOff = [] (bool b) { return juce::String (b ? "on" : "off"); };
    const auto pick  = [] (const juce::StringArray& names, int i) { return juce::isPositiveAndBelow (i, names.size()) ? names[i] : juce::String (i); };
    const auto cut   = [] (const juce::String& t, int max) { return t.length() > max ? t.substring (0, max) + " [...]" : t; };

    juce::String r;
    r << "TALKTOME " << TTM_VERSION << " REPORT\n";
    r << "tempo: " << juce::String (getHostBpm(), 1) << " BPM\n";

    r << "\n== STYLE ==\n";
    if (const int prof = activeProfile(); prof >= 0)
    {
        const auto& sp = styles::get (prof);
        r << (styleProfile == styles::automatic ? "AUTO chose " : "") << sp.code << " " << sp.name << " (" << sp.family << ")"
          << (autoWhy.isNotEmpty() && styleProfile == styles::automatic ? " because " + autoWhy : juce::String()) << "\n";
    }
    else r << (styleProfile == styles::automatic ? "AUTO (not chosen yet)\n" : "OFF\n");

    r << "\n== WHAT WAS ASKED ==\n";
    r << "WORD: " << (script.word.isNotEmpty() ? script.word : juce::String ("(empty)")) << "\n";
    r << "language: " << pick (Writer::languageNames(), script.language)
      << ", type: " << pick (Writer::styleNames(), script.style)
      << ", mood: " << pick (Writer::moodNames(), script.mood)
      << ", length: " << pick (Writer::lengthNames(), script.length)
      << ", intensity: " << juce::String (script.intensity, 2) << "\n";
    r << "AI writer: " << onOff (script.useAi) << (script.useAi ? " (" + aiModel + ")" : juce::String())
      << ", METER: " << onOff (script.meter) << ", CHANT: " << onOff (script.chant) << "\n";
    { int k = 0; const auto who = authorTag (k); r << "the text in the box: " << (who.isNotEmpty() ? who : juce::String ("(empty)")) << "\n"; }
    if (script.meter) { const auto h = meterHint(); if (h.isNotEmpty()) r << "syllables asked per line: " << h << "\n"; }
    r << "TRACK notes: " << (script.brief.trim().isNotEmpty() ? cut (script.brief.trim(), 1500) : juce::String ("(empty)")) << "\n";
    r << "MY WORDS: " << (myWords.trim().isNotEmpty() ? cut (myWords.trim(), 800) : juce::String ("(empty)")) << "\n";

    r << "\n== VOICES ==\n";
    r << "A: " << (voiceA.isValid() ? voiceA.name : juce::String ("(none)")) << "\n";
    r << "B: " << (voiceB.isValid() ? voiceB.name : juce::String ("(none)")) << (script.duo ? " (on)" : " (off)") << "\n";
    r << "voice model: " << voiceModel << "\n";

    r << "\n== PLAY ==\n";
    const int mode = (int) getParam (id::mode);
    r << "mode: " << pick (modeNames(), mode);
    if (mode == modeFlow)
    {
        r << ", pattern: " << pattern ((int) getParam (id::pattern)).name
          << ", unit: " << pick (unitNames(), (int) getParam (id::unit))
          << ", rate: " << pick (rateNames(), (int) getParam (id::rate))
          << ", loop: " << onOff (getParam (id::flowLoop) > 0.5f)
          << ", whole words: " << onOff (getParam (id::fit) > 0.5f)
          << ", melody: " << onOff (getParam (id::melodyOn) > 0.5f && melody != nullptr)
          << ", dub version: " << onOff (getParam (id::dub) > 0.5f);
        r << "\nswing " << juce::String (getParam (id::swing), 2) << ", gate " << juce::String (getParam (id::gate), 2)
          << ", accent " << juce::String (getParam (id::accent), 2) << ", feel " << juce::String (getParam (id::feel), 1)
          << " ms, human " << juce::String (getParam (id::human), 2) << ", fluid " << onOff (getParam (id::fluid) > 0.5f);
    }
    r << "\nspeed: " << juce::roundToInt (getParam (id::speed) * 100.0f) << "%";
    if (auto t = engineTake)
    {
        juce::String slow;
        for (int i = 0; i < (int) t->words.size(); ++i)
            if (ttm::speed::on (wordSpeedOf (i))) slow << (slow.isEmpty() ? "" : ", ") << t->words[(size_t) i].text << " " << juce::roundToInt (wordSpeedOf (i) * 100.0f) << "%";
        if (slow.isNotEmpty()) r << "; words with their own speed: " << slow;
    }
    r << "\nstretch: " << onOff (getParam (id::stretch) > 0.5f) << ", tune: " << onOff (getParam (id::tune) > 0.5f)
      << ", pitch: " << juce::String (getParam (id::pitch), 1) << ", formant: " << juce::String (getParam (id::formant), 1)
      << ", harmony: " << juce::String ((int) getParam (id::harmony)) << "\n";

    r << "\n== SCRIPT (what is in the box now) ==\n" << (script.text.trim().isNotEmpty() ? script.text.trim() : juce::String ("(empty)")) << "\n";

    const auto drafts = getDrafts();
    r << "\n== LAST AI WRITE, DRAFT BY DRAFT ==\n" << (drafts.isNotEmpty() ? drafts : juce::String ("(nothing in this session)\n"));

    r << "\n== TAKE ==\n";
    if (auto t = currentTake())
    {
        int lines = 0; for (auto& w : t->words) lines = juce::jmax (lines, w.line + 1);
        r << t->name << ": voice " << t->voiceName << ", " << t->model << ", " << juce::String (t->seconds(), 1) << " s, "
          << (int) t->words.size() << " words on " << lines << " lines, word timing "
          << (t->wordsFromAlignment ? "from ElevenLabs" : "found in the sound") << (t->style.isNotEmpty() ? ", style " + t->style : juce::String()) << "\n";
        r << "text spoken: " << cut (t->text.trim(), 1500) << "\n";
    }
    else r << "(none)\n";
    r << "takes in the list: " << takes.size() << (adlibTake != nullptr ? ", ad-lib take loaded" : "") << "\n";

    r << "\n== LOG ==\n" << getLog().joinIntoString ("\n") << "\n";
    return r;
}

juce::String TalkProcessor::styleLine() const
{
    if (styleProfile == styles::off)
        return "No style: nothing is set for you. Pick one (or AUTO) and the controls below are set for it. You can still change every one of them.";
    if (styleProfile == styles::automatic && autoProfile < 0)
        return "AUTO: at the next WRITE the style is chosen from your TRACK notes, the tempo and the language, and the controls are set for it.";
    const auto& sp = styles::get (activeProfile());
    juce::String l;
    if (styleProfile == styles::automatic)
        l << "AUTO chose " << sp.code << " " << sp.name << (autoWhy.isNotEmpty() ? " (" + autoWhy + ")" : juce::String()) << ": " << sp.line << ".";
    else
        l << juce::String (sp.family) << ": " << sp.line << ".";
    // dove l'Atlante dice che quello stile in quella lingua va preso con cautela, lo si legge qui
    const auto care = styles::caution (activeProfile(), script.language);
    if (care.isNotEmpty()) return l + "\nCareful, " + care + ". " + sp.voiceTip;
    return l + "\n" + sp.voiceTip;
}

void TalkProcessor::takeSnapshot()
{
    undo = StyleSnapshot();
    for (auto* prm : getParameters())
        if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
            undo.params.push_back ({ withId->paramID, prm->getValue() });
    undo.textType = script.style; undo.mood = script.mood; undo.intensity = script.intensity;
    undo.chant = script.chant; undo.meter = script.meter; undo.characterIndex = characterIndex;
    undo.profile = styleProfile; undo.autoProfile = autoProfile; undo.autoWhy = autoWhy;
    for (int i = 0; i < cCount; ++i) undo.touched[i] = touched[i].load();
    undo.valid = true;
}

void TalkProcessor::setStyle (int menuIndex)
{
    menuIndex = juce::jlimit (0, styles::count() + styles::first - 1, menuIndex);
    if (menuIndex >= styles::first)
    {
        applyProfile (menuIndex - styles::first, {});        // la fotografia di com'era porta con sé anche lo stile di prima
        styleProfile = menuIndex;
    }
    else if (menuIndex == styles::automatic)
    {
        styleProfile = menuIndex; autoProfile = -1; autoWhy = {}; autoSig = 0;
        setStatus ("AUTO: at the next WRITE the style is chosen from your TRACK notes, the tempo and the language, and the controls are set for it.");
    }
    else
    {
        styleProfile = menuIndex;
        setStatus ("STYLE OFF: nothing is set for you. Your controls stay as they are.");
    }
    changed();
}

void TalkProcessor::applyProfile (int profile, const juce::String& lead)
{
    profile = juce::jlimit (0, styles::count() - 1, profile);
    const auto& sp = styles::get (profile);
    // UNDO torna a come avevi lasciato tu i comandi: provando più stili di fila, la fotografia resta quella presa
    // prima del primo (se ne prende una nuova solo dopo che hai regolato qualcosa a mano)
    if (! undo.valid || dirtySinceStyle.load()) takeSnapshot();
    applying.store (true);

    juce::StringArray kept;
    auto mine = [&] (Ctl c, const char* label)
    {
        if (keepMine && touched[c].load()) { kept.addIfNotAlreadyThere (label); return true; }
        return false;
    };
    const bool spoken = juce::String (sp.family) != "SUNG";

    if (! mine (cMode, "MODE"))        setParam (id::mode, (float) modeFlow);
    const int pi = patternNames().indexOf (sp.pattern);
    if (! mine (cPattern, "PATTERN") && pi >= 0) setParam (id::pattern, (float) pi);
    if (! mine (cUnit, "WORD/SYLLABLE"))  setParam (id::unit, (float) sp.unit);
    if (! mine (cSwing, "SWING"))      setParam (id::swing, sp.swing);
    if (! mine (cGate, "GATE"))        setParam (id::gate, sp.gate);
    if (! mine (cAccent, "ACCENT"))    setParam (id::accent, sp.accent);
    if (! mine (cFluid, "FLUID"))      setParam (id::fluid, sp.fluid);
    if (! mine (cFeel, "FEEL"))        setParam (id::feel, sp.feelMs);
    if (! mine (cHuman, "HUMAN"))      setParam (id::human, sp.human);
    if (! mine (cStretch, "STRETCH"))  setParam (id::stretch, sp.stretch ? 1.0f : 0.0f);
    if (! mine (cTune, "TUNE"))        setParam (id::tune, sp.tune ? 1.0f : 0.0f);
    if (sp.tune)
    {
        const int si = scale::names().indexOf (sp.scale);
        if (! mine (cScale, "SCALE") && si >= 0) setParam (id::tuneScale, (float) si);
        if (! mine (cLock, "LOCK"))    setParam (id::tuneLock, sp.lock);
    }
    if (! mine (cHarmony, "HARMONY"))
    {
        setParam (id::harmony, (float) sp.harmony);
        if (sp.harmony > 0) setParam (id::harmLevel, sp.harmonyLevel);
    }
    if (! mine (cDub, "DUB"))          setParam (id::dub, 0.0f);
    // uno stile parlato non segue la melodia canticchiata (che resta caricata: MELODY la riaccende)
    if (spoken && getParam (id::melodyOn) > 0.5f && ! mine (cMelody, "MELODY")) setParam (id::melodyOn, 0.0f);
    if (! mine (cChant, "CHANT"))      script.chant = sp.chant;
    if (! mine (cMeter, "METER"))      script.meter = sp.meter;
    if (! mine (cCharacter, "CHARACTER"))
    {
        int n; auto* tab = characterTable (n);
        for (int i = 0; i < n; ++i) if (juce::String (tab[i].name) == sp.character) { applyCharacter (i); break; }
    }
    const int mi = Writer::moodNames().indexOf (sp.mood), ti = Writer::styleNames().indexOf (sp.textType);
    if (! mine (cMood, "TONE") && mi >= 0)          script.mood = mi;
    if (! mine (cIntensity, "INTENSITY"))           script.intensity = sp.intensity;
    if (! mine (cTextType, "TEXT TYPE") && ti >= 0) script.style = ti;

    applying.store (false);
    dirtySinceStyle.store (false);
    if (! keepMine) for (auto& t : touched) t.store (false);        // tutto impostato dallo stile: si riparte puliti
    rebuildScore();

    // una riga che dice che cosa è cambiato
    juce::String st = lead + sp.code + " " + sp.name + ": " + pattern ((int) getParam (id::pattern)).name + ", "
                      + unitNames()[juce::jlimit (0, 2, (int) getParam (id::unit))];
    if (getParam (id::stretch) > 0.5f) st << ", STRETCH";
    if (getParam (id::tune) > 0.5f)    st << ", TUNE " << scale::names()[(int) getParam (id::tuneScale)] << " " << (int) std::lround (getParam (id::tuneLock) * 100.0f) << "%";
    if ((int) getParam (id::harmony) > 0) st << ", " << harmonyNames()[(int) getParam (id::harmony)];
    if (getParam (id::feel) > 0.5f)    st << ", FEEL " << (int) std::lround (getParam (id::feel)) << " ms";
    { int n; auto* tab = characterTable (n); st << ", " << tab[juce::jlimit (0, n - 1, characterIndex)].name; }
    st << ", " << Writer::moodNames()[script.mood] << ".";
    if (! kept.isEmpty()) st << " Kept yours: " << kept.joinIntoString (", ") << ".";
    st << " UNDO = as it was.";
    setStatus (st);
    changed();
}

void TalkProcessor::undoStyle()
{
    if (! undo.valid) { setStatus ("Nothing to undo: no style has changed your controls yet."); return; }
    applying.store (true);
    for (auto& pr : undo.params)
        if (auto* prm = apvts.getParameter (pr.first))
            if (std::abs (prm->getValue() - pr.second) > 1.0e-6f)
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (pr.second);
                prm->endChangeGesture();
            }
    script.style = undo.textType; script.mood = undo.mood; script.intensity = undo.intensity;
    script.chant = undo.chant; script.meter = undo.meter; characterIndex = undo.characterIndex;
    styleProfile = undo.profile; autoProfile = undo.autoProfile; autoWhy = undo.autoWhy;
    for (int i = 0; i < cCount; ++i) touched[i].store (undo.touched[i]);
    applying.store (false);
    dirtySinceStyle.store (true);
    undo.valid = false;
    rebuildScore();
    setStatus ("Back to how it was before the style: your controls are yours again.");
    changed();
}

void TalkProcessor::setKeepMine (bool on)
{
    keepMine = on;
    juce::StringArray names;
    static const char* const label[cCount] = { "MODE", "PATTERN", "WORD/SYLLABLE", "SWING", "GATE", "ACCENT", "FLUID", "FEEL", "HUMAN", "STRETCH", "TUNE",
                                               "SCALE", "LOCK", "CHANT", "METER", "HARMONY", "DUB", "MELODY", "CHARACTER", "TONE", "INTENSITY", "TEXT TYPE" };
    for (int i = 0; i < cCount; ++i) if (touched[i].load()) names.add (label[i]);
    if (on) setStatus (names.isEmpty() ? juce::String ("KEEP MINE ON: from now on, the controls you change by hand are left alone when a style is set.")
                                       : "KEEP MINE ON: a style will not touch what you set by hand (" + names.joinIntoString (", ") + ").");
    else    setStatus ("KEEP MINE OFF: a style sets all of its controls.");
    changed();
}

//======================================================================================
// METRICA PROPRIA (CUSTOM) E CHIUSURA PIANA
//======================================================================================
const char* TalkProcessor::poolSteps (const juce::String& steps)
{
    const auto str = steps.toStdString();
    const juce::ScopedLock sl (stepLock);
    for (auto& e : stepPool) if (e == str) return e.c_str();
    stepPool.push_back (str);                              // std::deque: quelle già dentro non si spostano mai
    return stepPool.back().c_str();
}

void TalkProcessor::updateSteps()
{
    softActive.store (softEnd && (script.language == 2 || script.language == 5 || script.language == 6));
}

bool TalkProcessor::softEndActive() const noexcept
{
    const auto& pat = pattern ((int) getParam (id::pattern));
    return softEnd && (script.language == 2 || script.language == 5 || script.language == 6)
           && (int) getParam (id::unit) == 2 && ! pat.natural;
}

juce::String TalkProcessor::effectiveSteps (int* stepsPerBar, bool* softened) const
{
    const int pi = (int) getParam (id::pattern);
    const auto& pat = pattern (pi);
    if (stepsPerBar != nullptr) *stepsPerBar = juce::jmax (1, pat.stepsPerBar);
    juce::String steps = pi == customPatternIndex() ? customSteps : juce::String (pat.steps);
    bool soft = false;
    if (softEndActive())
    {
        const auto s2 = softEndSteps (steps, pat.stepsPerBar);
        soft = s2 != steps;
        steps = s2;
    }
    if (softened != nullptr) *softened = soft;
    return steps;
}

void TalkProcessor::setCustomSteps (const juce::String& raw, bool select)
{
    customSteps = normaliseSteps (raw);
    customPtr.store (poolSteps (customSteps));
    customSoftPtr.store (poolSteps (softEndSteps (customSteps, 16)));
    if (select && (int) getParam (id::pattern) != customPatternIndex()) setParam (id::pattern, (float) customPatternIndex());
    changed();
}

void TalkProcessor::setSoftEnd (bool on)
{
    softEnd = on;
    updateSteps();
    const bool lang = script.language == 2 || script.language == 5 || script.language == 6;
    if (! on)       setStatus ("SOFT END OFF: the pattern stays exactly as drawn.");
    else if (! lang) setStatus ("SOFT END ON. It works with Italian, Spanish and Brazilian words: a bar that ends on a strong hit gets one soft hit after it.");
    else if ((int) getParam (id::unit) != 2) setStatus ("SOFT END ON. It works BY SYLLABLE: pick SYLLABLE above the waveform.");
    else            setStatus ("SOFT END ON: a bar that ends on a strong hit gets one soft hit after it, so a line can end the way the language does.");
    changed();
}

void TalkProcessor::askPattern()
{
    if (isWorking()) return;
    if (aiKey.isEmpty() || ! script.useAi)
    {
        setStatus ("To have a pattern written for the track, the AI writer must be on (the AI button next to WRITE, and a key in SETUP).", true);
        return;
    }
    setStatus ("Claude is writing a pattern for this track...");
    const auto prompt = styles::patternPrompt (activeProfile(), script.brief, hostBpm.load(), Writer::languageNames()[script.language], Writer::mainPart (script.text));
    const auto key = aiKey, model = aiModel;
    juce::WeakReference<TalkProcessor> weak (this);
    runJob ([this, weak, prompt, key, model]
    {
        juce::String err;
        const auto reply = eleven.aiWrite (key, model, {}, prompt, err, "low");
        juce::MessageManager::callAsync ([weak, reply, err]
        {
            if (weak == nullptr) return;
            auto& p = *weak;
            // la risposta: una o due righe di 16 caratteri (il resto si ignora)
            juce::StringArray lines; lines.addLines (reply);
            juce::String steps;
            for (auto& l : lines)
            {
                const auto t = l.trim().retainCharacters ("Xx.");
                if (t.length() >= 12 && steps.length() < 32) steps << t.substring (0, 16).paddedRight ('.', 16);
            }
            if (! steps.containsAnyOf ("Xx")) { p.setStatus ("Claude did not send a pattern this time. " + err, true); return; }
            p.setCustomSteps (steps, true);
            p.setStatus ("CUSTOM pattern written by Claude (" + juce::String (p.customSteps.length() / 16) + (p.customSteps.length() > 16 ? " bars" : " bar")
                         + "). Click the dots to change it: one click = a hit, another = a strong hit, another = off.");
        });
    });
}

//======================================================================================
// AD-LIB: le esclamazioni dietro la voce principale
//======================================================================================
void TalkProcessor::setAdlib (Take::Ptr t)
{
    housekeeping();
    retire (adlibTake);
    if (t != nullptr) ensureSing (*t);
    adlibTake = t;
    engine.setAdlib (t.get());
}

juce::String TalkProcessor::adlibPreview() const
{
    return styles::adlibs (activeProfile(), script.language, 1);
}

void TalkProcessor::useTakeAsAdlib (int index)
{
    if (! juce::isPositiveAndBelow (index, takes.size())) { setStatus ("Select a take first.", true); return; }
    Take::Ptr t = takes[index];
    if (t->phrases.empty()) { setStatus ("This take has no phrases to play.", true); return; }
    setAdlib (t);
    setStatus ("AD-LIB: \"" + t->name + "\" plays from C5 up, one phrase per key (" + juce::String ((int) t->phrases.size()) + " phrases), over everything else.");
    changed();
}

void TalkProcessor::clearAdlib()
{
    setAdlib (nullptr);
    setStatus ("AD-LIB removed: the keys from C5 up are free again.");
    changed();
}

void TalkProcessor::makeAdlibs()
{
    if (isWorking()) return;
    if (elevenKey.isEmpty())   { setStatus ("Add your ElevenLabs key in SETUP first.", true); return; }
    if (! voiceA.isValid())    { setStatus ("Choose a voice first (VOICES).", true); return; }
    eleven.setKey (elevenKey);

    const bool aiOn = script.useAi && aiKey.isNotEmpty();
    const int prof = activeProfile();
    const auto builtIn = styles::adlibs (prof, script.language, juce::Random::getSystemRandom().nextInt64());
    const auto prompt = aiOn ? styles::adlibPrompt (prof, Writer::languageNames()[script.language], script.brief, Writer::mainPart (script.text)) : juce::String();
    const bool useB = script.duo && voiceB.isValid() && voiceB.id != voiceA.id;      // con la voce B accesa, le risposte sono sue
    SpeechRequest rq;
    rq.lines.push_back ({ useB ? voiceB : voiceA, {} });
    rq.model = voiceModel;
    rq.format = formatForTier (account.tier);
    rq.stability = juce::jlimit (0.0f, 1.0f, 1.0f - juce::jmax (0.5f, script.intensity));       // le esclamazioni vogliono una voce che si muove
    const auto folder = getTakesFolder();
    const auto key = aiKey, model = aiModel;
    const auto voiceName = rq.lines[0].voice.name;
    setStatus (aiOn ? "AD-LIB: Claude is writing them, then the voice records them..." : "AD-LIB: recording (" + juce::String (builtIn.length()) + " characters)...");
    juce::WeakReference<TalkProcessor> weak (this);

    runJob ([this, weak, rq, builtIn, prompt, key, model, folder, voiceName] () mutable
    {
        juce::String text = builtIn, err;
        if (prompt.isNotEmpty())
        {
            // sei righe corte, ognuna una frase a sé
            juce::StringArray in, out; in.addLines (Writer::tidy (eleven.aiWrite (key, model, {}, prompt, err, "low")));
            for (auto l : in)
            {
                l = l.trim();
                while (l.isNotEmpty() && (juce::CharacterFunctions::isDigit (l[0]) || l[0] == '.' || l[0] == ')' || l[0] == ' ')) l = l.substring (1);
                if (l.isEmpty() || l.length() > 40) continue;
                if (! (l.endsWithChar ('.') || l.endsWithChar ('?') || l.endsWithChar ('!') || l.endsWithChar (0x3002))) l << ".";
                if (out.size() < 8) out.add (l);
            }
            if (out.size() >= 3) text = out.joinIntoString ("\n");
        }
        rq.lines[0].text = text;
        rq.seed = (juce::int64) juce::Random::getSystemRandom().nextInt (0x7fffffff);
        auto res = eleven.speak (rq);
        if (! res.ok) { setStatus (res.error, true); return; }
        auto take = buildTake (res.audio, res.formatUsed, res.alignment.isValid() ? &res.alignment : nullptr, text, err);
        if (take == nullptr) { setStatus (err, true); return; }
        take->name = "ad-libs"; take->voiceName = voiceName; take->model = res.modelUsed; take->style = "AD-LIB"; take->adlib = true;
        juce::String saveErr;
        const bool saved = TakeStore::save (*take, folder, saveErr);
        if (! saved) addLog ("save: " + saveErr);
        const auto added = res.addedVoices;
        juce::MessageManager::callAsync ([weak, take, added, saved, saveErr]
        {
            if (weak == nullptr) return;
            auto& p = *weak;
            for (auto& a : added)
            {
                if (p.voiceA.id == a.first) { p.voiceA.id = a.second; p.voiceA.shared = false; }
                if (p.voiceB.id == a.first) { p.voiceB.id = a.second; p.voiceB.shared = false; }
            }
            p.takes.add (take);
            p.setAdlib (take);
            juce::String s = "AD-LIB ready: " + juce::String ((int) take->phrases.size()) + " phrases on the keys from C5 up. Play them over the take.";
            if (! saved) s << " Not saved to disk: " << saveErr;
            p.setStatus (s, ! saved);
            p.changed();
        });
        auto acc = eleven.account();
        juce::MessageManager::callAsync ([weak, acc] { if (weak != nullptr && acc.ok) { weak->account = acc; weak->changed(); } });
    });
}

//======================================================================================
// IL COPIONE, RIGA PER RIGA: detta, sussurrata, cantata
//======================================================================================
namespace
{
/** Smonta una riga: il prefisso A:/B:, il segno ~, e il resto. */
struct LineParts { juce::String indent, speaker, body; bool sung = false; };
LineParts splitLine (const juce::String& line)
{
    LineParts p;
    auto t = line.trimStart();
    p.indent = line.substring (0, line.length() - t.length());
    t = t.trimEnd();
    if (t.startsWithChar ('~')) { p.sung = true; t = t.substring (1).trimStart(); }
    if (t.length() >= 2 && t[1] == ':' && (t.startsWithIgnoreCase ("A:") || t.startsWithIgnoreCase ("B:"))) { p.speaker = t.substring (0, 2); t = t.substring (2).trimStart(); }
    if (t.startsWithChar ('~')) { p.sung = true; t = t.substring (1).trimStart(); }
    p.body = t;
    return p;
}

/** Le righe dette di un copione (senza segni, senza prefissi) e quali sono cantate. */
void spokenLinesOf (const juce::String& script, juce::StringArray& lines, std::vector<unsigned char>& sung)
{
    juce::StringArray raw; raw.addLines (Writer::mainPart (script));
    for (auto& l : raw)
    {
        const auto p = splitLine (l);
        if (p.body.isEmpty()) continue;
        lines.add (p.body); sung.push_back (p.sung ? 1 : 0);
    }
}
}

void TalkProcessor::markLines (int from, int to, int kind)
{
    if (from > to) std::swap (from, to);
    juce::StringArray lines; lines.addLines (script.text);
    int pos = 0, changedLines = 0;
    bool below = false;                                  // sotto la riga di trattini: righe di ricambio, non si segnano
    for (int i = 0; i < lines.size(); ++i)
    {
        const int a = pos, b = pos + lines[i].length();
        pos = b + 1;
        const auto trimmed = lines[i].trim();
        if (trimmed.length() >= 3 && trimmed.containsOnly ("-")) below = true;
        if (below || b < from || a > to || trimmed.isEmpty()) continue;
        auto p = splitLine (lines[i]);
        if (p.body.isEmpty()) continue;
        // un tag di sussurro in testa alla riga
        bool whisper = false;
        if (p.body.startsWithChar ('[') && p.body.containsChar (']'))
        {
            const int close = p.body.indexOfChar (']');
            if (p.body.substring (0, close).containsIgnoreCase ("whisper")) { whisper = true; p.body = p.body.substring (close + 1).trimStart(); }
        }
        if (kind == 0)      { p.sung = false; whisper = false; }
        else if (kind == 1) { whisper = ! whisper; if (whisper) p.sung = false; }
        else                { p.sung = ! p.sung;   if (p.sung) whisper = false; }
        juce::String out = p.indent;
        if (p.speaker.isNotEmpty()) out << p.speaker << " ";
        if (p.sung) out << "~ ";
        if (whisper) out << "[whispering] ";
        out << p.body;
        if (out != lines[i]) { lines.set (i, out); ++changedLines; }
    }
    if (changedLines == 0) { setStatus ("Put the cursor on a line of the script (or select a few lines) first."); return; }
    script.text = lines.joinIntoString ("\n");

    // se il take corrente è stato registrato da queste stesse righe, le righe cantate valgono subito (senza un altro TALK)
    bool live = false;
    if (auto t = currentTake(); t != nullptr && ! t->lineSung.empty())
    {
        juce::StringArray now, then; std::vector<unsigned char> sungNow, sungThen;
        spokenLinesOf (script.text, now, sungNow);
        spokenLinesOf (t->text, then, sungThen);
        auto strip = [] (juce::StringArray a) { for (auto& x : a) x = stripTags (x); return a; };
        if (now.size() == (int) t->lineSung.size() && strip (now) == strip (then))
        {
            for (size_t i = 0; i < sungNow.size(); ++i) t->lineSung[i] = sungNow[i];          // stessa lunghezza: nessuna memoria nuova mentre il suono legge
            saveTakeMap();
            live = true;
        }
    }
    static const char* const what[] = { "spoken (marks removed)", "whispered: the tag [whispering] goes to the voice at the next TALK",
                                        "sung (~): they follow STRETCH, TUNE and HARMONY, the other lines stay spoken" };
    juce::String st = juce::String (changedLines) + (changedLines == 1 ? " line " : " lines ") + what[juce::jlimit (0, 2, kind)] + ".";
    if (kind != 1) st << (live ? " It applies to this take already." : " Press TALK to record it that way.");
    setStatus (st);
    changed();
}

//======================================================================================
void TalkProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (commitWordSpeed()) saveTakeRates();              // la velocità della parola scelta va nel take prima che il progetto venga salvato
    auto state = apvts.copyState();
    state.removeChild (state.getChildWithName ("TTM"), nullptr);
    juce::ValueTree x ("TTM");
    x.setProperty ("ver", juce::String (TTM_VERSION), nullptr);      // dalla 0.6.0: con che versione è stato salvato
    x.setProperty ("word", script.word, nullptr);     x.setProperty ("text", script.text, nullptr);
    x.setProperty ("style", script.style, nullptr);   x.setProperty ("mood", script.mood, nullptr);
    x.setProperty ("length", script.length, nullptr); x.setProperty ("takesPerGo", script.takesPerGo, nullptr);
    x.setProperty ("intensity", script.intensity, nullptr);
    x.setProperty ("useAi", script.useAi, nullptr);
    x.setProperty ("aiChoice", 1, nullptr);                // dalla 0.6.4: "useAi" è una scelta fatta sapendolo (prima partiva spento)
    x.setProperty ("author", script.author, nullptr);     x.setProperty ("written", script.written, nullptr);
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
    x.setProperty ("styleProfile", styleProfile >= styles::first ? juce::String (styles::get (styleProfile - styles::first).code)
                                                                 : juce::String (styleProfile == styles::automatic ? "AUTO" : "OFF"), nullptr);
    x.setProperty ("autoProfile", autoProfile >= 0 ? juce::String (styles::get (autoProfile).code) : juce::String(), nullptr);
    x.setProperty ("autoWhy", autoWhy, nullptr);
    x.setProperty ("autoSig", juce::String (autoSig), nullptr);
    x.setProperty ("keepMine", keepMine, nullptr);
    { juce::String t; for (auto& f : touched) t << (f.load() ? "1" : "0"); x.setProperty ("touched", t, nullptr); }
    x.setProperty ("customSteps", customSteps, nullptr);
    x.setProperty ("softEnd", softEnd, nullptr);
    x.setProperty ("adlib", adlibTake != nullptr && adlibTake->file.existsAsFile() ? adlibTake->file.getFullPathName() : juce::String(), nullptr);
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
    // un progetto che si carica non deve toccare la parola che si stava regolando: WORD si stacca da lei
    if (commitWordSpeed()) saveTakeRates();
    selWord.store (-1);
    // un progetto salvato prima della 0.5.0 non ha FEEL e HUMAN: deve suonare com'era, quindi restano a zero
    const bool before050 = ! state.getChildWithProperty ("id", juce::String (id::human)).isValid();
    applying.store (true);                                 // i valori che tornano col progetto non sono "toccati a mano"
    apvts.replaceState (state);
    if (before050) { setParam (id::human, 0.0f); setParam (id::feel, 0.0f); }
    applying.store (false);

    if (x.isValid())
    {
        script.word = x["word"].toString();        script.text = x["text"].toString();
        script.style = (int) x["style"];           script.mood = (int) x["mood"];
        script.length = x.hasProperty ("length") ? (int) x["length"] : 1;
        script.takesPerGo = juce::jlimit (1, 3, x.hasProperty ("takesPerGo") ? (int) x["takesPerGo"] : 1);
        script.intensity = x.hasProperty ("intensity") ? (float) x["intensity"] : 0.5f;
        // i progetti salvati prima della 0.6.4 hanno l'AI spenta solo perché partiva spenta: con una chiave, si riaccende
        script.useAi = aiKey.isNotEmpty() && (x.hasProperty ("aiChoice") ? (bool) x["useAi"] : true);
        script.author = juce::jlimit (0, 2, (int) x["author"]);
        script.written = x["written"].toString();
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

        // STYLE, metrica propria, AD-LIB
        const auto sp = x["styleProfile"].toString();
        const int si = styles::indexOfCode (sp);
        styleProfile = si >= 0 ? si + styles::first : (sp == "AUTO" ? (int) styles::automatic : (int) styles::off);
        autoProfile = styles::indexOfCode (x["autoProfile"].toString());
        autoWhy = x["autoWhy"].toString();
        autoSig = x["autoSig"].toString().getLargeIntValue();
        keepMine = (bool) x["keepMine"];
        { const auto t = x["touched"].toString(); for (int i = 0; i < cCount; ++i) touched[i].store (i < t.length() && t[i] == '1'); }
        if (x.hasProperty ("customSteps")) { customSteps = normaliseSteps (x["customSteps"].toString()); customPtr.store (poolSteps (customSteps)); customSoftPtr.store (poolSteps (softEndSteps (customSteps, 16))); }
        softEnd = x.hasProperty ("softEnd") ? (bool) x["softEnd"] : false;          // un progetto di prima non l'aveva: la sua metrica resta com'era
        pendingAdlib = x["adlib"].toString();
        undo.valid = false;

        // 0.6.0: un progetto salvato con la 0.5.0 e uno stile rap ha ancora il disegno fisso di allora (BOOM BAP o
        // RHYME CHAIN, a sillabe), che è il flow che non andava. Passa da solo a quello nuovo (RAP BARS: una riga per
        // battuta), ma solo dove i comandi sono ancora quelli messi dallo stile: quelli regolati a mano restano.
        restoredNote = {};
        if (! x.hasProperty ("ver"))
            if (const int prof = activeProfile(); prof >= 0 && juce::String (styles::get (prof).family) == "RAP")
            {
                const auto& rap = styles::get (prof);
                const auto names = patternNames();
                const auto was = juce::String (rap.code) == "R1" ? juce::String ("BOOM BAP") : juce::String ("RHYME CHAIN");
                const int now = juce::jlimit (0, names.size() - 1, (int) getParam (id::pattern));
                const int bars = names.indexOf (rap.pattern);
                if (bars >= 0 && bars != now && names[now] == was && ! touched[cPattern].load())
                {
                    applying.store (true);
                    setParam (id::pattern, (float) bars);
                    if (! touched[cUnit].load())    setParam (id::unit, (float) rap.unit);
                    if (! touched[cSwing].load())   setParam (id::swing, rap.swing);
                    if (! touched[cAccent].load())  setParam (id::accent, rap.accent);
                    if (! touched[cFluid].load())   setParam (id::fluid, rap.fluid);
                    if (! touched[cStretch].load()) setParam (id::stretch, rap.stretch ? 1.0f : 0.0f);
                    if (! touched[cChant].load())   script.chant = rap.chant;
                    applying.store (false);
                    restoredNote = juce::String ("This set was saved with an older TALKTOME: ") + rap.code + " " + rap.name
                                 + " now uses the new rap flow, " + rap.pattern + " (one script line per bar). The old pattern, "
                                 + was + ", is still in the FLOW list.";
                }
            }
        updateSteps();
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
    Take::Ptr ad;
    if (pendingAdlib.isNotEmpty()) for (auto* t : takes) if (t->file.getFullPathName() == pendingAdlib) ad = t;
    setAdlib (ad);
    pendingAdlib = {};
    if (restoredNote.isNotEmpty()) { addLog (restoredNote); setStatus (restoredNote); restoredNote = {}; }
    changed();
}

//======================================================================================
juce::AudioProcessorEditor* TalkProcessor::createEditor() { return new TalkEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TalkProcessor(); }
