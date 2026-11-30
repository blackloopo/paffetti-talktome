// TALKTOME – i take (frasi generate), le parole dentro ogni take, l'archivio su disco
#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include <vector>

namespace ttm
{
/** Tempi di ogni carattere, come li restituisce ElevenLabs (in secondi). */
struct Alignment
{
    juce::StringArray   chars;
    std::vector<double> starts, ends;
    bool isValid() const { return chars.size() > 0 && (int) starts.size() == chars.size() && (int) ends.size() == chars.size(); }
};

struct Word
{
    int start = 0, end = 0;          // campioni dentro il take
    bool sentenceEnd = false;        // dopo la parola c'è . ! ? …
    bool clauseEnd   = false;        // dopo la parola c'è , ; : —
    juce::String text;
};

struct Phrase { int firstWord = 0, lastWord = 0; int start = 0, end = 0; };

/** Un take: audio mono a 48 kHz + la mappa delle parole. Dopo la pubblicazione non cambia più. */
struct Take : public juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<Take>;

    juce::String id, name, text, voiceName, model, style;
    juce::AudioBuffer<float> audio;       // 1 canale
    double sampleRate = 48000.0;
    std::vector<Word>   words;
    std::vector<Phrase> phrases;
    bool wordsFromAlignment = false;
    juce::File file;                      // WAV su disco
    juce::int64 createdMs = 0;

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

/** Dal testo detto + tempi dei caratteri → parole (salta i tag fra [parentesi]). */
std::vector<Word> wordsFromAlignment (const Alignment&, double sampleRate, int numSamples);
/** Senza tempi: stima le parole dal testo e dall'energia del parlato. */
std::vector<Word> wordsFromEnergy (const juce::AudioBuffer<float>& mono, double sampleRate, const juce::String& text);
/** Sposta i confini delle parole nei punti più silenziosi lì vicino (niente click, niente code tagliate). */
void snapWordsToValleys (std::vector<Word>&, const juce::AudioBuffer<float>& mono, double sampleRate);
/** Toglie i tag [fra parentesi] e i prefissi "A:" / "B:" dal testo. */
juce::String stripTags (const juce::String& text);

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
