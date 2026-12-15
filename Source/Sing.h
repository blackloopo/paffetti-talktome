// TALKTOME – SING: quello che serve per far "sedere" il parlato nella musica.
//   - l'altezza della voce istante per istante (f0), i periodi (uno per ogni vibrazione delle corde vocali)
//     e le sillabe di ogni take;
//   - le scale e la tonalità;
//   - il conteggio delle sillabe di un testo (per lo scrittore in metrica).
// Il motore usa periodi e sillabe per allungare/accorciare le parole senza cambiarne l'intonazione (STRETCH)
// e per intonarle sulle note di una scala o sul tasto suonato (TUNE), lasciando intatto il timbro.
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <vector>

namespace ttm
{
struct Take;

/** Che cosa c'è in un punto del take, per chi deve allungarlo o stringerlo (SPEED, WORD). */
enum MarkClass : unsigned char
{
    clsNoise = 0,        // soffio senza voce: s, f, sh, h
    clsVoiced = 1,       // voce
    clsQuiet = 2,        // (quasi) silenzio
    clsHit = 3           // un colpo: lo scoppio di una t, k, p, l'attacco di un suono dopo il silenzio. Non si allunga mai.
};

/** Un periodo della voce: dove cade il colpo delle corde vocali e quanto dura. Nei tratti senza voce
    (s, f, t, respiri) i segni sono messi a passo fisso.
    e = quanto quel punto è "elastico" (0..255) quando la parola cambia durata: una vocale ferma si allunga tutta,
    il passaggio da un suono all'altro poco, un soffio meno della metà, un colpo per niente. È così che rallenta
    chi parla davvero: tiene le vocali, non le consonanti. */
struct PitchMark { int pos = 0; float period = 256.0f; bool voiced = false; unsigned char cls = clsNoise, e = 102; };

struct Syllable
{
    int start = 0, end = 0, anchor = 0;       // campioni nel take; anchor = dove attacca la vocale
    int word = -1;                            // a quale parola appartiene
    float midi = 0.0f;                        // la sua nota naturale (media), 0 = senza voce
    bool wordStart = false, sentenceEnd = false;
};

struct PitchMap : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<PitchMap>;

    int hop = 480;                            // campioni fra un valore di f0 e il successivo (10 ms)
    std::vector<float> f0;                    // Hz; 0 = senza voce
    std::vector<unsigned char> quiet;         // 1 = in quell'istante c'è (quasi) silenzio
    std::vector<PitchMark> marks;             // in ordine di posizione
    std::vector<Syllable> sylls;              // la memoria è riservata una volta sola (vedi buildSyllables)
    std::atomic<int> syllCount { 0 };
    float medianMidi = 57.0f;                 // il registro naturale della voce
    int maxPeriod = 400;                      // il periodo più lungo (campioni del take)
    double voicedSeconds = 0.0;

    float hzAt (int sample) const noexcept;
    /** Di quanto vanno allungati (> 0) o stretti (< 0) i punti elastici fra from e to perché quel tratto duri
        length volte la sua durata naturale. Ogni punto viene poi letto a velocità 1 / (1 + amount * peso), dove
        peso = e + (1 - e) * uniform: uniform resta a zero finché bastano i punti elastici (di norma), e sale solo
        ai valori estremi, quando anche le consonanti devono cedere. */
    void stretchPlan (int from, int to, double length, float& amount, float& uniform) const noexcept;
    /** L'ultimo segno con pos <= sample (ricerca binaria). */
    int markIndexAt (int sample) const noexcept;
    /** Secondi con voce e senza voce fra due punti del take. Il silenzio in coda (dopo l'ultimo suono) non conta. */
    void voicedUnvoiced (int from, int to, double sampleRate, double& voicedSec, double& unvoicedSec) const noexcept;
};

/** Analizza l'audio (mono) e trova altezza e periodi. Circa 10 ms di calcolo per secondo di audio. */
PitchMap::Ptr analysePitch (const juce::AudioBuffer<float>& mono, double sampleRate, double minHz = 60.0, double maxHz = 500.0);
/** Divide le parole del take in sillabe (dal suono) e ne calcola la nota. Si può richiamare dopo aver spostato i tagli. */
void buildSyllables (PitchMap&, const Take&);
/** Fa tutto, se manca: da chiamare prima di passare il take al motore. */
void ensureSing (Take&);

//--------------------------------------------------------------------------------------
namespace scale
{
    juce::StringArray names();                // la prima voce è "PLAYED KEY": decide il tasto suonato
    juce::StringArray keyNames();             // C, C#, D ...
    /** La nota della scala più vicina (scaleIndex >= 1). */
    float snap (float midi, int key, int scaleIndex) noexcept;
    /** Quante note ha la scala in un'ottava (12 per PLAYED KEY e CHROMATIC). */
    int size (int scaleIndex) noexcept;
    /** La nota della scala che sta 'degrees' gradi sopra (o sotto, se negativo) quella più vicina a midi. */
    float shiftDegrees (float midi, int key, int scaleIndex, int degrees) noexcept;
    inline float hzOf (float midi) noexcept   { return 440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f); }
    inline float midiOf (float hz) noexcept   { return 69.0f + 12.0f * std::log2 (juce::jmax (1.0f, hz) / 440.0f); }
}

//--------------------------------------------------------------------------------------
/** Quante sillabe ha una parola o una riga. language: 0 inglese, 1 patois, 2 portoghese, 3 giapponese,
    4 cinese, 5 italiano, 6 spagnolo, 7 francese (come nello scrittore). I [tag] non contano. */
int countSyllables (const juce::String& text, int language = 0);
/** Il massimo plausibile per una parola qualunque (senza sapere la lingua): serve a non spezzare troppo. */
int maxSyllablesOfWord (const juce::String& word);
}
