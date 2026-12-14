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
juce::String chantText (const juce::String& text);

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
    } script;
    ttm::VoiceInfo voiceA, voiceB;
    int characterIndex = 1;
    bool dragWet = true;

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
    void writeScript();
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

    ttm::FxChain fx;
    ttm::Eleven eleven;
    juce::ThreadPool pool { 1 };
    std::atomic<bool> working { false }, statusError { false };
    std::atomic<int> changes { 0 }, jobsQueued { 0 };
    juce::CriticalSection statusLock;
    juce::String status { "Type a word, pick a style, press WRITE." };
    juce::StringArray logLines;

    // i take sostituiti restano vivi qualche secondo: l'audio può ancora leggerli mentre sfumano
    struct Retired { ttm::Take::Ptr take; juce::int64 when; };
    std::vector<Retired> retired;
    ttm::Take::Ptr engineTake, previewTake;
    ttm::SingScore::Ptr engineScore;
    struct RetiredScore { ttm::SingScore::Ptr score; juce::int64 when; };
    std::vector<RetiredScore> retiredScores;
    juce::StringArray pendingTakeFiles; int pendingSelected = -1;
    juce::AudioBuffer<float> previewBuf;

    std::atomic<float>* pv (const char* paramId) const { return apvts.getRawParameterValue (paramId); }

    JUCE_DECLARE_WEAK_REFERENCEABLE (TalkProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkProcessor)
};
