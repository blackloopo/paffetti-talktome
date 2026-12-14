// TALKTOME – metriche: come le parole cadono sulla griglia
#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace ttm
{
/** Una metrica. 'X' = parola accentata, 'x' = parola, '.' = pausa.
    stepsPerBar: 16 = sedicesimi, 12 = terzine di ottavi.
    natural: non impone un disegno, tiene il parlato com'è e aggancia ogni parola al passo più vicino. */
struct Pattern
{
    const char* name;
    int         stepsPerBar;
    const char* steps;      // lunghezza = 1 o 2 battute
    bool        natural;
    const char* hint;
    bool        bars = false;   // naturale, ma una riga del copione per battuta (vedi Engine::barOffsets)
};

inline const Pattern* patternTable (int& count)
{
    static const Pattern p[] = {
        { "NATURAL 1/16",  16, "xxxxxxxxxxxxxxxx", true,  "the voice keeps its own phrasing, every word snaps to the nearest 16th" },
        { "NATURAL 1/8",    8, "xxxxxxxx",         true,  "own phrasing, snapped to 8ths: looser, heavier" },
        { "NATURAL TRIPLET",12,"xxxxxxxxxxxx",     true,  "own phrasing, snapped to triplets" },
        { "STRAIGHT 8",    16, "X.x.X.x.X.x.X.x.", false, "one word every 8th" },
        { "ON THE FOUR",   16, "X...X...X...X...", false, "one word per kick" },
        { "OFFBEAT",       16, "..x...x...x...x.", false, "words on the upbeat, between the kicks" },
        { "SIXTEENS",      16, "XxxxXxxxXxxxXxxx", false, "every 16th: chopped, percussive" },
        { "TRESILLO",      16, "X..x..x.X..x..x.", false, "3-3-2" },
        { "CLAVE",         16, "X..x..x...x.x...", false, "son clave" },
        { "PREACHER",      16, "X.x.x.x.x.......X.x.x...........", false, "a line, a silence, a shorter line, a longer silence" },
        { "SYNCOPATED",    16, "X..x.x..x.x..x..", false, "pushed, funk phrasing" },
        { "TRIPLET",       12, "XxxXxxXxxXxx",     false, "8th-note triplets" },
        { "TRIPLET SWAY",  12, "X.xX.xX.xX.x",     false, "shuffle: long-short" },
        { "DOTTED",        16, "X..x..x..x..x..x..x..x..x..x..x.", false, "every three 16ths, turning over the bar" },
        { "TWO-STEP",      16, "X..x....x.x...x.", false, "broken, garage" },
        { "CHANT",         16, "X.x.x.xxX.x.x.xx", false, "steady with a pick-up" },
        { "JACK",          16, "X.xx.x.xX.xx.x.x", false, "busy, rolling house talk" },
        { "ROLLING",       16, "X.xxx.x.X.xxx.x.", false, "runs of three" },
        { "BURST",         16, "Xxx.x...Xxx.x...", false, "three quick words and one that lands" },
        { "BACKBEAT",      16, "....X..x....X.x.", false, "lazy, leaning on the 2 and the 4" },
        { "HALF TIME",     16, "X.......x.......", false, "two words per bar" },
        { "THE ONE",       16, "X...............", false, "one word (or one phrase) on the first beat of every bar" },
        // 0.5.0: le metriche dell'Atlante delle voci. Sempre in coda: i numeri salvati nei progetti restano validi.
        { "COLD TALK",     16, "..x.X.x...x.X...................", false, "a short dry line that starts late, then a bar of nothing" },
        { "LAZY FLOW",     16, "..xxX.xx..xxX...", false, "low and late: the words come in after the beat and lean on the 2 and the 4" },
        { "HOOK",          16, "X..x..x.X.......", false, "one short line you can hum, then room to breathe" },
        { "MANTRA",        16, "X.....x.X.......", false, "three hits that keep coming back" },
        { "FUNK PUSH",     16, "X..x.x..X.x..x.x", false, "pushed sixteenths, the weight on the 1 and the 3" },
        { "ONE DROP",      16, "..x...x.X.x...x.", false, "the one stays empty, the weight falls on the 3" },
        { "BOOM BAP",      16, "x.x.x.xxX.x.x...x.x.x.xxX.......", false, "a full bar of talk, then a shorter answer" },
        { "RHYME CHAIN",   16, "x.xxx.x.X.xxx.x.X.xxx.x.X.x.x...", false, "dense runs, the rhymes land on the 3 and on the next 1" },
        { "CUSTOM",        16, "X..x..x.X.x.....", false, "your own pattern: click the dots (hit, strong hit, off)" },
        // 0.6.0: il flow del rap. Dopo CUSTOM, così i numeri salvati nei progetti restano validi.
        { "RAP BARS",      16, "xxxxxxxxxxxxxxxx", true,  "one script line per bar, in its own rhythm, the last word on the 4", true },
    };
    count = (int) (sizeof (p) / sizeof (p[0]));
    return p;
}

inline int numPatterns()                 { int n; patternTable (n); return n; }
inline const Pattern& pattern (int i)    { int n; auto* p = patternTable (n); return p[juce::jlimit (0, n - 1, i)]; }

inline juce::StringArray patternNames()
{
    juce::StringArray a; int n; auto* p = patternTable (n);
    for (int i = 0; i < n; ++i) a.add (p[i].name);
    return a;
}

/** CUSTOM: il suo disegno lo decide l'utente (o Claude). Si cerca per nome: dalla 0.6.0 non è più l'ultima della tabella. */
inline int customPatternIndex()
{
    static const int index = [] { int n; auto* p = patternTable (n); for (int i = 0; i < n; ++i) if (std::strcmp (p[i].name, "CUSTOM") == 0) return i; return n - 1; }();
    return index;
}

/** Un disegno scritto a mano o arrivato da fuori, rimesso in forma: solo X x e punto, una o due battute di sedicesimi,
    almeno un colpo. Spazi, barre e ritorni a capo si ignorano; trattini e trattini bassi valgono come pause. */
inline juce::String normaliseSteps (const juce::String& raw)
{
    juce::String s;
    for (auto p = raw.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        if (c == 'X' || c == 'x' || c == '.') s << juce::String::charToString (c);
        else if (c == '-' || c == '_' || c == 0x00B7) s << ".";
        if (s.length() >= 32) break;
    }
    if (! s.containsAnyOf ("Xx")) return "X..x..x.X.x.....";
    while (s.length() < 16 || (s.length() > 16 && s.length() < 32)) s << ".";
    return s;
}

/** CHIUSURA PIANA (italiano, spagnolo, brasiliano: le parole finiscono quasi sempre su una sillaba debole).
    In ogni battuta che si chiude su un colpo forte si aggiunge un colpo debole un ottavo dopo, se c'è posto:
    così la riga può finire come finisce la lingua. Torna il disegno nuovo, o lo stesso se non cambia niente. */
inline juce::String softEndSteps (const juce::String& steps, int stepsPerBar)
{
    auto out = steps;
    const int spb = juce::jmax (1, stepsPerBar), len = steps.length();
    const int after = spb % 3 == 0 ? 1 : 2;                       // sulle terzine: il passo dopo
    for (int b = 0; b * spb < len; ++b)
    {
        const int a = b * spb, e = juce::jmin (len, a + spb);
        int last = -1;
        for (int i = a; i < e; ++i) if (steps[i] != '.') last = i;
        if (last < 0 || steps[last] != 'X') continue;              // battuta vuota, o che finisce già su un colpo debole
        const int at = last + after;
        if (at + 1 > e) continue;                                  // non c'è posto dentro la battuta
        bool free = true;
        for (int i = last + 1; i <= at; ++i) free = free && steps[i] == '.';
        if (free) out = out.replaceSection (at, 1, "x");
    }
    return out;
}

/** Le versioni "piane" delle metriche della tabella, calcolate una volta sola e mai più liberate
    (il suono le legge senza chiedere memoria). nullptr = quella metrica resta com'è. */
inline const char* softEndFor (int patternIndex)
{
    static const std::vector<std::string> table = []
    {
        std::vector<std::string> t; int n; auto* p = patternTable (n);
        for (int i = 0; i < n; ++i)
        {
            const juce::String base (p[i].steps);
            const auto soft = p[i].natural ? base : softEndSteps (base, p[i].stepsPerBar);
            t.push_back (soft == base ? std::string() : soft.toStdString());
        }
        return t;
    }();
    if (patternIndex < 0 || patternIndex >= (int) table.size() || table[(size_t) patternIndex].empty()) return nullptr;
    return table[(size_t) patternIndex].c_str();
}

/** Orologio dei passi: converte passi ↔ battiti (quarti), con swing sui passi dispari. */
struct StepClock
{
    double stepBeats = 0.25;   // lunghezza di un passo in quarti
    double swing     = 0.0;    // 0..1 (0.66 ≈ terzinato)
    int    length    = 16;     // lunghezza del disegno in passi
    const char* steps = "";

    void set (const Pattern& p, double barBeats, int rateIdx, double swingAmount)
    {
        static const double mul[] = { 0.5, 1.0, 2.0 };
        steps     = p.steps;
        length    = (int) std::strlen (p.steps);
        stepBeats = barBeats / (double) p.stepsPerBar / mul[juce::jlimit (0, 2, rateIdx)];
        swing     = (p.stepsPerBar % 3 == 0) ? 0.0 : swingAmount;   // sulle terzine lo swing non serve
    }

    double timeOf (juce::int64 n) const
    {
        const bool odd = (n & 1) != 0;
        return (double) n * stepBeats + (odd ? swing * 0.5 * stepBeats : 0.0);
    }
    bool isOnset  (juce::int64 n) const { return steps[idx (n)] != '.'; }
    bool isAccent (juce::int64 n) const { return steps[idx (n)] == 'X'; }
    int  idx (juce::int64 n) const      { auto m = (int) (n % length); return m < 0 ? m + length : m; }

    /** primo passo "pieno" con indice >= n */
    juce::int64 onsetAtOrAfter (juce::int64 n) const
    {
        for (int k = 0; k < length; ++k) if (isOnset (n + k)) return n + k;
        return n;
    }
    /** primo passo (>= n) il cui tempo è >= beat */
    juce::int64 stepAtOrAfterBeat (double beat) const
    {
        auto n = (juce::int64) std::floor (beat / stepBeats) - 1;
        while (timeOf (n) < beat - 1.0e-9) ++n;
        return n;
    }
};
}
