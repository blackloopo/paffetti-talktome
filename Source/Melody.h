// TALKTOME – MELODY: una melodia canticchiata (note + ritmo) e il modo di metterci sopra le sillabe di un take.
#pragma once
#include "Takes.h"

namespace ttm
{
struct MelNote { double beat = 0.0, len = 0.5; int midi = 60; bool phraseStart = false; };

struct Melody : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<Melody>;
    struct Raw { double start = 0.0, end = 0.0; int midi = 60; };      // come è stata canticchiata, in secondi
    std::vector<Raw> raw;
    std::vector<Raw> recognised;         // le note come sono state riconosciute, se poi sono state ritoccate a mano (vuoto = non ritoccate)
    std::vector<MelNote> notes;          // messa sulla griglia (vedi layout)
    double lengthBeats = 4.0;            // lunghezza del giro, a battute intere
    int rhythm = 0;                      // 0 = sul tempo del progetto, 1 = tempo stimato dalla voce, 2 = libero (com'è stata cantata)
    double projectBpm = 120.0;
    juce::String name;
    double hummedBpm = 0.0;              // il tempo a cui è stata canticchiata (stimato)
    float tuningCents = 0.0f;            // di quanto era crescente (+) o calante (-)

    int medianMidi() const;
    int phraseCount() const;
    /** Quante note ha ogni frase della melodia (serve allo scrittore in metrica). */
    std::vector<int> notesPerPhrase() const;
    /** Per ogni frase: le note in fila, 's' = corta, 'L' = lunga o finale (dove vanno le sillabe forti e le vocali aperte). */
    juce::StringArray phraseShapes() const;
    /** Mette le note canticchiate in battiti. Si può richiamare cambiando modo o tempo. */
    void layout (double projectBpm, int rhythmMode);
    /** Correzione a mano: la nota più corta si fonde con la vicina (serve quando ne è stata riconosciuta una di troppo). */
    bool mergeShortest();
    /** Torna alle note come sono state riconosciute. */
    bool restoreRecognised();
    juce::String describe() const;
    juce::var toJson() const;
    static Ptr fromJson (const juce::var&);
};
juce::StringArray rhythmNames();

/** Riconosce note e ritmo di una melodia canticchiata (una voce sola). projectBpm = tempo del progetto.
    report: una riga leggibile con quello che ha capito. Torna nullptr se non trova note. */
Melody::Ptr melodyFromAudio (const juce::AudioBuffer<float>& mono, double sampleRate, double projectBpm, int rhythmMode, juce::String& report);

/** Uno scatto della partitura: a quel battito parte una sillaba; se syl < 0 cambia solo la nota (vocale tenuta). */
struct ScoreEvent { double beat = 0.0, len = 0.5; int syl = -1, midi = 60; };

struct SingScore : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<SingScore>;
    std::vector<ScoreEvent> events;
    double lengthBeats = 4.0;
    int transpose = 0;                   // semitoni (a ottave) per portare la melodia nel registro della voce
};

/** I modi di adattare le parole alla melodia: più proposte, si sceglie a orecchio. */
juce::StringArray fitNames();
SingScore::Ptr buildScore (const Take&, const Melody&, int fit);
}
