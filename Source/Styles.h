// TALKTOME – STYLE: i profili dell'Atlante delle voci.
// Un profilo è un modo intero di stare sul pezzo: come sono scritte le parole, su che metrica cadono, se sono dette
// o cantate, con che suono. Sceglierne uno imposta i comandi (che restano tutti regolabili a mano) e dice allo
// scrittore in che registro scrivere. AUTO lo sceglie dal pezzo.
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace ttm
{
struct StyleProfile
{
    const char* code;          // P1, C2, D1, R2: lo stesso codice dell'Atlante
    const char* name;
    const char* family;        // SPOKEN / SUNG / DUB / RAP
    const char* line;          // una riga per l'interfaccia: che cos'è
    // FLOW
    const char* pattern; int unit; float swing, gate, accent, fluid, feelMs, human;
    // SING
    bool stretch, tune; const char* scale; float lock; bool chant, meter; int harmony; float harmonyLevel;
    // suono e voce
    const char* character; const char* mood; float intensity;
    // testo
    const char* textType; bool rhyme; const char* brief; const char* voiceTip; const char* adlibs;
    // 0.6.0: le voci adatte allo stile. voices = nomi dei tipi di voce (VoiceTypes.h), separati da |, per l'inglese;
    // voicesAny = per le altre lingue, ricerche "parola/genere/età" separate da |
    const char* voices; const char* voicesAny;
};

/** Una voce consigliata per uno stile: è una ricerca già pronta nella libreria di ElevenLabs. */
struct StyleVoice { juce::String label, query, gender, age, lang, fallback; };

namespace styles
{
    enum { off = 0, automatic = 1, first = 2 };       // le voci del selettore: OFF, AUTO, poi i profili

    int count();                                       // i profili veri (senza OFF e AUTO)
    const StyleProfile& get (int profile);             // 0 .. count() - 1
    /** Per il selettore: "STYLE OFF", "AUTO", poi "P1  COLD TALK"... */
    juce::StringArray menuNames();
    /** Dal codice ("C2") al profilo (0-based); -1 se non esiste. */
    int indexOfCode (const juce::String& code);

    /** Dall'Atlante ("Quali profili in quale lingua"): dove uno stile in una lingua va preso con cautela, e perché.
        Vuoto = regge bene. language: come nello scrittore (1 giamaicano, 2 brasiliano, 3 giapponese, 4 cinese, 5 italiano...). */
    juce::String caution (int profile, int language);

    /** AUTO senza Claude: sceglie dalle note sul pezzo, dal tempo e dalla lingua. Torna il profilo e il perché. */
    int guess (const juce::String& brief, double bpm, int language, bool melodyLoaded, juce::String& why);
    /** AUTO con Claude: la richiesta, e come si legge la risposta (-1 = non si capisce). */
    juce::String chooserPrompt (const juce::String& word, const juce::String& brief, double bpm, const juce::String& keyScale,
                                const juce::String& languageName, bool melodyLoaded);
    int parseChoice (const juce::String& reply, juce::String& why);

    /** Le voci adatte a uno stile nella lingua del testo (come nello scrittore: 0 inglese, 1 giamaicano, 2 brasiliano...). */
    std::vector<StyleVoice> voices (int profile, int language);
    /** Rap: come viene chiesto alla voce di dirlo (il tag messo da TALK al posto di quello di CHANT). Vuoto = non è rap. */
    juce::String deliveryTag (int profile);

    /** AD-LIB: le esclamazioni pronte per un profilo e una lingua, una per riga. profile < 0 = generiche. */
    juce::String adlibs (int profile, int language, juce::int64 seed);
    /** La richiesta a Claude per scriverle sul pezzo. */
    juce::String adlibPrompt (int profile, const juce::String& languageName, const juce::String& brief, const juce::String& script);

    /** CUSTOM scritto da Claude: la richiesta di una metrica (una o due battute di sedicesimi). */
    juce::String patternPrompt (int profile, const juce::String& brief, double bpm, const juce::String& languageName, const juce::String& script);
}
}
