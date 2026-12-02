// TALKTOME – il cuore del plugin: stato, lavori in background (scrittura, voce), audio
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"
#include "Rhythm.h"
#include "Takes.h"
#include "Engine.h"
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
    } script;
    ttm::VoiceInfo voiceA, voiceB;
    int characterIndex = 1;
    bool dragWet = true;

    //---- impostazioni globali (fuori dal progetto di Live: la chiave non finisce nei set)
    juce::String elevenKey, aiKey, aiModel { "claude-sonnet-5-5" }, voiceModel { "eleven_v4" }, takesFolder;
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
    juce::StringArray pendingTakeFiles; int pendingSelected = -1;
    juce::AudioBuffer<float> previewBuf;

    std::atomic<float>* pv (const char* paramId) const { return apvts.getRawParameterValue (paramId); }

    JUCE_DECLARE_WEAK_REFERENCEABLE (TalkProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TalkProcessor)
};
