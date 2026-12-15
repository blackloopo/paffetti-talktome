// TALKTOME – parametri automatizzabili
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace ttm
{
namespace id
{
    // riproduzione
    static const char* const mode     = "mode";      // CLASSIC / 1-SHOT / SLICE / FLOW (come il Simpler, più il flow)
    static const char* const pitch    = "pitch";
    static const char* const start    = "start";
    static const char* const end      = "end";
    static const char* const reverse  = "reverse";
    static const char* const slicePlay= "slicePlay"; // SLICE: TRIGGER / GATE / THRU
    static const char* const attack   = "attack";
    static const char* const release  = "release";
    // flow (parole a tempo)
    static const char* const pattern  = "pattern";
    static const char* const rate     = "rate";
    static const char* const swing    = "swing";
    static const char* const gate     = "gate";
    static const char* const breath   = "breath";
    static const char* const accent   = "accent";
    static const char* const flowLoop = "flowLoop";
    static const char* const unit     = "unit";      // WORDS / PHRASES
    static const char* const fluid    = "fluid";     // FLOW: parole legate fra loro (sfumano una nell'altra)
    static const char* const fit      = "fit";       // parole intere (aspetta la fine) oppure tagliate sulla griglia
    // sing (le parole dentro la musica)
    static const char* const stretch  = "stretch";   // elastico: le parole riempiono il loro spazio senza cambiare intonazione
    static const char* const tune     = "tune";      // intonazione agganciata alla tonalità
    static const char* const tuneKey  = "tuneKey";   // C..B
    static const char* const tuneScale= "tuneScale"; // PLAYED KEY, MINOR, MAJOR...
    static const char* const tuneLock = "tuneLock";  // 0 = resta la cantilena naturale, 1 = nota ferma
    static const char* const formant  = "formant";   // timbro più scuro / più chiaro, in semitoni
    static const char* const melodyOn = "melodyOn";  // FLOW: le sillabe seguono la melodia caricata
    // 0.5.0
    static const char* const feel     = "feel";      // FLOW: di quanti ms le parole cadono dietro al beat
    static const char* const human    = "human";     // quanto la voce si muove: tempi, livelli, intonazione
    static const char* const harmony  = "harmony";   // voci in più (terza, quinta, ottave)
    static const char* const harmLevel= "harmLevel"; // quanto si sentono
    static const char* const dub      = "dub";       // DUB VERSION: parlano solo i colpi forti, il resto è eco
    // 0.6.3
    static const char* const speed    = "speed";     // SPEED: quanto in fretta parla la voce (l'intonazione non cambia)
    static const char* const wordSpeed= "wordSpeed"; // WORD: la velocità della parola scelta (cliccata o suonata)
    // carattere
    static const char* const loCut    = "loCut";
    static const char* const hiCut    = "hiCut";
    static const char* const grit     = "grit";
    static const char* const drive    = "drive";
    static const char* const wobble   = "wobble";
    static const char* const squash   = "squash";
    static const char* const noise    = "noise";
    static const char* const noiseType= "noiseType";
    static const char* const echo     = "echo";
    static const char* const echoDiv  = "echoDiv";
    static const char* const echoFb   = "echoFb";
    static const char* const space    = "space";
    static const char* const size     = "size";
    static const char* const out      = "out";
}

enum Mode { modeClassic = 0, modeOneShot, modeSlice, modeFlow };

inline juce::StringArray modeNames()      { return { "CLASSIC", "1-SHOT", "SLICE", "FLOW" }; }
inline juce::StringArray slicePlayNames() { return { "TRIGGER", "GATE", "THRU" }; }
inline juce::StringArray rateNames()      { return { "1/2x", "1x", "2x" }; }
inline juce::StringArray unitNames()      { return { "WORD", "PHRASE", "SYLLABLE" }; }
inline juce::StringArray breathNames()    { return { "OFF", "BEAT", "BAR" }; }
inline juce::StringArray noiseNames()     { return { "HISS", "VINYL", "RADIO" }; }
inline juce::StringArray echoDivNames()   { return { "1/16", "1/8T", "1/8", "1/8D", "1/4", "1/4D", "1/2" }; }
inline double echoDivBeats (int i)
{
    static const double b[] = { 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5, 2.0 };
    return b[juce::jlimit (0, 6, i)];
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
}
