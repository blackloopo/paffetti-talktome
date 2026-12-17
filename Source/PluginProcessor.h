// TALKTOME – il cuore del plugin: stato, lavori in background (scrittura, voce), audio
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "Rhythm.h"
#include "Takes.h"
#include "Engine.h"
#include "Melody.h"
#include "Fx.h"
#include "Writer.h"
#include "Eleven.h"
#include "Styles.h"
#include <deque>
#include <string>

namespace ttm
{
struct Character
{
    const char* name;
    float loCut, hiCut, grit, drive, wobble, squash, noise; int noiseType;
    float echo; int echoDiv; float echoFb, space, size;
};
const Character* characterTable (int& count);
}

/** CHANT: aggiunge al testo la richiesta di una lettura a cantilena (sulla prima riga e poi ogni tre). */
juce::String chantText (const juce::String& text, const juce::String& rapTag = {});

class TalkProcessor : public juce::AudioProcessor
{
public:
    TalkProcessor();
    ~TalkProcessor() override;

    //---- audio
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                              { return true; }
    const juce::String getName() const override                  { return "TALKTOME"; }
    bool acceptsMidi() const override                            { return true; }
    bool producesMidi() const override                           { return false; }
    bool isMidiEffect() const override                           { return false; }
    double getTailLengthSeconds() const override                 { return 8.0; }
    int getNumPrograms() override                                { return 1; }
    int getCurrentProgram() override                             { return 0; }
    void setCurrentProgram (int) override                        {}
    const juce::String getProgramName (int) override             { return {}; }
    void changeProgramName (int, const juce::String&) override   {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    //---- copione (thread dei messaggi)
    struct Script
    {
        juce::String word, text;
        int style = 0, mood = 0, length = 1, takesPerGo = 1;
        float intensity = 0.5f;
        bool useAi = false;
        int language = 0;            // 0 = inglese; poi patois, brasiliano, giapponese, cinese, italiano, spagnolo, francese
        bool duo = false;            // voce B accesa: anche senza A:/B: le righe si alternano fra A e B
        bool meter = false;          // SING / METER: lo scrittore conta le sillabe (sulla melodia, o sui colpi della metrica)
        bool chant = false;          // SING / CHANT: la voce legge a cantilena, a tempo (tag aggiunti al momento di TALK)
        juce::String brief;          // il pezzo raccontato a parole (per lo scrittore AI); resta nel progetto di Live
        // 0.6.4: chi ha scritto il testo che c'è nel riquadro (si vede accanto a "2 THE SCRIPT")
        int author = 0;              // 0 = scritto a mano (o non si sa), 1 = lo scrittore interno, 2 = Claude
        juce::String written;        // il testo com'era appena scritto: serve a capire se dopo è stato ritoccato
    } script;
    /** Chi ha scritto il testo nel riquadro, in due parole per l'interfaccia. kind: 0 niente, 1 a mano, 2 scrittore interno, 3 Claude. */
    juce::String authorTag (int& kind) const;
    ttm::VoiceInfo voiceA, voiceB;
    int characterIndex = 1;
    bool dragWet = true;

    //---- STYLE: i profili dell'Atlante delle voci (vedi Styles.h)
    int styleProfile = 0;                 // voce del selettore: 0 = OFF, 1 = AUTO, poi i profili
    int autoProfile = -1;                 // con AUTO: il profilo scelto all'ultimo WRITE (-1 = non ancora)
    juce::String autoWhy;                 // e perché
    bool keepMine = false;                // KEEP MINE: un profilo non tocca i comandi regolati a mano
    /** I comandi che un profilo imposta (per sapere quali sono stati toccati a mano). */
    enum Ctl { cMode, cPattern, cUnit, cSwing, cGate, cAccent, cFluid, cFeel, cHuman, cStretch, cTune, cScale, cLock,
               cChant, cMeter, cHarmony, cDub, cMelody, cCharacter, cMood, cIntensity, cTextType, cCount };
    void touch (Ctl c) noexcept                      { if (! applying.load()) { touched[c].store (true); dirtySinceStyle.store (true); } }
    bool isTouched (Ctl c) const noexcept            { return touched[c].load(); }
    /** Dal selettore: un profilo si applica subito, AUTO aspetta il prossimo WRITE, OFF non tocca niente. */
    void setStyle (int menuIndex);
    void applyProfile (int profile, const juce::String& lead);
    bool canUndoStyle() const noexcept               { return undo.valid; }
    void undoStyle();
    void setKeepMine (bool on);
    /** Il profilo che vale adesso per chi scrive (-1 = nessuno). */
    int activeProfile() const noexcept;
    /** Due righe per l'interfaccia: che cos'è lo stile scelto, e il consiglio sulla voce. */
    juce::String styleLine() const;

    //---- metrica propria (CUSTOM) e chiusura piana
    juce::String customSteps { "X..x..x.X.x....." };
    bool softEnd = true;                  // SOFT END: in italiano, spagnolo e brasiliano le battute chiudono su un colpo debole
    void setCustomSteps (const juce::String& raw, bool select);
    void setSoftEnd (bool on);
    bool softEndActive() const noexcept;  // vale adesso? (interruttore acceso, lingua giusta, BY SYLLABLE)
    /** Il disegno che il motore sta usando adesso: tabella, CUSTOM o chiusura piana. */
    juce::String effectiveSteps (int* stepsPerBar = nullptr, bool* softened = nullptr) const;
    /** Claude scrive una metrica per il pezzo: diventa CUSTOM. */
    void askPattern();

    //---- parole tue: il quaderno (fuori dal progetto, vale in tutti i set)
    juce::String myWords;

    //---- AD-LIB: un take di esclamazioni da suonare dai tasti da C5 in su
    ttm::Take::Ptr adlibTake;
    /** Scrive le esclamazioni (Claude, se l'AI è accesa) e le registra: costa crediti come un TALK. */
    void makeAdlibs();
    void useTakeAsAdlib (int index);
    void clearAdlib();
    /** Le esclamazioni che verrebbero registrate senza l'AI (per dire quanto costa). */
    juce::String adlibPreview() const;

    //---- copione, riga per riga
    /** Segna le righe fra due posizioni del copione: 0 = detta (toglie i segni), 1 = sussurrata, 2 = cantata. */
    void markLines (int from, int to, int kind);
    /** Con una melodia: quante note sono più lunghe di quanto questo take riesce a tenere bene (0 = nessuna). */
    int longNotes = 0;

    //---- impostazioni globali (fuori dal progetto di Live: la chiave non finisce nei set)
    juce::String elevenKey, aiKey, aiModel { "claude-sonnet-5-5" }, voiceModel { "eleven_v4" }, takesFolder;
    //---- scrittore AI: la chiave è stata provata davvero?
    bool aiOk = false, aiChecking = false;      // aiOk: questa chiave con questo modello ha già scritto qualcosa
    juce::String aiCheck;                        // l'ultimo errore della prova (vuoto = nessuno)
    juce::String aiTestedSig;                    // impronta di chiave + modello dell'ultima prova riuscita
    juce::String aiSignature() const;
    /** Da chiamare quando chiave o modello cambiano: aggiorna aiOk senza chiamare nessuno. */
    void aiSettingsChanged();
    /** Prova vera (una richiesta minima). force = anche se questa chiave era già stata provata. */
    void checkAi (bool force);
    void loadSettings();
    void saveSettings();
    juce::File getTakesFolder() const;

    //---- account e voci
    ttm::Account account;
    std::vector<ttm::VoiceInfo> myVoices, libraryResults;
    bool libraryHasMore = false;
    juce::String libraryError;
    void refreshAccount();
    void refreshVoices();
    /** language: "" = qualsiasi. fallback: seconda ricerca da aggiungere se la prima trova poche voci. */
    void searchLibrary (const juce::String& query, const juce::String& gender, const juce::String& age,
                        const juce::String& language, int page, const juce::String& fallback = {});
    void previewVoice (const ttm::VoiceInfo&);
    void stopPreview();

    //---- copione e voce
    void writeScript()                               { writeScript (false); }
    void talk();

    //---- take
    juce::ReferenceCountedArray<ttm::Take> takes;
    int selectedTake = -1;
    ttm::Take::Ptr currentTake() const   { return takes[selectedTake]; }
    /** Sposta a mano un taglio del take corrente (inizio o fine di una parola). Torna il valore applicato. */
    int moveCut (int wordIndex, bool isEnd, int newSample);
    /** Rimette i tagli automatici del take corrente. */
    void restoreCuts();
    void saveTakeMap();
    //---- SPEED / WORD: la velocità di ogni parola (vedi PluginProcessor.cpp)
    std::atomic<int> selWord { -1 };      // la parola scelta nel take corrente (-1 = nessuna): è quella che gira WORD
    /** Sceglie una parola del take corrente (-1 = nessuna): WORD si mette sul suo valore. */
    void selectWord (int index);
    /** Scrive nel take quello che dice WORD per la parola scelta. true = è cambiato qualcosa. */
    bool commitWordSpeed();
    /** La velocità di una parola com'è adesso (quella scelta: il comando; le altre: quella scritta). */
    float wordSpeedOf (int index) const;
    void saveTakeRates();
    /** Tutte le parole del take corrente tornano alla loro velocità. */
    void resetWordSpeeds();
    void selectTake (int index);
    void deleteTake (int index);
    void importTake (const juce::File& wav);

    // MELODY: una melodia canticchiata, riconosciuta da un file audio
    ttm::Melody::Ptr melody;
    int fit = 1;                          // come adattare le parole alle note (vedi ttm::fitNames)
    void importMelody (const juce::File& audioFile);
    void clearMelody();
    void setMelodyRhythm (int mode);
    void setFit (int f);
    /** Ritocchi a mano della melodia: una nota in meno (la più corta si fonde con la vicina) / di nuovo come riconosciuta. */
    void simplifyMelody();
    void restoreMelody();
    void rebuildScore();
    /** Le sillabe che ogni riga dovrebbe avere: dalle frasi della melodia, o dai colpi della metrica scelta. */
    std::vector<int> meterTargets() const;
    /** RAP BARS: il conto delle sillabe è "circa" (quante ne tiene una battuta a questo tempo), non esatto. */
    bool meterIsRange() const;
    /** Le voci adatte allo stile scelto, nella lingua del testo (vuoto = nessuno stile). */
    std::vector<ttm::StyleVoice> styleVoices() const  { return ttm::styles::voices (activeProfile(), script.language); }
    juce::String meterHint() const;
    /** La metrica scelta in FLOW, battuta per battuta: S = colpo forte, w = colpo debole (vuoto per le NATURAL). */
    juce::StringArray patternShape() const;
    double getHostBpm() const { return hostBpm.load(); }
    /** Quanti scatti ha la partitura che il motore sta usando (0 = nessuna). */
    int scoreEventCount() const { return engineScore != nullptr ? (int) engineScore->events.size() : 0; }
    void audition (bool start);
    /** Prepara il file da trascinare in Live (take oppure flow stampato a tempo). */
    juce::File makeDragFile (juce::String& error);

    void applyCharacter (int index);
    void setParam (const char* paramId, float value);
    float getParam (const char* paramId) const;

    //---- stato per l'interfaccia
    bool isWorking() const noexcept                 { return working.load(); }
    juce::String getStatus() const                  { const juce::ScopedLock sl (statusLock); return status; }
    bool statusIsError() const noexcept             { return statusError.load(); }
    void setStatus (const juce::String&, bool isError = false);
    juce::StringArray getLog() const                { const juce::ScopedLock sl (statusLock); return logLines; }
    /** Tutto quello che serve per capire da fuori che cosa è successo: versione, impostazioni, il copione, le stesure
        dell'ultimo WRITE, il take, il registro. È quello che copia COPY LOG. Le chiavi non ci sono mai. */
    juce::String report() const;
    void setDrafts (const juce::String& d)          { const juce::ScopedLock sl (statusLock); lastDrafts = d; }
    juce::String getDrafts() const                  { const juce::ScopedLock sl (statusLock); return lastDrafts; }
    void addLog (const juce::String&);
    int getChangeCount() const noexcept             { return changes.load(); }
    void changed() noexcept                         { ++changes; }
    void housekeeping();                            // chiamata dal timer dell'interfaccia

    std::atomic<float> outLevel { 0.0f };
    std::atomic<double> hostBpm { 120.0 };
    ttm::Engine engine, previewEngine;

    ttm::PlaySettings readPlaySettings() const;
    ttm::FxParams readFxParams() const;

private:
    void runJob (std::function<void()> job);
    void swapEngineTake (ttm::Take::Ptr newTake);
    void applyRestoredState();
    void writeScript (bool afterAuto);
    void setAdlib (ttm::Take::Ptr);

    // STYLE: quali comandi sono stati toccati a mano, e com'era tutto prima dell'ultimo stile (per UNDO)
    struct TouchListener : juce::AudioProcessorValueTreeState::Listener
    {
        explicit TouchListener (TalkProcessor& o) : owner (o) {}
        void parameterChanged (const juce::String& parameterID, float) override;
        TalkProcessor& owner;
    } touchListener { *this };
    std::atomic<bool> touched[cCount];
    std::atomic<bool> applying { false };
    std::atomic<bool> dirtySinceStyle { true };      // qualcosa è stato regolato a mano dopo l'ultimo stile (o nessuno stile ancora)
    struct StyleSnapshot
    {
        bool valid = false;
        std::vector<std::pair<juce::String, float>> params;      // ogni parametro, da 0 a 1
        int textType = 0, mood = 0, characterIndex = 0, profile = 0, autoProfile = -1;
        float intensity = 0.5f;
        bool chant = false, meter = false, touched[cCount] = {};
        juce::String autoWhy;
    } undo;
    void takeSnapshot();
    juce::int64 autoSig = 0;              // da cosa è stato scelto l'ultimo stile di AUTO (se non cambia, non si richiede)
    juce::int64 autoSignature() const;

    // metriche fuori tabella: stringhe che il suono legge senza chiedere memoria; non vengono mai liberate
    std::deque<std::string> stepPool;
    juce::CriticalSection stepLock;
    std::atomic<const char*> customPtr { nullptr }, customSoftPtr { nullptr };
    std::atomic<bool> softActive { false };          // interruttore acceso e lingua giusta (BY SYLLABLE lo guarda il suono)
    const char* poolSteps (const juce::String&);
    void updateSteps();

    ttm::FxChain fx;
    ttm::Eleven eleven;
    juce::ThreadPool pool { 1 };
    std::atomic<bool> working { false }, statusError { false };
    std::atomic<int> changes { 0 }, jobsQueued { 0 };
    juce::CriticalSection statusLock;
    juce::String status { "Type a word, pick a style, press WRITE." };
    juce::StringArray logLines;
    juce::String lastDrafts;                      // le stesure dell'ultimo WRITE con l'AI (prima, segni trovati, seconda), per il rapporto

    // i take sostituiti restano vivi qualche secondo: l'audio può ancora leggerli mentre sfumano
    // (e finché il motore non è andato avanti di almeno un secondo di audio: a motore fermo le voci non sfumano)
    struct Retired { ttm::Take::Ptr take; juce::int64 when; juce::int64 mark = 0; bool preview = false; };
    std::vector<Retired> retired;
    void retire (ttm::Take::Ptr, bool preview = false);
    ttm::Take::Ptr engineTake, previewTake;
    ttm::SingScore::Ptr engineScore;
    struct RetiredScore { ttm::SingScore::Ptr score; juce::int64 when; juce::int64 mark = 0; };
    std::vector<RetiredScore> retiredScores;
    juce::StringArray pendingTakeFiles; int pendingSelected = -1;
    juce::String pendingAdlib;
    juce::String restoredNote;                        // che cosa è stato aggiornato caricando un progetto di una versione precedente
    juce::AudioBuffer<float> previewBuf;

    std::atomic<float>* pv (const char* paramId) const { return apvts.getRawParameterValue (paramId); }

    JUCE_DECLARE_WEAK_REFERENCEABLE (TalkProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkProcessor)
};
