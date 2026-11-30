// TALKTOME – metriche: come le parole cadono sulla griglia
#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <cstring>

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
