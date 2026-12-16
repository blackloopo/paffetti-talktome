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
    // 0.5.0
    const char* stepsOverride = nullptr;  // un disegno al posto di quello della tabella (CUSTOM, chiusura piana); la stringa non viene mai liberata
    float feelMs = 0.0f;            // FEEL: di quanti millisecondi le parole cadono dietro al beat
    float human = 0.0f;             // HUMAN: 0 = esatto; su = tempi, livelli e intonazione si muovono come in una voce vera
    int   harmony = 0;              // voci in più sotto quella principale (vedi harmonyNames)
    float harmonyLevel = 0.45f;
    bool  dub = false;              // DUB VERSION: parlano solo i colpi forti, il resto lo riempie l'eco
    // 0.6.3
    float speed = 1.0f;             // SPEED: quanto in fretta parla la voce (1 = com'è). L'intonazione non cambia.
    int   selWord = -1;             // WORD: la parola scelta nel take corrente (-1 = nessuna)...
    float wordSpeed = 1.0f;         // ...e la sua velocità, letta dal comando mentre lo si gira (poi viene scritta nel take)
};

inline juce::StringArray harmonyNames()
{
    return { "HARMONY OFF", "3RD UP", "5TH UP", "3RD + 5TH", "OCTAVE DOWN", "OCTAVE UP", "OCTAVES" };
}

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
    /** AD-LIB: un secondo take (esclamazioni, risposte) che si suona dai tasti da C5 in su, una frase per tasto,
        sopra tutto il resto. Stesse regole del take: deve restare vivo 2 secondi dopo la sostituzione. */
    void setAdlib (const Take* t) noexcept                { adlibPtr.store (t); }
    const Take* getAdlib() const noexcept                 { return adlibPtr.load(); }

    /** out: 2 canali, già azzerati. */
    void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, const Transport&, const PlaySettings&);

    void audition (bool start) noexcept                  { auditionCmd.store (start ? 1 : 2); }
    /** Fa sentire un pezzo del take (una parola, una frase). */
    void auditionRegion (int startSample, int endSample) noexcept { audA.store (startSample); audB.store (endSample); auditionCmd.store (3); }
    bool isBusy() const noexcept                         { return busy.load(); }
    /** Quanti campioni ha suonato finora: chi tiene in vita un take sostituito lo libera solo dopo che il motore
        è andato avanti (se l'audio è fermo le voci non sfumano, e il take deve restare dov'è). */
    juce::int64 processed() const noexcept               { return processedSamples.load(); }

    // per l'interfaccia
    std::atomic<float> playhead { -1.0f };               // posizione nel take (0..1) della voce più recente
    std::atomic<int>   flowStep { -1 };                  // passo corrente del disegno ritmico
    std::atomic<int>   sliceHit { -1 }, sliceSeq { 0 };  // SLICE: l'ultima parola suonata da un tasto, e quante volte è successo
    /** Solo per le prove: lo stretch "semplice" (stessa velocità per tutto, periodi ripetuti, soffi a finestra piena),
        per misurare di quanto quello vero è meglio. Nel plugin resta sempre spento. */
    static inline bool plainStretch = false;
    /** Solo per le prove: dove cade ogni pezzo (parola, frase o sillaba) in FLOW. Nel plugin resta sempre vuoto. */
    struct FlowHit { int unit = 0, start = 0, end = 0; double beat = 0, land = 0; bool accent = false, muted = false; };
    static inline std::vector<FlowHit>* flowTrace = nullptr;

    /** RAP BARS: dove vanno le parole di una riga. onsetSec = dove attaccano nel parlato (secondi, in ordine);
        stepSec = quanto dura un sedicesimo. Scrive per ogni parola il passo, contato dall'inizio della prima battuta
        della riga, e quanto il suo posto naturale dista da quel passo (in passi). Torna quante battute prende la riga
        e di quanto è stata stretta (< 1) o allargata (> 1). */
    struct BarFit { int bars = 1; double scale = 1.0; };
    static BarFit fitLine (const double* onsetSec, int count, double stepSec, juce::int64* stepOut, float* residOut, int barsPerLine = 1) noexcept;
    /** RAP BARS: quante battute prende ogni riga, decise una volta per tutto il testo dalla riga "di mezzo" (così il
        passo è lo stesso dall'inizio alla fine): una, se quella riga non va stretta sotto il 55%; altrimenti due, o quattro. */
    static int barsPerLine (double medianLineSec, double stepSec) noexcept;

    static constexpr int baseNote = 36;                  // C1: prima frase / prima parola
    static constexpr int adlibNote = 84;                 // C5: prima frase del take AD-LIB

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
        // 0.5.0
        bool say = false;                    // riga "detta" dentro un take misto: niente intonazione, niente allungamento
        int harm = 0;                        // voce d'armonia: 1 terza sopra, 2 quinta sopra, 3 ottava sotto, 4 ottava sopra
        float panL = 1.0f, panR = 1.0f;
        float scoop = 0.0f;                  // HUMAN: la nota viene presa da sotto, di tanto (semitoni)
        float drift = 0.0f, driftTarget = 0.0f, vibPhase = 0.0f;
        double voicedSec = 0.0, driftLeft = 0.0;
        // 0.6.3: SPEED e WORD
        bool autoRate = false;               // la durata segue SPEED e la velocità di ogni parola (vedi planSegment)
        bool segGap = false;                 // si sta leggendo la pausa fra due parole: lì vale SPEED e basta
        int segA = 0, segB = -1, word = 0;   // il tratto (una parola, o una pausa) per cui valgono i numeri qui sotto
        float amount = 0.0f, uniform = 0.0f; // vedi PitchMap::stretchPlan
        float segL = 1.0f, segSpeed = -1.0f, segRate = -1.0f;
        int lastK = -1, prevK = -1;          // gli ultimi due periodi usati: lo stesso non suona mai due volte di fila
        juce::uint32 grainNo = 0;
        double gapOut = 0.0;                 // campioni d'uscita fra la finestra di prima e quella che sta per partire
        double leftHalf = 0.0;               // se > 0: la prossima finestra sale in questo tempo (dopo un "ponte")
    };
    struct Unit
    {
        int start = 0, end = 0, anchor = 0; bool sentenceEnd = false; double tSec = 0; juce::int64 offStep = 0; bool say = false;
        // 0.6.0
        int line = 0;                // la riga del copione a cui appartiene
        bool lineEnd = false;        // è l'ultima della sua riga
        float fit = 0.0f;            // RAP BARS: di quanto la sua riga è stata stretta (< 1) o allargata (> 1); 0 = non si applica
        float resid = 0.0f;          // RAP BARS: quanto il suo posto naturale dista dal sedicesimo su cui è stata messa (in passi)
        // 0.6.3: i tempi "come li dice adesso" (con SPEED e la velocità di ogni parola). tSec è già così.
        double sSec = 0;             // quando comincia
        double dSec = 0;             // quanto dura dall'appoggio alla fine
        float L = 1.0f;              // di quanto è più lunga (> 1) o più corta (< 1) del naturale
    };

    enum { kKey = 0, kFlow = 1, kAudition = 2, kAdlib = 3 };
    enum { maxVoices = 16, maxUnits = 1024, ringSize = 4096, ringMask = ringSize - 1 };
    /** Come va suonata una voce ricostruita. autoRate: la durata segue SPEED e la velocità delle parole; altrimenti
        valgono sv / su (la parola deve riempire uno spazio preciso: STRETCH in FLOW, MELODY). */
    struct SingPlan { float sv = 1, su = 1; int from = 0; bool liveNote = false; int note = 60; float noteSemis = 0; bool melody = false; bool autoRate = true; };

    Voice* startVoice (const Take*, int kind, int note, int rStart, int rEnd, double semis, float gain, const PlaySettings&, int gateSamples, int startAt = -1,
                       const SingPlan* plan = nullptr);
    bool singOn (const PlaySettings&, const Take*) const noexcept;
    /** C'è una velocità da applicare (SPEED diverso da 100%, o una parola con la sua)? */
    bool rateOn (const PlaySettings&, const Take*) const noexcept;
    /** La velocità di una parola: quella scritta nel take, o quella del comando WORD se è la parola scelta. */
    float wordRate (const Take*, int word, const PlaySettings&) const noexcept;
    /** Prepara i numeri per il tratto (parola o pausa) in cui la voce sta leggendo. */
    void planSegment (Voice&);
    int singLatency (const Take*) const noexcept;
    void renderSing (Voice&, float* L, float* R, int from, int to);
    void emitGrain (Voice&, float* ring);
    /** Somma nel buffer della voce una finestra presa dal take attorno a centre: sale in hl campioni d'uscita, scende in hr. */
    void addWindow (Voice&, float* ring, double centre, double step, double hl, double hr, float gain, bool loose, bool backwards) const;
    void render (juce::AudioBuffer<float>& out, int from, int to);
    void releaseVoices (int kind, int note, float releaseMs);
    void noteOn (int note, float vel, const Take*, const PlaySettings&, const Transport&, int samplePos);
    void noteOff (int note, const PlaySettings&);
    void buildUnits (const Take*, const PlaySettings&);
    void startFlow (int note, float vel, const Take*, const PlaySettings&, const Transport&, int samplePos);
    void flowTrigger (const Take*, const PlaySettings&, const Transport&, int samplePos);
    void flowTriggerScore (const Take*, const PlaySettings&, const Transport&, int samplePos);
    double preBeatsFor (const Take*, const Unit&, const PlaySettings&, const Transport&, double gapBeats) const;
    /** FEEL e HUMAN: di quanto (in battiti) la prossima parola cade spostata rispetto al suo passo. */
    double flowShift (const PlaySettings&, const Transport&, bool accent, double gapBeats);
    /** RAP BARS: mette ogni riga del copione su una battuta (scrive offStep e fit di ogni unità). */
    void barOffsets (const Transport&, double pitchRate);
    /** Dove cade un'unità nel fraseggio naturale: il suo passo, più (RAP BARS, con HUMAN) un po' del posto che
        aveva nel parlato. HUMAN a zero = esattamente sul sedicesimo. */
    double naturalBeat (const Unit& u, const PlaySettings& ps) const noexcept
    {
        return clock.timeOf (flow.startStep + u.offStep) + flow.gridShift + (double) u.resid * 0.6 * (double) juce::jlimit (0.0f, 1.0f, ps.human) * clock.stepBeats;
    }
    /** HARMONY: le voci in più, copiate da quella appena partita. */
    void addHarmonies (Voice* mainVoice, const PlaySettings&);
    double beatAt (int samplePos) const noexcept          { return blockBeat0 + (double) samplePos * beatsPerSample; }

    double sr = 48000.0;
    std::atomic<const Take*> takePtr { nullptr };
    std::atomic<const SingScore*> scorePtr { nullptr };
    std::atomic<const Take*> adlibPtr { nullptr };
    const Take* lastTake = nullptr;
    const Take* lastAdlib = nullptr;
    Voice voices[maxVoices];
    float rings[maxVoices][ringSize] = {};
    PlaySettings rps;                        // le impostazioni del blocco in corso (lette mentre si suona)
    int held[16] = {}; int heldCount = 0;    // tasti tenuti (FLOW con TUNE: cambiare tasto cambia nota senza ripartire)
    juce::uint32 ageCounter = 0;
    std::atomic<int> auditionCmd { 0 }, audA { 0 }, audB { 0 };
    std::atomic<bool> busy { false };
    std::atomic<juce::int64> processedSamples { 0 };

    // flow
    struct Flow
    {
        bool active = false, natural = false;
        bool bars = false;           // RAP BARS: una riga del copione per battuta, contata dalla nota suonata
        bool first = false;          // la prima parola dopo il tasto: suona subito e conta come un colpo forte
        double gridShift = 0;        // fraseggio naturale a passi larghi: di quanto la griglia della frase è spostata (la nota era su un sedicesimo fra due passi)
        int note = -1, next = 0; float vel = 1;
        juce::int64 step = 0, startStep = 0;
        double nextBeat = 0;
        double pre = 0;              // di quanti battiti la prossima parola parte prima del suo passo (la consonante prima della vocale)
        const SingScore* score = nullptr;   // se c'è, si suona la partitura (MELODY)
        int ev = 0; double origin = 0; float melNote = 60.0f;
        double shift = 0;            // FEEL + HUMAN: di quanto la prossima parola cade dopo (o prima) del suo passo
        juce::uint32 rng = 0x9E3779B9u;
    } flow;
    StepClock clock;
    Unit units[maxUnits];
    int unitCount = 0;
    bool unitsWarped = false;                // i tempi delle unità tengono conto di SPEED / WORD
    double lineOnset[maxUnits] = {}; juce::int64 lineStep[maxUnits] = {}; float lineResid[maxUnits] = {};      // appoggio per barOffsets
    double lineSpan[256] = {};
    double freeBeat = 0, blockBeat0 = 0, beatsPerSample = 0, expectedBeat = 0;
    int lastPattern = -1, lastRate = -1, lastUnit = -1;
    const char* lastSteps = nullptr;
    void resyncFlow (double nowBeat);
};

/** Stampa offline: suona il take (o il flow) con o senza il carattere e restituisce l'audio stereo.
    Per il flow la lunghezza viene arrotondata a battute intere al tempo dato. */
juce::AudioBuffer<float> renderOffline (const Take& take, PlaySettings ps, const FxParams* fxOrNull,
                                        double bpm, double sampleRate, const SingScore* score = nullptr);
}
