// TALKTOME – i take (frasi generate), le parole dentro ogni take, l'archivio su disco
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "Sing.h"
#include <juce_data_structures/juce_data_structures.h>
#include <vector>

namespace ttm
{
/** Tempi di ogni carattere, come li restituisce ElevenLabs (in secondi). */
struct Alignment
{
    juce::StringArray   chars;
    std::vector<double> starts, ends;
    std::vector<int>    lineStarts;      // nei dialoghi: l'indice del carattere dove comincia ogni battuta
    bool isValid() const { return chars.size() > 0 && (int) starts.size() == chars.size() && (int) ends.size() == chars.size(); }
};

struct Word
{
    int start = 0, end = 0;          // campioni dentro il take
    int anchor = 0;                  // dove attacca la voce piena: il punto che va messo sul beat
    bool clear = false;              // l'appoggio è stato trovato nel suono (e non solo dichiarato)
    bool sentenceEnd = false;        // dopo la parola c'è . ! ? …
    bool clauseEnd   = false;        // dopo la parola c'è , ; : —
    juce::String text;
    int line = 0;                    // a quale riga del copione appartiene (0 = la prima riga detta)
    float rate = 1.0f;               // WORD: a che velocità viene detta (1 = com'è, 0.5 = lunga il doppio, 2 = lunga la metà)
};

/** I limiti delle velocità: SPEED (tutta la voce) e WORD (una parola). */
namespace speed
{
    constexpr float allMin = 0.5f, allMax = 2.0f, wordMin = 0.25f, wordMax = 4.0f;
    inline float all (float v) noexcept   { return v > 0.0f ? juce::jlimit (allMin, allMax, v) : 1.0f; }
    inline float word (float v) noexcept  { return v > 0.0f ? juce::jlimit (wordMin, wordMax, v) : 1.0f; }
    inline bool on (float v) noexcept     { return std::abs (v - 1.0f) > 0.004f; }
}

struct Phrase { int firstWord = 0, lastWord = 0; int start = 0, end = 0; };

/** Un take: audio mono a 48 kHz + la mappa delle parole. Dopo la pubblicazione non cambia più. */
struct Take : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<Take>;

    juce::String id, name, text, voiceName, model, style;
    juce::AudioBuffer<float> audio;       // 1 canale
    double sampleRate = 48000.0;
    std::vector<Word>   words;
    std::vector<Word>   autoWords;        // i tagli automatici, conservati quando si spostano a mano (per ripristinarli)
    std::vector<Phrase> phrases;
    bool wordsFromAlignment = false;
    PitchMap::Ptr pitch;                  // altezza della voce, periodi, sillabe (vedi Sing.h); calcolata prima di suonare
    juce::File file;                      // WAV su disco
    juce::int64 createdMs = 0;
    /** Righe cantate (segnate con ~ nel copione): una voce per riga detta, 1 = cantata. Se almeno una riga è segnata,
        il take è "misto": le righe segnate seguono STRETCH e TUNE, le altre restano parlate, al naturale. */
    std::vector<unsigned char> lineSung;
    bool adlib = false;                   // take di esclamazioni (AD-LIB), da suonare da C5 in su
    bool rated = false;                   // almeno una parola ha una velocità sua (WORD): da aggiornare con updateRated()
    void updateRated() noexcept           { bool r = false; for (auto& w : words) r = r || speed::on (w.rate); rated = r; }

    bool mixed() const noexcept           { for (auto s : lineSung) if (s != 0) return true; return false; }
    /** In un take misto: questa parola sta su una riga detta (non cantata)? */
    bool wordIsSaid (int w) const noexcept
    {
        if (w < 0 || w >= (int) words.size() || lineSung.empty()) return false;
        const int l = words[(size_t) w].line;
        return mixed() && (l < 0 || l >= (int) lineSung.size() || lineSung[(size_t) l] == 0);
    }

    int  length() const noexcept          { return audio.getNumSamples(); }
    double seconds() const noexcept       { return length() / sampleRate; }
    void buildPhrases();
    juce::var toJson() const;
    void fromJson (const juce::var&);
};

namespace audio
{
    /** Decodifica mp3/wav/pcm in mono. formatHint: "mp3_44100_128", "pcm_44100", ... */
    bool decode (const juce::MemoryBlock& data, const juce::String& formatHint,
                 juce::AudioBuffer<float>& mono, double& sampleRate, juce::String& error);
    /** Ricampiona (sinc) a newRate. */
    void resample (juce::AudioBuffer<float>& mono, double fromRate, double toRate);
    /** Profilo di energia (RMS su finestre da hop campioni). */
    std::vector<float> envelope (const juce::AudioBuffer<float>& mono, int hop);
}

/** Una parola come la dichiara ElevenLabs: testo e tempi in secondi (approssimativi). */
struct DeclaredWord
{
    juce::String text;
    double start = 0, end = 0;
    bool sentenceEnd = false, clauseEnd = false;
    bool sound = false;              // non è una parola: è il suono di un tag ([laughs], [sighs])
    bool cjk = false;                // pezzo di giapponese / cinese / coreano (senza spazi)
};
/** Profilo del suono ogni 5 ms: tutta la banda e sotto i 900 Hz (dove sta la voce piena). */
struct Profile { double hop = 0.005; std::vector<float> bb, lo; };

std::vector<DeclaredWord> declaredWords (const Alignment&);
Profile makeProfile (const juce::AudioBuffer<float>& mono, double sampleRate);
/** Il cuore: dalle parole dichiarate e dal suono vero → inizio, appoggio e fine di ogni parola. */
std::vector<Word> mapWords (const std::vector<DeclaredWord>&, const Profile&, double sampleRate, int numSamples);
/** Per le parole stimate senza tempi: trova l'appoggio dentro ognuna. */
void findAnchors (std::vector<Word>&, const Profile&, double sampleRate);

/** Dal testo detto + tempi dei caratteri → parole (salta i tag fra [parentesi]). */
std::vector<Word> wordsFromAlignment (const Alignment&, double sampleRate, int numSamples);
/** Senza tempi: stima le parole dal testo e dall'energia del parlato. */
std::vector<Word> wordsFromEnergy (const juce::AudioBuffer<float>& mono, double sampleRate, const juce::String& text);
/** Sposta i confini delle parole nei punti più silenziosi lì vicino (niente click, niente code tagliate). */
void snapWordsToValleys (std::vector<Word>&, const juce::AudioBuffer<float>& mono, double sampleRate);
/** Toglie i tag [fra parentesi] e i prefissi "A:" / "B:" dal testo. */
juce::String stripTags (const juce::String& text);
/** Dice a ogni parola del take su quale riga del copione sta. lines = le righe dette, in ordine, senza segni davanti.
    Si va a lettere contate (non a parole): regge anche quando le parole sono state unite o spezzate in modo diverso. */
void assignLines (Take&, const juce::StringArray& lines);

/** Costruisce un take pronto: decodifica, 48 kHz, taglio dei silenzi, livello, parole. */
Take::Ptr buildTake (const juce::MemoryBlock& audioData, const juce::String& formatHint,
                     const Alignment* alignment, const juce::String& text, juce::String& error);

/** Archivio dei take su disco (WAV 48 kHz / 24 bit + un piccolo file .json accanto). */
class TakeStore
{
public:
    static juce::File defaultFolder();
    static bool save (Take& take, const juce::File& folder, juce::String& error);
    static Take::Ptr load (const juce::File& wavFile);
    static bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& buffer, double sampleRate, juce::String& error);
    static juce::String safeName (const juce::String&);
};
}
