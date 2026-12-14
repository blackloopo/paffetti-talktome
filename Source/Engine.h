// TALKTOME – il motore che suona i take: a tastiera (TAKE / PHRASES / WORDS) e a tempo (FLOW)
#pragma once
#include "Takes.h"
#include "Melody.h"
#include "Rhythm.h"
#include "Fx.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>

namespace ttm
{
struct PlaySettings
{
    int   mode = 0;                 // CLASSIC / 1-SHOT / SLICE / FLOW
    float pitch = 0;                // semitoni
    float start = 0, end = 1;       // ritaglio del take (0..1)
    bool  reverse = false;
    int   slicePlay = 0;            // SLICE: 0 TRIGGER (fino in fondo), 1 GATE (finché tieni il tasto), 2 THRU (prosegue nelle fette dopo)
    float attackMs = 1.5f, releaseMs = 80.0f;
    int   pattern = 0, rate = 1, breath = 0, unit = 0;
    float swing = 0, gate = 1.0f, accent = 0.3f;
    bool  loop = false;
    bool  fit = false;              // true: la parola successiva aspetta che quella in corso sia finita
    float fluid = 0.0f;             // FLOW: 0 = parole staccate, 1 = legate (sfumano, e dove il parlato è continuo non si taglia)
    // SING
    bool  stretch = false;          // le parole si allungano / accorciano per riempire il loro spazio (l'intonazione non cambia)
    bool  tune = false;             // intonazione agganciata a una scala o al tasto suonato
    int   key = 9, scale = 6;       // tonalità (0 = C) e scala (0 = PLAYED KEY, vedi scale::names)
    float lock = 0.7f;              // quanto la nota resta ferma (0 = cantilena naturale spostata sulle note, 1 = nota fissa)
    float formant = 0.0f;           // timbro, in semitoni (0 = naturale)
    bool  melody = false;           // FLOW: le sillabe seguono la melodia caricata (note e ritmo), non la metrica
};

struct Transport
{
    double bpm = 120.0, ppq = 0.0, barBeats = 4.0;
    bool playing = false;
};

class Engine
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Chiamata dal thread dei messaggi. Il take deve restare vivo per almeno 2 secondi dopo essere stato sostituito. */
    void setTake (const Take* t) noexcept                { takePtr.store (t); }
    const Take* getTake() const noexcept                 { return takePtr.load(); }
    /** La partitura (sillabe sulle note della melodia). Stesse regole del take: deve restare viva 2 secondi dopo la sostituzione. */
    void setScore (const SingScore* s) noexcept           { scorePtr.store (s); }

    /** out: 2 canali, già azzerati. */
    void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, const Transport&, const PlaySettings&);

    void audition (bool start) noexcept                  { auditionCmd.store (start ? 1 : 2); }
    /** Fa sentire un pezzo del take (una parola, una frase). */
    void auditionRegion (int startSample, int endSample) noexcept { audA.store (startSample); audB.store (endSample); auditionCmd.store (3); }
    bool isBusy() const noexcept                         { return busy.load(); }

    // per l'interfaccia
    std::atomic<float> playhead { -1.0f };               // posizione nel take (0..1) della voce più recente
    std::atomic<int>   flowStep { -1 };                  // passo corrente del disegno ritmico

    static constexpr int baseNote = 36;                  // C1: prima frase / prima parola

private:
    struct Voice
    {
        bool on = false, releasing = false, reverse = false;
        int kind = 0, note = -1;
        const Take* take = nullptr;
        double pos = 0, inc = 1;
        int rStart = 0, rEnd = 0, gateLeft = -1;
        float gain = 1, env = 0, attInc = 1, relInc = 0.01f;
        juce::uint32 age = 0;
        // SING: la voce viene ricostruita un periodo alla volta (vedi renderSing)
        bool sing = false, liveNote = false, wasVoiced = false, melody = false;
        const PitchMap* pm = nullptr;
        double src = 0, untilGrain = 0;      // dove si legge nel take; campioni che mancano al prossimo periodo
        int mark = 0, syl = 0, latency = 480, ringPos = 0, tail = -1;
        int stretchFrom = 0;                 // prima di questo punto (l'appoggio) niente allungamento
        float stretchV = 1, stretchU = 1;    // allungamento dei tratti con voce / senza voce
        float noteSemis = 0;                 // trasposizione data dal tasto
        int singNote = 60;                   // il tasto suonato (per PLAYED KEY)
        float curNote = -1000.0f;            // nota corrente, lisciata
        juce::uint32 rng = 12345;
    };
    struct Unit { int start = 0, end = 0, anchor = 0; bool sentenceEnd = false; double tSec = 0; juce::int64 offStep = 0; };

    enum { kKey = 0, kFlow = 1, kAudition = 2 };
    enum { maxVoices = 16, maxUnits = 1024, ringSize = 4096, ringMask = ringSize - 1 };
    struct SingPlan { float sv = 1, su = 1; int from = 0; bool liveNote = false; int note = 60; float noteSemis = 0; bool melody = false; };

    Voice* startVoice (const Take*, int kind, int note, int rStart, int rEnd, double semis, float gain, const PlaySettings&, int gateSamples, int startAt = -1,
                       const SingPlan* plan = nullptr);
    bool singOn (const PlaySettings&, const Take*) const noexcept;
    int singLatency (const Take*) const noexcept;
    void renderSing (Voice&, float* L, float* R, int from, int to);
    void emitGrain (Voice&, float* ring);
    void render (juce::AudioBuffer<float>& out, int from, int to);
    void releaseVoices (int kind, int note, float releaseMs);
    void noteOn (int note, float vel, const Take*, const PlaySettings&, const Transport&, int samplePos);
    void noteOff (int note, const PlaySettings&);
    void buildUnits (const Take*, const PlaySettings&);
    void startFlow (int note, float vel, const Take*, const PlaySettings&, const Transport&, int samplePos);
    void flowTrigger (const Take*, const PlaySettings&, const Transport&, int samplePos);
    void flowTriggerScore (const Take*, const PlaySettings&, const Transport&, int samplePos);
    double preBeatsFor (const Take*, const Unit&, const PlaySettings&, const Transport&, double gapBeats) const;
    double beatAt (int samplePos) const noexcept          { return blockBeat0 + (double) samplePos * beatsPerSample; }

    double sr = 48000.0;
    std::atomic<const Take*> takePtr { nullptr };
    std::atomic<const SingScore*> scorePtr { nullptr };
    const Take* lastTake = nullptr;
    Voice voices[maxVoices];
    float rings[maxVoices][ringSize] = {};
    PlaySettings rps;                        // le impostazioni del blocco in corso (lette mentre si suona)
    int held[16] = {}; int heldCount = 0;    // tasti tenuti (FLOW con TUNE: cambiare tasto cambia nota senza ripartire)
    juce::uint32 ageCounter = 0;
    std::atomic<int> auditionCmd { 0 }, audA { 0 }, audB { 0 };
    std::atomic<bool> busy { false };

    // flow
    struct Flow
    {
        bool active = false, natural = false;
        int note = -1, next = 0; float vel = 1;
        juce::int64 step = 0, startStep = 0;
        double nextBeat = 0;
        double pre = 0;              // di quanti battiti la prossima parola parte prima del suo passo (la consonante prima della vocale)
        const SingScore* score = nullptr;   // se c'è, si suona la partitura (MELODY)
        int ev = 0; double origin = 0; float melNote = 60.0f;
    } flow;
    StepClock clock;
    Unit units[maxUnits];
    int unitCount = 0;
    double freeBeat = 0, blockBeat0 = 0, beatsPerSample = 0, expectedBeat = 0;
    int lastPattern = -1, lastRate = -1, lastUnit = -1;
    void resyncFlow (double nowBeat);
};

/** Stampa offline: suona il take (o il flow) con o senza il carattere e restituisce l'audio stereo.
    Per il flow la lunghezza viene arrotondata a battute intere al tempo dato. */
juce::AudioBuffer<float> renderOffline (const Take& take, PlaySettings ps, const FxParams* fxOrNull,
                                        double bpm, double sampleRate, const SingScore* score = nullptr);
}
