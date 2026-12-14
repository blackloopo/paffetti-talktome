// TALKTOME – lo scrittore: da una parola a un testo da dire (sermone, radio notturna, spoken word, dialogo...)
#pragma once
#include <juce_core/juce_core.h>
#include <vector>

namespace ttm
{
struct WriterRequest
{
    juce::String word;
    int style = 0, mood = 0, length = 1;
    juce::int64 seed = 0;
    int language = 0;                // 0 = inglese, poi patois, brasiliano, giapponese, cinese, italiano, spagnolo, francese
    std::vector<int> meter;          // METER: sillabe volute per ogni riga (a rotazione); vuoto = nessuna metrica
    // solo per lo scrittore AI: il pezzo
    juce::String brief;              // il pezzo raccontato dall'utente, a parole sue (qualunque lingua)
    double bpm = 0.0;                // tempo del progetto (0 = non si sa)
    bool sung = false;               // le parole verranno intonate / cantate (SING acceso)
    juce::String keyScale;           // tonalità e scala, se TUNE è acceso
    juce::StringArray melodyShape;   // con una melodia: per ogni frase le note, s = corta, L = lunga
    juce::String patternName;        // la metrica scelta in FLOW
    juce::StringArray patternShape;  // per ogni battuta della metrica i colpi, S = forte, w = debole (vuoto per le metriche NATURAL)
    // 0.5.0: lo stile (un profilo dell'Atlante delle voci) e le parole dell'utente
    juce::String styleCode, styleName, styleBrief;   // vuoti = nessun profilo
    bool rhyme = false;              // rap: le rime contano (a coppie di righe, e dentro la riga)
    juce::String myWords;            // il quaderno dell'utente: parole, nomi, modi di dire suoi
    bool alternates = false;         // chiedere anche due righe di ricambio, sotto una riga di trattini (non vengono dette)
    int unit = 2;                    // che cosa cade su ogni colpo della metrica: 0 = una parola, 1 = una frase, 2 = una sillaba
};

class Writer
{
public:
    static juce::StringArray styleNames();
    static juce::StringArray moodNames();
    static juce::StringArray lengthNames();
    static juce::StringArray languageNames();
    /** Quante sillabe ha ogni riga di un testo (per mostrarle accanto al copione). */
    static juce::String syllableCounts (const juce::String& text, int language);
    static juce::String styleHint (int style);
    static bool isDialogue (int style);
    /** quanto "si muove" la voce per questo mood: 0 = ferma, 1 = molto espressiva */
    static float moodIntensity (int mood);

    /** Scrittore interno: funziona senza rete. */
    static juce::String write (const WriterRequest&);

    /** Per lo scrittore AI (facoltativo, con chiave Anthropic). */
    static juce::String aiSystemPrompt();
    static juce::String aiSystemPrompt (int language);
    static juce::String aiUserPrompt (const WriterRequest&, bool forFlow, const juce::String& patternName);
    /** METER: le righe che non hanno le sillabe volute (contate come le conta il plugin). */
    struct MeterMiss { int line = 0, got = 0, want = 0; };
    static std::vector<MeterMiss> meterMisses (const juce::String& text, const WriterRequest&);
    /** I segni che fanno "testo generato" (costruzioni, parole di repertorio, slogan da club): riga (da 1) e perché.
        allow = quello che ha scritto l'utente (note sul pezzo, parole sue): ciò che c'è lì non è mai un difetto.
        metered = le lunghezze delle righe le decide la metrica (non si giudica se sono tutte uguali). */
    struct Tell { int line = 0; juce::String why; };
    static std::vector<Tell> tells (const juce::String& text, int language, const juce::String& allow, bool metered);
    /** La richiesta di correzione, una volta sola: le righe fuori metrica e quelle che suonano generate. */
    static juce::String aiFixPrompt (const juce::String& firstPrompt, const juce::String& draft, const std::vector<MeterMiss>&,
                                     const std::vector<Tell>& tells = {});
    /** Ripulisce la risposta dell'AI (via virgolette, titoli, markdown). */
    static juce::String tidy (const juce::String&);
    /** Il copione che viene detto: tutto quello che sta sopra la riga di trattini (---). */
    static juce::String mainPart (const juce::String& text);
    /** Le righe di ricambio sotto la riga di trattini (vuoto se non ce ne sono). */
    static juce::String alternatesPart (const juce::String& text);
};
}
