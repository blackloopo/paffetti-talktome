#include "Engine.h"
#include <algorithm>
#include "Params.h"

namespace ttm
{
void Engine::prepare (double sampleRate)
{
    sr = sampleRate;
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) v = Voice();
    std::memset (rings, 0, sizeof (rings));
    heldCount = 0;
    flow = Flow();
    freeBeat = 0; expectedBeat = 0;
    playhead.store (-1.0f);
    flowStep.store (-1);
    busy.store (false);
}

//======================================================================================
bool Engine::rateOn (const PlaySettings& ps, const Take* t) const noexcept
{
    if (t == nullptr) return false;
    return speed::on (ps.speed) || t->rated || (t == takePtr.load() && ps.selWord >= 0 && speed::on (ps.wordSpeed));
}

float Engine::wordRate (const Take* t, int w, const PlaySettings& ps) const noexcept
{
    if (w < 0 || w >= (int) t->words.size()) return 1.0f;
    if (w == ps.selWord && t == takePtr.load()) return speed::word (ps.wordSpeed);        // la parola scelta: vale il comando, subito
    return speed::word (t->words[(size_t) w].rate);
}

bool Engine::singOn (const PlaySettings& ps, const Take* t) const noexcept
{
    return (ps.stretch || ps.tune || std::abs (ps.formant) > 0.02f || (ps.melody && ps.mode == modeFlow && scorePtr.load() != nullptr) || rateOn (ps, t))
           && ! ps.reverse && t != nullptr && t->pitch != nullptr && t->pitch->marks.size() > 4;
}

//======================================================================================
// SPEED e WORD: la voce parla più piano o più in fretta senza cambiare nota. Ogni parola ha la sua durata
// (naturale / (SPEED x la sua velocità)), e dentro la parola il tempo in più o in meno se lo prendono i punti
// "elastici": le vocali ferme tutto, i passaggi e i soffi poco, i colpi niente (vedi PitchMap::stretchPlan).
// Le pause fra una parola e l'altra seguono SPEED.
//======================================================================================
void Engine::planSegment (Voice& v)
{
    const Take* t = v.take;
    const auto& W = t->words;
    const int nW = (int) W.size(), s = (int) v.src;
    const double sp = (double) speed::all (rps.speed);
    v.segSpeed = rps.speed;
    v.amount = 0.0f; v.uniform = 0.0f;
    if (nW == 0)
    {
        // un take senza parole (un file trascinato dentro): tutto come una parola sola
        v.segA = 0; v.segB = t->length() + 1; v.segGap = false; v.segRate = 1.0f; v.segL = (float) (1.0 / sp);
        v.pm->stretchPlan (0, t->length(), 1.0 / sp, v.amount, v.uniform);
        return;
    }
    while (v.word < nW && W[(size_t) v.word].end <= s) ++v.word;
    if (v.word < nW && s >= W[(size_t) v.word].start)
    {
        const auto& w = W[(size_t) v.word];
        const float r = wordRate (t, v.word, rps);
        const double L = 1.0 / (sp * (double) r);
        v.segA = w.start; v.segB = w.end; v.segGap = false; v.segRate = r; v.segL = (float) L;
        // (se la voce è entrata a metà parola, o in FLOW dove l'attacco prima dell'appoggio resta com'è, il conto si fa
        //  da lì: così la parte che si allunga dura esattamente quanto deve)
        const int from = juce::jlimit (w.start, juce::jmax (w.start, w.end - 1), v.stretchFrom);
        v.pm->stretchPlan (from, w.end, L, v.amount, v.uniform);
    }
    else
    {
        v.segA = v.word > 0 ? W[(size_t) (v.word - 1)].end : 0;
        v.segB = v.word < nW ? W[(size_t) v.word].start : t->length() + 1;
        v.segGap = true; v.segRate = 1.0f; v.segL = (float) (1.0 / sp);
    }
}

int Engine::singLatency (const Take* t) const noexcept
{
    // mezzo periodo della nota più bassa della voce: serve per costruire ogni periodo attorno al suo centro
    return juce::jlimit (96, 1024, (int) std::ceil ((double) t->pitch->maxPeriod * sr / t->sampleRate * 1.03) + 2);
}

Engine::Voice* Engine::startVoice (const Take* t, int kind, int note, int rStart, int rEnd, double semis,
                                   float gain, const PlaySettings& ps, int gateSamples, int startAt, const SingPlan* plan)
{
    if (t == nullptr) return nullptr;
    rStart = juce::jlimit (0, t->length(), rStart);
    rEnd   = juce::jlimit (0, t->length(), rEnd);
    if (rEnd - rStart < 16) return nullptr;

    Voice* v = nullptr;
    for (auto& c : voices) if (! c.on) { v = &c; break; }
    if (v == nullptr)
    {
        v = &voices[0];
        for (auto& c : voices) if (c.age < v->age) v = &c;
    }
    *v = Voice();
    v->on = true; v->kind = kind; v->note = note; v->take = t;
    v->rStart = rStart; v->rEnd = rEnd;
    v->reverse = ps.reverse;
    v->inc = std::pow (2.0, semis / 12.0) * t->sampleRate / sr;
    v->pos = ps.reverse ? (double) (rEnd - 2) : (double) rStart;
    v->gain = gain;
    v->env = 0.0f;
    float attackMs = juce::jmax (0.4f, ps.attackMs);
    if (! ps.reverse && startAt > rStart + 8 && startAt < rEnd - 16)
    {
        v->pos = (double) startAt;                    // si entra a metà dell'attacco: un fade un po' più lungo
        attackMs = juce::jmax (attackMs, 4.0f);
    }
    v->attInc = 1.0f / (float) (attackMs * 0.001 * sr);
    v->relInc = 1.0f / (float) (juce::jmax (2.0f, ps.releaseMs) * 0.001 * sr);
    v->gateLeft = gateSamples;
    v->age = ++ageCounter;

    if (singOn (ps, t))
    {
        v->sing = true;
        v->pm = t->pitch.get();
        v->src = v->pos;
        v->mark = juce::jmax (0, v->pm->markIndexAt ((int) v->pos));
        v->latency = singLatency (t);
        v->noteSemis = (float) (semis - (double) ps.pitch);
        v->stretchFrom = (int) v->pos;
        if (plan != nullptr)
        {
            v->stretchV = plan->sv; v->stretchU = plan->su; v->stretchFrom = plan->from;
            v->liveNote = plan->liveNote; v->singNote = plan->note; v->noteSemis = plan->noteSemis; v->melody = plan->melody;
        }
        v->autoRate = plan == nullptr || plan->autoRate;      // senza uno spazio preciso da riempire, la durata la danno SPEED e WORD
        v->rng = 22695477u * (juce::uint32) v->age + 1u;
        if (ps.human > 0.001f)
        {
            // HUMAN: ogni voce nasce un po' diversa (quanto prende la nota da sotto, dove comincia il vibrato), ma la stessa
            // parola suonata sullo stesso tasto nasce sempre allo stesso modo: quello che si sente è quello che si stampa
            v->rng = 22695477u * (juce::uint32) (rStart + 7919 * (note + 128)) + 1u;
            auto next = [v] { v->rng = v->rng * 1664525u + 1013904223u; return (float) (v->rng >> 8) / 16777216.0f; };
            const float hum = juce::jlimit (0.0f, 1.0f, ps.human);
            v->scoop = hum * 1.4f * (0.3f + 0.7f * next());
            v->vibPhase = next() * 6.2831853f;
            v->driftTarget = (next() * 2.0f - 1.0f) * 0.30f * hum;
        }
        std::memset (rings[v - voices], 0, sizeof (rings[0]));
        if (v->gateLeft > 0) v->gateLeft += v->latency;
    }
    return v;
}

//======================================================================================
// HARMONY: sotto la voce principale ne partono altre, costruite dallo stesso take un periodo alla volta ma su un'altra
// nota: una terza o una quinta sopra (dentro la scala di TUNE), un'ottava sotto, un'ottava sopra. Partono un filo dopo,
// stanno un po' di lato e ognuna ha le sue piccole irregolarità: più voci, non un effetto.
//======================================================================================
void Engine::addHarmonies (Voice* mainVoice, const PlaySettings& ps)
{
    if (mainVoice == nullptr || ! mainVoice->sing || mainVoice->say || ps.harmony <= 0) return;
    static const int sets[7][2] = { { 0, 0 }, { 1, 0 }, { 2, 0 }, { 1, 2 }, { 3, 0 }, { 4, 0 }, { 3, 4 } };
    const bool pitched = ps.tune || mainVoice->melody;
    const bool scaleKnown = ps.tune && ps.scale >= 1 && scale::size (ps.scale) >= 5 && scale::size (ps.scale) < 12;
    const float level = juce::jlimit (0.0f, 1.0f, ps.harmonyLevel);
    if (level <= 0.005f) return;
    int made = 0;
    for (int part : sets[juce::jlimit (0, 6, ps.harmony)])
    {
        if (part == 0) continue;
        if (part == 1 && ! (pitched && scaleKnown)) continue;       // una terza ha senso solo dentro una scala
        if (part == 2 && ! pitched) continue;                       // una quinta ha bisogno di una nota
        Voice* h = nullptr;
        for (auto& c : voices) if (! c.on && &c != mainVoice) { h = &c; break; }
        if (h == nullptr) break;                                    // voci finite: l'armonia si lascia stare
        *h = *mainVoice;
        h->harm = part;
        h->age = ++ageCounter;
        h->curNote = -1000.0f;
        h->rng = mainVoice->rng * 2654435761u + (juce::uint32) (part * 7919);
        auto next = [h] { h->rng = h->rng * 1664525u + 1013904223u; return (float) (h->rng >> 8) / 16777216.0f; };
        h->gain = mainVoice->gain * level * (part == 4 ? 0.50f : 0.66f);
        const float side = part == 1 ? -0.42f : (part == 2 ? 0.42f : (part == 4 ? 0.20f : -0.08f));
        h->panL = 1.0f - juce::jmax (0.0f, side); h->panR = 1.0f + juce::jmin (0.0f, side);
        h->untilGrain += (double) ((0.007f + 0.014f * next()) * (float) sr);          // 7-21 ms dopo la principale
        h->scoop = (0.25f + 0.5f * next()) * (0.4f + 0.6f * juce::jlimit (0.0f, 1.0f, ps.human));
        h->vibPhase = next() * 6.2831853f;
        std::memset (rings[h - voices], 0, sizeof (rings[0]));
        ++made;
    }
    if (made > 0) mainVoice->gain *= 0.88f;                         // posto per le altre
}

//======================================================================================
// SING: un periodo della voce alla volta. Ogni periodo è una piccola finestra presa dal take attorno a un colpo
// delle corde vocali; rimettendole più vicine o più lontane cambia la nota ma non il timbro; ripetendole o
// saltandole cambia la durata ma non la nota.
//======================================================================================
static inline float hermite (const float* d, int n, double pos) noexcept
{
    const int i = (int) pos;
    const float f = (float) (pos - (double) i);
    const float xm1 = d[i > 0 ? i - 1 : 0];
    const float x0  = d[i];
    const float x1  = d[i + 1 < n ? i + 1 : n - 1];
    const float x2  = d[i + 2 < n ? i + 2 : n - 1];
    const float c = (x1 - xm1) * 0.5f;
    const float v = x0 - x1;
    const float w = c + v;
    const float a = w + v + (x2 - x0) * 0.5f;
    const float b = w + a;
    return (((a * f) - b) * f + c) * f + x0;
}

void Engine::addWindow (Voice& v, float* ring, double centre, double step, double hl, double hr, float gain, bool loose, bool backwards) const
{
    // una finestra a campana attorno a centre: sale in hl campioni d'uscita e scende in hr (di norma uguali).
    // loose = finestra a potenza costante (per pezzetti che non sono uno il seguito dell'altro).
    const Take* t = v.take;
    const int n = t->length();
    const float* d = t->audio.getReadPointer (0);
    hl = juce::jmin (hl, (double) v.latency); hr = juce::jmin (hr, (double) (ringSize - v.latency - 2));
    const int a = (int) hl, b = (int) hr;
    if (a < 2 || b < 2) return;
    const double invL = juce::MathConstants<double>::pi / hl, invR = juce::MathConstants<double>::pi / hr;
    const double dir = backwards ? -1.0 : 1.0;
    // quando il passo è di un campione esatto (il caso normale: take e progetto a 48 kHz, TIMBRE a zero) si legge sui
    // campioni veri, senza ricalcolarli: ricalcolare ogni volta in un punto diverso smorzerebbe gli acuti a caso
    const bool whole = std::abs (step - 1.0) < 1.0e-9;
    if (whole) centre = std::round (centre);
    for (int i = -a; i < b; ++i)
    {
        const double sp = centre + dir * (double) i * step;
        if (sp < 0.0 || sp >= (double) (n - 1)) continue;
        const float smp = whole ? d[(int) sp] : hermite (d, n, sp);
        const double ph = (double) i * (i < 0 ? invL : invR);
        const float w = loose ? (float) std::cos (0.5 * ph) : 0.5f + 0.5f * (float) std::cos (ph);
        ring[(v.ringPos + v.latency + i) & ringMask] += w * gain * smp;
    }
}

void Engine::emitGrain (Voice& v, float* ring)
{
    const auto& pm = *v.pm;
    const Take* t = v.take;
    const double ratio = t->sampleRate / sr;                 // campioni del take per campione d'uscita
    const auto& M = pm.marks;
    const int last = (int) M.size() - 1;
    const bool prevVoiced = v.wasVoiced;                     // la finestra di prima era di voce?

    while (v.mark < last && (double) M[(size_t) (v.mark + 1)].pos <= v.src) ++v.mark;
    int k = v.mark;
    if (k < last && ((double) M[(size_t) (k + 1)].pos - v.src) < (v.src - (double) M[(size_t) k].pos)) ++k;
    if (M[(size_t) k].voiced && ! v.wasVoiced)
    {
        // si entra in un tratto con voce: il primo periodo va messo esattamente sul suo colpo, non a metà strada
        // (così, senza cambi di nota o di durata, quello che esce è identico a quello che c'era)
        if ((double) M[(size_t) k].pos < v.src - 1.0 && k < last && M[(size_t) (k + 1)].voiced) ++k;
        const double ahead = (double) M[(size_t) k].pos - v.src;
        v.wasVoiced = true;
        if (ahead > 1.0)
        {
            // Il ponte: un ultimo pezzetto di quello che c'è prima della voce, che scende esattamente mentre sale il
            // primo periodo. Senza, fra l'ultimo soffio e la prima vibrazione restava un buco di qualche millisecondo,
            // proprio sull'attacco della vocale.
            const double aheadOut = ahead / ratio;
            if (! plainStretch && aheadOut >= 8.0)
            {
                const double hu = juce::jmax (8.0, (double) M[(size_t) v.mark].period) / ratio;      // la mezza finestra dei soffi
                addWindow (v, ring, v.src, ratio, hu, aheadOut, 1.0f, false, false);
                v.leftHalf = aheadOut;
            }
            v.untilGrain += aheadOut;
            v.gapOut = aheadOut;
            v.src = (double) M[(size_t) k].pos;
            v.mark = k;
            return;
        }
    }
    v.wasVoiced = M[(size_t) k].voiced;
    const float hum = juce::jlimit (0.0f, 1.0f, rps.human);
    auto rnd = [&v] { v.rng = v.rng * 1664525u + 1013904223u; return (float) (v.rng >> 8) / 16777216.0f; };

    // quanto va allungato (> 1) o stretto (< 1) il punto in cui si sta leggendo
    const auto& own = M[(size_t) v.mark];                    // il segno a cui quel punto appartiene
    double local = 1.0;
    if (v.autoRate)
    {
        // SPEED e WORD: i numeri valgono per una parola (o una pausa) alla volta, e seguono i comandi mentre si girano
        if (v.src >= (double) v.segB || v.src < (double) v.segA || std::abs (v.segSpeed - rps.speed) > 1.0e-6f
            || (! v.segGap && ! t->words.empty() && std::abs (v.segRate - wordRate (t, v.word, rps)) > 1.0e-6f))
            planSegment (v);
        if (v.src >= (double) v.stretchFrom)
        {
            if (v.segGap || plainStretch) local = (double) v.segL;
            else
            {
                const double e = (double) own.e * (1.0 / 255.0);
                local = 1.0 + (double) v.amount * (e + (1.0 - e) * (double) v.uniform);
            }
        }
    }
    else if (v.src >= (double) v.stretchFrom) local = (double) (M[(size_t) k].voiced ? v.stretchV : v.stretchU);
    local = juce::jlimit (0.2, 16.0, local);

    // HUMAN: una vocale allungata molto ripete lo stesso periodo più volte di fila, e si sente (un ronzio fermo).
    // Ogni tanto si prende il periodo accanto: una voce vera non fa mai due vibrazioni identiche
    if (hum > 0.0f && ! v.say && M[(size_t) k].voiced && v.src >= (double) v.stretchFrom && local > 1.3)
    {
        const float r = rnd();
        if (r < 0.30f * hum)
        {
            const int alt = k + (r < 0.15f * hum ? 1 : -1);
            if (alt > 0 && alt < last && M[(size_t) alt].voiced) k = alt;
        }
    }
    // Allungare una vocale vuol dire usare più volte gli stessi periodi. Lo stesso periodo due volte di fila ripete
    // anche il soffio che c'è dentro la voce, e un soffio ripetuto uguale diventa una nota: è il suono "metallico".
    // Quindi mai lo stesso due volte di fila: al suo posto uno dei vicini, a caso (e non quello di due giri prima,
    // che darebbe un va e vieni: un'ottava sotto che ronza). Sono periodi veri, con le piccole differenze vere.
    // Vale solo dove la vocale è ferma (lì i vicini sono uguali per forza e per forma): in un attacco o in una coda
    // il vicino è più forte o più piano, e scambiarli farebbe tremare il volume.
    enum { steady = 200 };
    if (! plainStretch && local > 1.02 && M[(size_t) k].voiced && M[(size_t) k].e >= steady && v.src >= (double) v.stretchFrom
        && (k == v.lastK || (local > 1.5 && k == v.prevK)))
    {
        int cand[4]; int nc = 0;
        const int reach = local > 2.2 ? 2 : 1;
        for (int dist = 1; dist <= reach; ++dist)
            for (int sgn : { 1, -1 })
            {
                const int c = k + sgn * dist;
                if (c > 0 && c < last && M[(size_t) c].voiced && M[(size_t) c].e >= steady && c != v.lastK && c != v.prevK) cand[nc++] = c;
            }
        if (nc > 0) k = cand[juce::jmin (nc - 1, (int) (rnd() * (float) nc))];
    }
    v.prevK = v.lastK; v.lastK = k;
    const auto& m = M[(size_t) k];
    const double ta = juce::jmax (8.0, (double) m.period);
    // il periodo "vero" in questo punto: la distanza dal colpo successivo (con le sue piccole irregolarità naturali)
    double nat = ta;
    if (m.voiced && k < last && M[(size_t) (k + 1)].voiced)
    {
        const double dpos = (double) (M[(size_t) (k + 1)].pos - m.pos);
        if (dpos > 0.6 * ta && dpos < 1.6 * ta) nat = dpos;
    }
    const double form = std::pow (2.0, (double) rps.formant / 12.0);
    const double step = ratio * form;                        // passo di lettura dentro il periodo (sposta il timbro)
    double half = juce::jmin ((double) v.latency, ta / step);  // metà finestra, in campioni d'uscita
    bool loose = false, backwards = false;                   // soffio "slegato": vedi sotto

    double centre = (double) m.pos, tsOut = nat / ratio;
    float gain = 1.0f;
    if (m.voiced)
    {
        const float natMidi = scale::midiOf ((float) (t->sampleRate / nat));
        const float smoothMidi = scale::midiOf ((float) (t->sampleRate / ta));
        const int note = v.liveNote ? (flow.note >= 0 ? flow.note : 60) : v.singNote;
        const float semis = (v.liveNote ? (float) (flow.note >= 0 ? flow.note - 60 : 0) : v.noteSemis) + rps.pitch;
        float outMidi = natMidi + semis;
        const bool pitched = (rps.tune || v.melody) && ! v.say;      // una riga "detta" resta al naturale
        if (! pitched && v.harm == 3) outMidi -= 12.0f;
        if (! pitched && v.harm == 4) outMidi += 12.0f;
        if (pitched)
        {
            const int count = pm.syllCount.load();
            while (v.syl + 1 < count && (double) pm.sylls[(size_t) v.syl].end <= v.src) ++v.syl;
            const float syMidi = count > 0 ? pm.sylls[(size_t) juce::jmin (v.syl, count - 1)].midi : 0.0f;
            const float base = syMidi > 0.0f ? syMidi : smoothMidi;
            float target;
            if (v.melody)
            {
                // la nota la dà la melodia (già portata nel registro della voce); il tasto la traspone; con TUNE su una scala
                // viene anche agganciata alla tonalità
                target = flow.melNote + (float) (flow.note >= 0 ? flow.note - 60 : 0) + rps.pitch;
                if (rps.tune && rps.scale >= 1) target = scale::snap (target, rps.key, rps.scale);
            }
            else if (rps.scale <= 0 && note < 0)
                target = std::round (base + semis);                 // PLAYED KEY senza un tasto che dia la nota (SLICE): il semitono più vicino
            else if (rps.scale <= 0)
            {
                // il tasto suonato decide la nota; C3..B3 cade nel registro naturale della voce
                const float shift = 12.0f * std::round ((pm.medianMidi - 65.5f) / 12.0f);
                target = (float) note + shift + rps.pitch;
            }
            else target = scale::snap (base + semis, rps.key, rps.scale);
            if (v.harm != 0)
            {
                // HARMONY: la stessa frase su un'altra nota. Terza = due gradi sopra nella scala; quinta = la nota
                // della scala più vicina a sette semitoni sopra; le ottave valgono sempre
                const bool scaleKnown = rps.tune && rps.scale >= 1 && scale::size (rps.scale) >= 5 && scale::size (rps.scale) < 12;
                if (v.harm == 1)      target = scaleKnown ? scale::shiftDegrees (target, rps.key, rps.scale, 2) : target + 4.0f;
                else if (v.harm == 2) target = scaleKnown ? scale::snap (target + 7.0f, rps.key, rps.scale) : target + 7.0f;
                else if (v.harm == 3) target -= 12.0f;
                else if (v.harm == 4) target += 12.0f;
            }
            const float lock = juce::jlimit (0.0f, 1.0f, rps.lock);
            if (v.curNote < -500.0f) v.curNote = target;
            else
            {
                const double glide = 0.004 + 0.07 * (1.0 - (double) lock);
                v.curNote += (target - v.curNote) * (float) (1.0 - std::exp (-(tsOut / sr) / glide));
            }
            // lock = 1: nota ferma; meno: resta una parte della cantilena naturale (e del tremolio della voce)
            outMidi = v.curNote + (smoothMidi - base) * (1.0f - lock) + (natMidi - smoothMidi) * (1.0f - lock);
            if (hum > 0.0f)
            {
                // HUMAN: la nota si prende da sotto, non sta mai del tutto ferma e, se dura, prende un filo di vibrato
                const double dt = tsOut / sr;
                v.voicedSec += dt;
                outMidi -= v.scoop * (float) std::exp (-v.voicedSec / 0.055);
                v.driftLeft -= dt;
                if (v.driftLeft <= 0.0) { v.driftTarget = (rnd() * 2.0f - 1.0f) * 0.30f * hum; v.driftLeft = 0.18 + 0.30 * (double) rnd(); }
                v.drift += (v.driftTarget - v.drift) * (float) (1.0 - std::exp (-dt / 0.12));
                outMidi += v.drift;
                if (v.voicedSec > 0.32)
                    outMidi += 0.34f * hum * lock * (float) juce::jmin (1.0, (v.voicedSec - 0.32) / 0.30)
                               * std::sin ((float) (juce::MathConstants<double>::twoPi * 5.3 * v.voicedSec) + v.vibPhase);
            }
        }
        const double hz = juce::jlimit (45.0, 1100.0, (double) scale::hzOf (outMidi));
        tsOut = sr / hz;
        gain = (float) juce::jlimit (0.5, 1.6, std::sqrt (tsOut / juce::jmax (1.0, juce::jmin ((double) v.latency, nat / step))));
        if (hum > 0.0f && ! v.say)
        {
            // le piccole irregolarità di una gola vera (durata e forza di ogni vibrazione), che una nota tenuta ferma
            // o un periodo ripetuto non hanno: solo dove la voce è stata intonata o allungata
            const float w = pitched ? juce::jlimit (0.0f, 1.0f, rps.lock) : (local > 1.05 ? 1.0f : 0.0f);
            if (w > 0.0f)
            {
                tsOut *= 1.0 + (double) ((rnd() * 2.0f - 1.0f) * 0.010f * hum * w);
                gain *= 1.0f + (rnd() * 2.0f - 1.0f) * 0.06f * hum * w;
            }
        }
    }
    else
    {
        // senza voce (s, f, respiri) non c'è una nota: si legge dove si è arrivati
        centre = v.src;
        if (plainStretch)
        {
            if (local > 1.05) centre += ((double) rnd() - 0.5) * ta;
        }
        else if (own.cls != clsHit && (local > 1.05 || local < 0.9))
        {
            // Un soffio allungato o stretto è fatto di pezzetti che non sono più uno il seguito dell'altro. Sommati
            // con la finestra solita il volume ballerebbe a ogni pezzetto (188 volte al secondo: un ronzio dentro la
            // "s"), e due pezzetti presi quasi nello stesso punto farebbero un filtro a pettine (suono metallico).
            // Quindi: finestra a potenza costante; e, allungando, ogni pezzetto preso un po' più in qua o in là e
            // letto una volta in avanti e una all'indietro (un soffio letto al contrario è lo stesso soffio).
            loose = true;
            if (local > 1.05)
            {
                // accanto a un colpo o alla voce ci si sposta poco: quelli devono restare dove sono
                const bool edge = (v.mark > 0 && (M[(size_t) (v.mark - 1)].voiced || M[(size_t) (v.mark - 1)].cls == clsHit))
                                  || (v.mark < last && (M[(size_t) (v.mark + 1)].voiced || M[(size_t) (v.mark + 1)].cls == clsHit));
                centre += ((double) rnd() - 0.5) * ta * (edge ? 0.5 : 2.0);
                backwards = ! edge && (v.grainNo & 1u) != 0;
            }
        }
    }

    // la finestra sale e scende nello stesso tempo, tranne ai confini: dopo un ponte sale nel tempo del ponte, e il
    // primo soffio dopo la voce sale nel tempo in cui scende l'ultimo periodo (così la somma resta piena)
    double hl = half;
    if (! plainStretch)
    {
        if (m.voiced && v.leftHalf > 1.0) hl = juce::jmin (half, v.leftHalf);
        else if (! m.voiced && ! loose && prevVoiced && v.gapOut > 1.0) hl = juce::jlimit (0.5 * half, 2.0 * half, v.gapOut);
    }
    v.leftHalf = 0.0;
    addWindow (v, ring, centre, step, hl, half, gain, loose, backwards);
    ++v.grainNo;
    // i pezzetti di un soffio slegato non arrivano a passo fisso: quello che resta della loro cadenza si sparge e non
    // fa più una nota
    if (loose) tsOut *= 0.8 + 0.4 * (double) rnd();
    v.gapOut = tsOut;
    v.untilGrain += tsOut;
    v.src += tsOut * ratio / juce::jmax (0.2, local);
}

void Engine::renderSing (Voice& v, float* L, float* R, int from, int to)
{
    float* ring = rings[&v - voices];
    const int n = v.take->length();
    for (int i = from; i < to; ++i)
    {
        if (v.releasing) { v.env -= v.relInc; if (v.env <= 0.0f) { v.on = false; break; } }
        else if (v.env < 1.0f) v.env = juce::jmin (1.0f, v.env + v.attInc);

        if (v.tail < 0)
        {
            int guard = 0;
            while (v.untilGrain <= 0.0 && guard++ < 12)
            {
                if (v.src >= (double) (v.rEnd - 1) || v.src >= (double) (n - 2)) { v.tail = 2 * v.latency + 8; break; }
                emitGrain (v, ring);
            }
            v.untilGrain -= 1.0;
        }
        else if (--v.tail <= 0) { v.on = false; break; }

        const float s = ring[v.ringPos] * v.env * v.gain;
        ring[v.ringPos] = 0.0f;
        v.ringPos = (v.ringPos + 1) & ringMask;
        L[i] += s * v.panL; R[i] += s * v.panR;

        if (v.gateLeft > 0 && --v.gateLeft == 0)
        {
            v.releasing = true;
            v.relInc = 1.0f / (float) ((v.melody ? 0.045 : 0.008) * sr);      // una nota cantata si spegne più dolce
        }
    }
    v.pos = v.src;
}

void Engine::releaseVoices (int kind, int note, float releaseMs)
{
    const float inc = 1.0f / (float) (juce::jmax (2.0f, releaseMs) * 0.001 * sr);
    for (auto& v : voices)
        if (v.on && (kind < 0 || v.kind == kind) && (note < 0 || v.note == note))
        {
            v.releasing = true;
            v.relInc = juce::jmax (v.relInc, inc);
            if (releaseMs <= 10.0f) v.relInc = inc;
        }
}

void Engine::render (juce::AudioBuffer<float>& out, int from, int to)
{
    if (to <= from) return;
    auto* L = out.getWritePointer (0);
    auto* R = out.getWritePointer (1);
    const double edge = juce::jmax (8.0, 0.003 * sr);

    for (auto& v : voices)
    {
        if (! v.on) continue;
        if (v.sing) { renderSing (v, L, R, from, to); continue; }
        const int n = v.take->length();
        const float* d = v.take->audio.getReadPointer (0);
        for (int i = from; i < to; ++i)
        {
            if (v.releasing) { v.env -= v.relInc; if (v.env <= 0.0f) { v.on = false; break; } }
            else if (v.env < 1.0f) v.env = juce::jmin (1.0f, v.env + v.attInc);

            const double remaining = v.reverse ? (v.pos - (double) v.rStart) / v.inc
                                               : ((double) v.rEnd - 1.0 - v.pos) / v.inc;
            if (remaining <= 0.0 || v.pos < 0.0 || v.pos >= (double) (n - 1)) { v.on = false; break; }
            const float eg = remaining < edge ? (float) (remaining / edge) : 1.0f;

            const float s = hermite (d, n, v.pos) * v.env * eg * v.gain;
            L[i] += s; R[i] += s;
            v.pos += v.reverse ? -v.inc : v.inc;

            if (v.gateLeft > 0 && --v.gateLeft == 0)
            {
                v.releasing = true;
                v.relInc = 1.0f / (float) (0.008 * sr);
            }
        }
    }
}

//======================================================================================
void Engine::buildUnits (const Take* t, const PlaySettings& ps)
{
    unitCount = 0;
    if (t == nullptr) return;
    if (ps.unit == 2 && t->pitch != nullptr && t->pitch->syllCount.load() > 0)
    {
        const int count = t->pitch->syllCount.load();
        for (int i = 0; i < count && unitCount < maxUnits; ++i)
        {
            const auto& sy = t->pitch->sylls[(size_t) i];
            auto& u = units[unitCount++];
            u.start = sy.start; u.end = sy.end; u.sentenceEnd = sy.sentenceEnd;
            u.anchor = juce::jlimit (u.start, juce::jmax (u.start, u.end - 1), sy.anchor);
            u.tSec = (double) u.anchor / t->sampleRate; u.offStep = 0;
            u.say = t->wordIsSaid (sy.word);
            u.line = sy.word >= 0 && sy.word < (int) t->words.size() ? t->words[(size_t) sy.word].line : 0;
            u.lineEnd = false; u.fit = 0.0f; u.resid = 0.0f;
        }
    }
    else if (ps.unit == 1 && ! t->phrases.empty())
    {
        for (auto& p : t->phrases)
        {
            if (unitCount >= maxUnits) break;
            auto& u = units[unitCount++];
            u.start = p.start; u.end = p.end; u.sentenceEnd = true;
            u.anchor = p.start;
            if (p.firstWord >= 0 && p.firstWord < (int) t->words.size()) u.anchor = juce::jlimit (u.start, juce::jmax (u.start, u.end - 1), t->words[(size_t) p.firstWord].anchor);
            u.tSec = (double) u.anchor / t->sampleRate; u.offStep = 0;
            u.say = t->wordIsSaid (p.firstWord);
            u.line = p.firstWord >= 0 && p.firstWord < (int) t->words.size() ? t->words[(size_t) p.firstWord].line : 0;
            u.lineEnd = false; u.fit = 0.0f; u.resid = 0.0f;
        }
    }
    else
    {
        int wi = 0;
        for (auto& w : t->words)
        {
            if (unitCount >= maxUnits) break;
            auto& u = units[unitCount++];
            u.start = w.start; u.end = w.end; u.sentenceEnd = w.sentenceEnd;
            u.anchor = juce::jlimit (u.start, juce::jmax (u.start, u.end - 1), w.anchor);
            u.tSec = (double) u.anchor / t->sampleRate; u.offStep = 0;       // sul beat va l'appoggio (l'attacco della voce), non l'inizio del soffio
            u.line = w.line; u.lineEnd = false; u.fit = 0.0f; u.resid = 0.0f;
            u.say = t->wordIsSaid (wi++);
        }
    }
    if (unitCount == 0 && t->length() > 64)
    {
        auto& u = units[unitCount++];
        u.start = 0; u.end = t->length(); u.anchor = 0; u.sentenceEnd = true; u.tSec = 0; u.offStep = 0; u.say = false;
        u.line = 0; u.lineEnd = true; u.fit = 0.0f; u.resid = 0.0f;
    }

    // SPEED e WORD: i tempi di ogni unità "come li dice adesso". Chi mette le parole sul beat (le NATURAL, RAP BARS,
    // WHOLE WORDS) ragiona su questi, come se il take fosse stato registrato a quella velocità.
    unitsWarped = rateOn (ps, t) && singOn (ps, t);
    if (! unitsWarped)
    {
        for (int k = 0; k < unitCount; ++k)
        {
            auto& u = units[k];
            u.sSec = (double) u.start / t->sampleRate; u.dSec = (double) (u.end - u.anchor) / t->sampleRate; u.L = 1.0f;
        }
    }
    else
    {
        const double tsr = t->sampleRate, sp = (double) speed::all (ps.speed);
        const auto& W = t->words;
        const int nW = (int) W.size();
        int w = 0, pos = 0; double acc = 0.0;                 // acc = secondi (con le velocità delle parole) per arrivare a pos
        auto at = [&] (int smp) -> double
        {
            if (smp < pos) { w = 0; pos = 0; acc = 0.0; }
            while (w < nW && W[(size_t) w].end <= smp)
            {
                const int a = juce::jmax (pos, W[(size_t) w].start);
                acc += (double) juce::jmax (0, a - pos) / tsr;                                     // la pausa prima della parola
                if (W[(size_t) w].end > a) acc += (double) (W[(size_t) w].end - a) / tsr / (double) wordRate (t, w, ps);
                pos = juce::jmax (pos, W[(size_t) w].end);
                ++w;
            }
            double r = acc;
            if (w < nW && smp > W[(size_t) w].start)
            {
                const int a = juce::jmax (pos, W[(size_t) w].start);
                r += (double) juce::jmax (0, a - pos) / tsr + (double) juce::jmax (0, smp - a) / tsr / (double) wordRate (t, w, ps);
            }
            else r += (double) juce::jmax (0, smp - pos) / tsr;
            return r / sp;
        };
        for (int k = 0; k < unitCount; ++k)
        {
            auto& u = units[k];
            u.sSec = at (u.start);
            u.tSec = at (u.anchor);
            u.dSec = juce::jmax (0.0, at (u.end) - u.tSec);
            const double nat = (double) (u.end - u.anchor) / tsr;
            u.L = (float) (nat > 1.0e-6 ? u.dSec / nat : 1.0 / sp);
        }
    }

    // dove finisce ogni riga del copione. Un take che non sa le sue righe (fatto prima della 0.5.0, o importato):
    // vale la fine di ogni frase.
    bool knowsLines = false;
    for (int k = 0; k < unitCount; ++k) knowsLines = knowsLines || units[k].line != 0;
    for (int k = 0; k < unitCount; ++k)
        units[k].lineEnd = k + 1 >= unitCount || (knowsLines ? units[k + 1].line != units[k].line : units[k].sentenceEnd);
}

int Engine::barsPerLine (double medianLineSec, double stepSec) noexcept
{
    if (medianLineSec < 0.04 || stepSec <= 0.0) return 1;
    for (int nb : { 1, 2, 4 })
        if ((double) ((nb - 1) * 16 + 12) * stepSec / medianLineSec >= 0.55) return nb;
    return 4;
}

Engine::BarFit Engine::fitLine (const double* onsetSec, int count, double stepSec, juce::int64* stepOut, float* residOut, int perLine) noexcept
{
    // La riga tiene il ritmo che ha nel parlato, stretta o allargata quanto basta perché la sua ultima parola cada sul
    // quarto battito (passo 12 di 16) dell'ultima delle sue battute; ogni attacco va poi sul sedicesimo più vicino.
    // Di norma prende perLine battute, come tutte le altre righe del testo; solo se andrebbe stretta sotto il 45% ne
    // prende il doppio. Una riga corta non si stira oltre il 160%: parte più tardi e arriva comunque sul quattro.
    const int spb = 16, land = 12;
    const double minFit = 0.45, maxFit = 1.6;
    BarFit f;
    f.bars = juce::jlimit (1, 4, perLine);
    if (count <= 0) return f;
    const double T = onsetSec[count - 1] - onsetSec[0];
    if (count == 1 || T < 0.04 || stepSec <= 0.0)
    {
        // una parola sola: sul quattro dell'ultima battuta della riga, come una rima
        for (int k = 0; k < count; ++k) { stepOut[k] = (juce::int64) ((f.bars - 1) * spb + (count == 1 ? land : 0)); residOut[k] = 0.0f; }
        return f;
    }
    const int unit = f.bars;
    double s = (double) ((f.bars - 1) * spb + land) * stepSec / T;
    while (s < minFit && f.bars < 8) { f.bars += unit; s = (double) ((f.bars - 1) * spb + land) * stepSec / T; }
    s = juce::jmin (s, maxFit);
    f.scale = s;
    const int endStep = (f.bars - 1) * spb + land;
    const double span = T * s / stepSec;
    for (int k = 0; k < count; ++k)
    {
        const double rel = (onsetSec[k] - onsetSec[0]) * s / stepSec;
        const auto back = (juce::int64) std::llround (span - rel);                // passi prima del quattro
        stepOut[k] = (juce::int64) endStep - back;
        residOut[k] = (float) ((double) back - (span - rel));                     // > 0: nel parlato cadeva un po' dopo
    }
    return f;
}

void Engine::barOffsets (const Transport& tr, double pitchRate)
{
    // RAP BARS: una riga del copione per battuta (vedi fitLine)
    const double stepSec = clock.stepBeats * 60.0 / juce::jmax (20.0, tr.bpm);
    const double rate = juce::jmax (0.05, pitchRate);

    // quante battute per riga: lo decide la riga "di mezzo" (la mediana delle durate), una volta per tutto il testo
    int nLines = 0;
    for (int a = 0; a < unitCount; )
    {
        int b = a;
        while (b + 1 < unitCount && ! units[b].lineEnd) ++b;
        if (b - a >= 2 && nLines < 256) lineSpan[nLines++] = (units[b].tSec - units[a].tSec) / rate;       // righe di almeno tre parole
        a = b + 1;
    }
    int perLine = 1;
    if (nLines > 0)
    {
        std::nth_element (lineSpan, lineSpan + nLines / 2, lineSpan + nLines);
        perLine = barsPerLine (lineSpan[nLines / 2], stepSec);
    }

    juce::int64 base = 0;
    int a = 0;
    while (a < unitCount)
    {
        int b = a;
        while (b + 1 < unitCount && ! units[b].lineEnd) ++b;
        const int n = b - a + 1;
        for (int k = 0; k < n; ++k) lineOnset[k] = units[a + k].tSec / rate;
        const auto f = fitLine (lineOnset, n, stepSec, lineStep, lineResid, perLine);
        for (int k = 0; k < n; ++k)
        {
            units[a + k].offStep = base + lineStep[k];
            units[a + k].fit = (float) f.scale;
            units[a + k].resid = lineResid[k];
        }
        base += (juce::int64) f.bars * 16;
        a = b + 1;
    }
}

double Engine::flowShift (const PlaySettings& ps, const Transport& tr, bool accent, double gapBeats)
{
    // FEEL: tutte le parole un filo dietro al beat (come chi parla sul tempo senza corrergli dietro).
    // HUMAN: ognuna un po' prima o un po' dopo, mai due volte uguale; i colpi forti restano più fermi.
    const double beatsPerMs = juce::jmax (20.0, tr.bpm) / 60000.0;
    double ms = (double) juce::jlimit (0.0f, 60.0f, ps.feelMs);
    const float hum = juce::jlimit (0.0f, 1.0f, ps.human);
    if (hum > 0.0f)
    {
        auto next = [this] { flow.rng = flow.rng * 1664525u + 1013904223u; return (double) (flow.rng >> 8) / 16777216.0; };
        const double tri = next() + next() - 1.0;                    // -1..1, più spesso vicino a zero
        double amount = 13.0 * (double) hum * (accent ? 0.55 : 1.0);
        if (gapBeats > 0.0) amount = juce::jmin (amount, 0.15 * gapBeats / beatsPerMs);       // a ritmi fitti lo spazio è poco
        ms += tri * amount;
    }
    return ms * beatsPerMs;
}

double Engine::preBeatsFor (const Take* t, const Unit& u, const PlaySettings& ps, const Transport& tr, double gapBeats) const
{
    // la parola parte prima del suo passo quanto basta perché sul passo cada la vocale; mai più di 300 ms,
    // e mai più di metà dello spazio dalla parola precedente (a ritmi fitti l'attacco si accorcia)
    if (t == nullptr || ps.reverse) return 0.0;
    const bool sing = singOn (ps, t);
    // in SING la velocità non dipende dalla nota, e la voce va fatta partire in anticipo di quanto serve a ricostruirla
    const double lat = sing ? (double) singLatency (t) * beatsPerSample : 0.0;
    if (u.anchor <= u.start) return lat;
    const double rate = sing ? 1.0 : std::pow (2.0, ((double) (flow.note >= 0 ? flow.note - 60 : 0) + ps.pitch) / 12.0);
    const double preSec = juce::jmin (0.30, (double) (u.anchor - u.start) / t->sampleRate / rate);
    double pre = preSec * juce::jmax (20.0, tr.bpm) / 60.0;
    if (gapBeats > 0.0) pre = juce::jmin (pre, 0.5 * gapBeats);
    return juce::jmax (0.0, pre) + lat;
}

void Engine::startFlow (int note, float vel, const Take* t, const PlaySettings& ps, const Transport& tr, int samplePos)
{
    const SingScore* sc = ps.melody ? scorePtr.load() : nullptr;
    if (sc != nullptr && (sc->events.empty() || ! singOn (ps, t) || t->pitch->syllCount.load() <= 0)) sc = nullptr;
    if (sc != nullptr)
    {
        // MELODY: le sillabe sulle note della melodia. La prima nota suona nell'istante del tasto.
        auto pu = ps; pu.unit = 2;
        buildUnits (t, pu);
        if (! tr.playing) blockBeat0 = -(double) samplePos * beatsPerSample;
        const double now = beatAt (samplePos);
        flow = Flow();
        flow.note = note; flow.vel = vel; flow.score = sc; flow.first = true;
        // la nota suonata è la prima nota della melodia: parte subito; le altre stanno sulla griglia contata dal
        // sedicesimo più vicino al tasto
        flow.origin = std::round (now * 4.0) / 4.0 - sc->events[0].beat;
        flow.ev = 0;
        flow.nextBeat = juce::jmin (now, flow.origin + sc->events[0].beat);
        flow.melNote = (float) (sc->events[0].midi + sc->transpose);
        flow.active = true;
        const auto& e0 = sc->events[0];
        flow.pre = (e0.syl >= 0 && e0.syl < unitCount) ? preBeatsFor (t, units[e0.syl], ps, tr, 0.0) : (double) singLatency (t) * beatsPerSample;
        flow.rng = 0x9E3779B9u ^ ((juce::uint32) unitCount * 2246822519u);       // sempre uguale per lo stesso take: ogni partenza suona come quella stampata
        flow.shift = 0.0;                                 // la nota suonata col tasto non aspetta nemmeno FEEL
        lastPattern = ps.pattern; lastRate = ps.rate; lastUnit = ps.unit; lastSteps = ps.stepsOverride;
        return;
    }
    buildUnits (t, ps);
    if (unitCount == 0) { flow.active = false; flowStep.store (-1); return; }

    // a trasporto fermo si parte subito, dall'inizio della battuta
    if (! tr.playing) blockBeat0 = -(double) samplePos * beatsPerSample;

    const auto& pat = pattern (ps.pattern);
    clock.set (pat, tr.barBeats, ps.rate, ps.swing);
    if (ps.stepsOverride != nullptr && ! pat.natural)
    {
        // un disegno al posto di quello della tabella (CUSTOM, chiusura piana): stessa griglia, altri colpi
        const int len = (int) std::strlen (ps.stepsOverride);
        if (len > 0) { clock.steps = ps.stepsOverride; clock.length = len; }
    }
    const double now = beatAt (samplePos);

    // LA NOTA È L'INIZIO DELLA FRASE. La prima parola suona nell'istante in cui il tasto viene premuto: non aspetta né il
    // passo né la battuta. Le parole dopo vanno sulla griglia del progetto, contata dal punto di griglia più vicino alla
    // nota: chi suona un filo prima o un filo dopo resta comunque a tempo.
    flow = Flow();
    flow.note = note; flow.vel = vel; flow.natural = pat.natural; flow.first = true;
    // il passo della griglia più vicino a "adesso"
    auto nearestStep = [this] (double beat)
    {
        const auto after = clock.stepAtOrAfterBeat (beat);
        return (clock.timeOf (after) - beat <= beat - clock.timeOf (after - 1)) ? after : after - 1;
    };

    if (flow.natural)
    {
        // il parlato tiene il suo fraseggio: ogni parola va sul passo più vicino; quelle che cadono
        // sullo stesso passo restano unite
        const double pitchRate = singOn (ps, t) ? 1.0 : std::pow (2.0, ((double) (note >= 0 ? note - 60 : 0) + ps.pitch) / 12.0);
        const double t0 = units[0].tSec;
        if (pat.bars) barOffsets (tr, pitchRate);            // RAP BARS: una riga per battuta, l'ultima parola sul quattro
        int m = 0;
        for (int k = 0; k < unitCount; ++k)
        {
            const double beats = (units[k].tSec - t0) / pitchRate * tr.bpm / 60.0;
            const auto off = pat.bars ? units[k].offStep : (juce::int64) std::llround (beats / clock.stepBeats);
            if (m > 0 && off <= units[m - 1].offStep)
            {
                units[m - 1].end = units[k].end;
                units[m - 1].sentenceEnd = units[m - 1].sentenceEnd || units[k].sentenceEnd;
                units[m - 1].lineEnd = units[m - 1].lineEnd || units[k].lineEnd;
            }
            else
            {
                units[m] = units[k];
                units[m].offStep = off;
                ++m;
            }
        }
        unitCount = m;
        if (pat.bars)
        {
            // RAP BARS: la battuta della frase comincia sulla nota. La prima riga parte sul tasto (non aspetta di
            // arrivare giusta sul suo quattro); le righe dopo restano come sono, ognuna con la rima sul quattro.
            flow.bars = true;
            const auto d = units[0].offStep;
            for (int k = 0; k < unitCount; ++k) { units[k].offStep -= d; if (units[k].lineEnd) break; }
        }
        // dove comincia la griglia della frase: sul passo più vicino alla nota. Se i passi sono più larghi di un
        // sedicesimo (NATURAL 1/8, TIME 1/2x) vale il sedicesimo più vicino: chi suona in levare resta in levare.
        const bool fine = clock.stepBeats <= 0.25 + 1.0e-9 || pat.stepsPerBar % 3 == 0;
        juce::int64 s0 = nearestStep (now);
        if (! fine)
        {
            const double gb = std::round (now * 4.0) / 4.0;
            s0 = clock.stepAtOrAfterBeat (gb - 1.0e-6);
            if (clock.timeOf (s0) > gb + 1.0e-6) --s0;                       // l'ultimo passo non dopo quel sedicesimo
            flow.gridShift = juce::jmax (0.0, gb - clock.timeOf (s0));
        }
        flow.startStep = s0 - units[0].offStep;
        flow.nextBeat = juce::jmin (now, naturalBeat (units[0], ps));          // subito
    }
    else
    {
        // disegni fissi: la prima parola suona subito; le altre sui colpi del disegno, che resta agganciato alle battute
        // del progetto. Se al prossimo colpo del disegno manca meno di un passo, la prima parola è quel colpo (due parole
        // a meno di un passo l'una dall'altra sarebbero un inciampo).
        auto s0 = nearestStep (now);
        if (! clock.isOnset (s0) && clock.isOnset (s0 + 1) && clock.timeOf (s0 + 1) - now < clock.stepBeats) ++s0;
        flow.step = s0;
        flow.nextBeat = juce::jmin (now, clock.timeOf (s0));                     // subito
    }
    flow.next = 0;
    flow.active = true;
    flow.pre = preBeatsFor (t, units[0], ps, tr, 0.0);
    flow.rng = 0x9E3779B9u ^ ((juce::uint32) unitCount * 2246822519u);       // sempre uguale per lo stesso take: ogni partenza suona come quella stampata
    flow.shift = 0.0;                                     // la parola suonata col tasto non aspetta nemmeno FEEL: il tempo lo dà chi suona
    lastPattern = ps.pattern; lastRate = ps.rate; lastUnit = ps.unit; lastSteps = ps.stepsOverride;
}

void Engine::resyncFlow (double now)
{
    // il trasporto è saltato (loop, stop, spostamento): la prossima parola va sul primo passo utile
    if (unitCount == 0) { flow.active = false; return; }
    if (flow.score != nullptr)
    {
        const auto& e = flow.score->events[(size_t) juce::jlimit (0, (int) flow.score->events.size() - 1, flow.ev)];
        flow.origin = std::ceil (now * 4.0 - 1.0e-9) / 4.0 - e.beat;
        flow.nextBeat = flow.origin + e.beat;
        return;
    }
    if (flow.natural)
    {
        const auto off = units[juce::jlimit (0, unitCount - 1, flow.next)].offStep;
        auto st = clock.stepAtOrAfterBeat (now) - off;
        if (flow.bars) { const juce::int64 spb = 16; st = (st >= 0 ? (st + spb - 1) / spb : -((-st) / spb)) * spb; }      // la riga resta sulla sua battuta
        flow.startStep = st;
        flow.gridShift = 0.0;
        flow.nextBeat = clock.timeOf (flow.startStep + off);
    }
    else
    {
        flow.step = clock.onsetAtOrAfter (clock.stepAtOrAfterBeat (now));
        flow.nextBeat = clock.timeOf (flow.step);
    }
}

void Engine::flowTriggerScore (const Take* t, const PlaySettings& ps, const Transport& tr, int samplePos)
{
    const auto& sc = *flow.score;
    const auto& e = sc.events[(size_t) flow.ev];
    const double here = flow.nextBeat, nowBeat = beatAt (samplePos);
    const double land = here + flow.shift;                            // dove cade davvero (FEEL, HUMAN)
    const double latBeats = (double) singLatency (t) * beatsPerSample;
    const double bar = juce::jmax (1.0, tr.barBeats);

    // lo scatto dopo
    int ne = flow.ev + 1; double nb = here; bool ended = false; double newOrigin = flow.origin;
    if (ne < (int) sc.events.size()) nb = flow.origin + sc.events[(size_t) ne].beat;
    else if (ps.loop)
    {
        newOrigin = flow.origin + std::ceil (sc.lengthBeats / bar - 1.0e-6) * bar;
        ne = 0; nb = newOrigin + sc.events[0].beat;
    }
    else ended = true;
    auto advance = [&]
    {
        if (ended) { flow.active = false; flow.pre = 0.0; return; }
        flow.origin = newOrigin; flow.ev = ne; flow.nextBeat = juce::jmax (nb, here + 1.0e-4);
        const auto& n = sc.events[(size_t) ne];
        flow.pre = (n.syl >= 0 && n.syl < unitCount) ? preBeatsFor (t, units[n.syl], ps, tr, flow.nextBeat - here) : latBeats;
        const double nbeat = sc.events[(size_t) ne].beat;
        flow.shift = flowShift (ps, tr, std::abs (nbeat - std::round (nbeat)) < 0.02, flow.nextBeat - here);
    };

    flow.melNote = (float) (e.midi + sc.transpose);                  // vale subito: una vocale tenuta cambia nota senza ripartire
    flowStep.store ((int) std::floor (std::fmod (juce::jmax (0.0, e.beat), bar) * 4.0 + 1.0e-6) % 16);
    if (e.syl < 0 || e.syl >= unitCount) { advance(); return; }
    // DUB VERSION: della melodia restano le note sul battito e quelle lunghe; le altre le lascia all'eco
    if (ps.dub && std::abs (e.beat - std::round (e.beat)) > 0.02 && e.len < 0.99) { advance(); return; }

    const auto& u = units[e.syl];
    const int anchor = u.anchor;
    const double srcPerBeat = 60.0 / juce::jmax (20.0, tr.bpm) * t->sampleRate;
    const double leadBeats = juce::jmax (0.0, land - nowBeat - latBeats);
    const double keepLate = juce::jmin ((double) (anchor - u.start), 0.060 * t->sampleRate);
    const int startAt = juce::jmax (u.start, anchor - (int) std::lround (juce::jmax (leadBeats * srcPerBeat, keepLate)));
    const double anchorBeat = nowBeat + latBeats + (double) (anchor - startAt) / srcPerBeat;

    // la sillaba deve durare quanto la sua nota (o le sue note): si allunga o si stringe la vocale
    const double gate = (double) juce::jlimit (0.25f, 1.0f, ps.gate);
    const double noteBeats = juce::jmax (0.05, e.len * gate - juce::jmax (0.0, anchorBeat - land));
    const double target = noteBeats * 60.0 / juce::jmax (20.0, tr.bpm);
    SingPlan plan; plan.from = anchor; plan.liveNote = true; plan.melody = true; plan.note = flow.note >= 0 ? flow.note : 60;
    plan.autoRate = false;                                           // la durata la dà la nota, non SPEED
    double vSec = 0, uSec = 0;
    t->pitch->voicedUnvoiced (anchor, u.end, t->sampleRate, vSec, uSec);
    const double wordSec = vSec + uSec;
    if (wordSec > 0.02)
    {
        if (target >= wordSec) plan.sv = vSec > 0.03 ? (float) juce::jmin (16.0, (target - uSec) / vSec) : 1.0f;      // una vocale tenuta su più note può durare molto
        else if (vSec > 0.03 && target - uSec >= 0.4 * vSec) plan.sv = (float) ((target - uSec) / vSec);
        else plan.sv = plan.su = (float) juce::jmax (0.4, target / wordSec);
    }
    int gateSamples = -1;
    if (ps.gate < 1.95f) gateSamples = juce::jmax (32, (int) ((juce::jmax (0.0, anchorBeat - nowBeat) + noteBeats) / beatsPerSample));

    const float fl = juce::jlimit (0.0f, 1.0f, ps.fluid);
    releaseVoices (kFlow, -1, 10.0f + 110.0f * fl * fl);             // la sillaba prima sfuma sotto la nuova
    auto pf = ps;
    pf.attackMs = juce::jmax (ps.attackMs, 2.0f + 8.0f * fl);
    pf.releaseMs = juce::jmax (ps.releaseMs, 30.0f);
    float g = flow.vel;
    if (ps.human > 0.001f)
    {
        flow.rng = flow.rng * 1664525u + 1013904223u;
        g *= 1.0f - 0.18f * juce::jlimit (0.0f, 1.0f, ps.human) * ((float) (flow.rng >> 8) / 16777216.0f);
    }
    addHarmonies (startVoice (t, kFlow, flow.note, u.start, u.end, 0.0, g, pf, ps.dub ? -1 : gateSamples, startAt, &plan), ps);
    advance();
}

void Engine::flowTrigger (const Take* t, const PlaySettings& ps, const Transport& tr, int samplePos)
{
    if (flow.score != nullptr) { flowTriggerScore (t, ps, tr, samplePos); return; }
    const auto& u = units[flow.next];
    const double here = flow.nextBeat;                    // il passo della griglia
    const double land = here + flow.shift;                // dove deve cadere davvero l'appoggio (FEEL, HUMAN)
    const double nowBeat = beatAt (samplePos);            // adesso (di norma un po' prima)
    const double semis = (double) (flow.note >= 0 ? flow.note - 60 : 0) + ps.pitch;
    const bool sing = singOn (ps, t);
    const double pitchRate = sing ? 1.0 : std::pow (2.0, semis / 12.0);          // in SING la nota non cambia la velocità
    const double latBeats = sing ? (double) singLatency (t) * beatsPerSample : 0.0;
    const int anchor = ps.reverse ? u.start : u.anchor;
    // con STRETCH una parola si può stringere fino a metà: conta così per "WHOLE WORDS". La durata è quella che la
    // parola ha adesso (SPEED, WORD): una parola rallentata occupa più passi
    const double durBeats = (ps.reverse ? (double) (u.end - anchor) / t->sampleRate : u.dSec) / pitchRate * tr.bpm / 60.0 * (sing && ps.stretch ? 0.55 : 1.0);
    const double bar = juce::jmax (1.0, tr.barBeats);

    bool ended = false, accent = true, nextAccent = false, muted = false;
    double nextBeat = here;
    int nextIdx = flow.next + 1;

    if (flow.natural)
    {
        // DUB VERSION senza un disegno: restano le parole che cadono sul battito
        if (ps.dub) { const int perBeat = juce::jmax (1, clock.length / 4); muted = ! flow.first && (clock.idx (flow.startStep + u.offStep) % perBeat) != 0; }
        if (nextIdx < unitCount)
            nextBeat = naturalBeat (units[nextIdx], ps);
        else if (ps.loop)
        {
            const double boundary = std::ceil ((here + durBeats) / bar - 1.0e-6) * bar;
            flow.startStep = clock.stepAtOrAfterBeat (boundary);
            flow.gridShift = 0.0;
            nextIdx = 0;
            nextBeat = naturalBeat (units[0], ps);
        }
        else ended = true;
        flowStep.store (clock.idx (flow.startStep + u.offStep));
    }
    else
    {
        accent = flow.first || clock.isAccent (flow.step);          // la parola suonata col tasto è sempre un colpo forte
        muted = ps.dub && ! accent;                       // DUB VERSION: parlano solo i colpi forti
        flowStep.store (clock.idx (flow.step));
        auto m = clock.onsetAtOrAfter (flow.step + 1);

        if (nextIdx >= unitCount)
        {
            if (ps.loop)
            {
                const double boundary = std::ceil ((here + juce::jmin (durBeats, bar)) / bar - 1.0e-6) * bar;
                m = clock.onsetAtOrAfter (clock.stepAtOrAfterBeat (boundary));
                nextIdx = 0;
            }
            else ended = true;
        }
        else if (ps.fit && durBeats > (clock.timeOf (m) - here) + 0.35 * clock.stepBeats)
        {
            // parola più lunga del suo spazio: la prossima va sul primo pallino dopo la sua fine
            // (con un po' di tolleranza: la coda di una parola si può coprire)
            m = juce::jmax (m, clock.onsetAtOrAfter (clock.stepAtOrAfterBeat (here + durBeats - 0.35 * clock.stepBeats)));
        }
        if (nextIdx < unitCount && nextIdx != 0 && u.sentenceEnd && ps.breath != 0)
        {
            // respiro a fine frase: si riparte dal prossimo battito (o dalla prossima battuta)
            const double grid = ps.breath == 1 ? 1.0 : bar;
            const double boundary = std::ceil ((here + juce::jmin (durBeats, grid * 2.0)) / grid - 1.0e-6) * grid;
            m = juce::jmax (m, clock.onsetAtOrAfter (clock.stepAtOrAfterBeat (boundary)));
        }
        flow.step = m;
        nextBeat = clock.timeOf (m);
        nextAccent = clock.isAccent (m);
    }

    // di quanto partirà in anticipo la parola dopo, e di quanto cadrà spostata
    double preNext = 0.0, shiftNext = 0.0;
    if (! ended)
    {
        nextBeat = juce::jmax (nextBeat, here + 1.0e-4);
        preNext = preBeatsFor (t, units[nextIdx], ps, tr, nextBeat - here);
        shiftNext = flowShift (ps, tr, nextAccent, nextBeat - here);
    }
    const double nextLand = juce::jmax (nextBeat + shiftNext, land + 1.0e-4);
    auto advance = [&]
    {
        flow.first = false;
        if (ended) { flow.active = false; flow.pre = 0.0; }
        else       { flow.next = nextIdx; flow.nextBeat = nextBeat; flow.pre = preNext; flow.shift = shiftNext; }
    };
    if (flowTrace != nullptr) flowTrace->push_back ({ flow.next, u.start, u.end, here, land, accent, muted });
    if (muted) { advance(); return; }                     // la parola passa senza suonare: il testo va avanti lo stesso

    // da dove si entra nella parola: quello che c'è prima dell'appoggio deve stare nel tempo che manca al passo.
    // Se il tempo non c'è (la prima parola, suonata dal vivo) si tengono al massimo 60 ms di attacco.
    const double leadBeats = juce::jmax (0.0, land - nowBeat - latBeats);
    const double srcPerBeat = 60.0 / juce::jmax (20.0, tr.bpm) * pitchRate * t->sampleRate;       // campioni del take per battito
    const double preSrc = (double) (anchor - u.start);
    double keepLate = juce::jmin (preSrc, 0.060 * pitchRate * t->sampleRate);
    if (! ended) keepLate = juce::jmin (keepLate, 0.25 * (nextLand - land) * srcPerBeat);          // a ritmi fitti ancora meno
    const double keepSrc = juce::jmax (leadBeats * srcPerBeat, keepLate);
    const int startAt = juce::jmax (u.start, anchor - (int) std::lround (keepSrc));
    const double anchorBeat = nowBeat + latBeats + (double) (anchor - startAt) / srcPerBeat;      // quando suonerà davvero l'appoggio

    // durata della parola: fino all'attacco della prossima × GATE (oppure intera)
    int gateSamples = -1;
    const bool full = ps.gate >= 1.95f || ps.dub;         // in DUB VERSION la parola rimasta suona fino in fondo
    if (! full && ! ended)
    {
        const double fromAnchor = juce::jmax (0.0, (nextLand - (preNext - latBeats)) - anchorBeat) * (double) ps.gate;
        gateSamples = juce::jmax (32, (int) ((juce::jmax (0.0, anchorBeat - nowBeat) + fromAnchor) / beatsPerSample));
    }
    const float fl = ps.reverse ? 0.0f : juce::jlimit (0.0f, 1.0f, ps.fluid);
    float g = flow.vel * (accent ? 1.0f : 1.0f - 0.55f * juce::jlimit (0.0f, 1.0f, ps.accent));
    if (ps.human > 0.001f)
    {
        // HUMAN: nessuno dice due parole con la stessa forza
        flow.rng = flow.rng * 1664525u + 1013904223u;
        g *= 1.0f - 0.22f * juce::jlimit (0.0f, 1.0f, ps.human) * ((float) (flow.rng >> 8) / 16777216.0f);
    }
    if (gateSamples > 0 && fl > 0.0f && ! ended)
        gateSamples += (int) (juce::jmin (0.5 * (nextBeat - here), 0.12 * tr.bpm / 60.0) * fl / beatsPerSample);    // un filo di coda in più

    if (sing)
    {
        // SING: quanto deve durare la parola (dall'appoggio in poi) per arrivare giusta all'attacco della prossima
        SingPlan plan;
        plan.from = anchor; plan.liveNote = true; plan.note = flow.note >= 0 ? flow.note : 60;
        // Senza STRETCH la parola dura quanto vogliono SPEED e WORD (plan.autoRate). Con STRETCH deve riempire uno
        // spazio preciso, e SPEED / WORD contano per quanto è lunga "di suo" (wordNow), cioè per dove cade sulla griglia.
        // (l'ultima parola del testo di norma resta com'è; in RAP BARS va al passo della sua riga, come le altre)
        if (ps.stretch && ! u.say && (! ended || u.fit > 0.0f))
        {
            plan.autoRate = false;
            double vSec = 0, uSec = 0;
            t->pitch->voicedUnvoiced (anchor, u.end, t->sampleRate, vSec, uSec);
            const double wordSec = vSec + uSec;
            const double wordNow = unitsWarped ? wordSec * (double) u.L : wordSec;        // com'è lunga con SPEED e WORD
            double target;
            if (ended) target = wordNow * (double) u.fit;
            else if (flow.natural)
            {
                // il fraseggio resta quello del parlato: la parola cresce o cala quanto lo spazio fino alla successiva
                const double gapSec = juce::jmax (0.02, (nextLand - (preNext - latBeats)) - anchorBeat) * 60.0 / juce::jmax (20.0, tr.bpm);
                const auto& nx = units[nextIdx];
                const bool follows = nextIdx == flow.next + 1 && nx.start > anchor;
                const double natGap = ! follows ? wordNow : (unitsWarped ? nx.sSec - u.tSec : (double) (nx.start - anchor) / t->sampleRate);
                target = wordNow * gapSec / juce::jmax (0.02, natGap);
                // RAP BARS: la parola che chiude la riga va al passo della sua riga (la pausa che nel parlato la separa
                // dalla riga dopo non conta), e comunque non oltre l'attacco della riga dopo
                if (u.fit > 0.0f && u.lineEnd) target = juce::jmin (wordNow * (double) u.fit, gapSec);
            }
            else
            {
                const double gapSec = juce::jmax (0.02, (nextLand - (preNext - latBeats)) - anchorBeat) * 60.0 / juce::jmax (20.0, tr.bpm);
                target = gapSec * (double) juce::jlimit (0.25f, 1.0f, ps.gate);          // metriche fisse: la parola riempie il suo passo
            }
            if (wordSec > 0.02)
            {
                if (target >= wordSec) plan.sv = vSec > 0.03 ? (float) juce::jmin (3.0, (target - uSec) / vSec) : 1.0f;
                else if (vSec > 0.03 && target - uSec >= 0.5 * vSec) plan.sv = (float) ((target - uSec) / vSec);
                else plan.sv = plan.su = (float) juce::jmax (0.45, target / wordSec);
            }
        }
        if (ps.dub) releaseVoices (kFlow, -1, 140.0f);            // la parola prima suona finché non arriva la prossima che parla
        else if (ps.gate < 1.45f) releaseVoices (kFlow, -1, 6.0f + 165.0f * fl * fl);
        auto pf = ps;
        pf.attackMs = juce::jmax (ps.attackMs, 1.5f + 9.0f * fl);
        auto* v = startVoice (t, kFlow, flow.note, u.start, u.end, semis, g, pf, gateSamples, startAt, &plan);
        if (v != nullptr) { v->say = u.say; if (u.say) v->scoop = 0.0f; }
        addHarmonies (v, ps);
        advance();
        return;
    }

    // FLUID: se nel parlato originale la parola dopo segue questa senza stacco, la voce può continuare un po'
    // oltre la fine della parola (invece di sfumare sul confine)
    const int glueWin = (int) ((0.015 + 0.075 * fl) * t->sampleRate * pitchRate);
    const int contiguous = (int) (0.012 * t->sampleRate);
    int playEnd = u.end;
    if (fl > 0.05f && ! ended && nextIdx > 0 && nextIdx < unitCount && std::abs (units[nextIdx].start - u.end) < contiguous)
        playEnd = juce::jmin (t->length(), u.end + glueWin);

    // FLUID, 1: dove nel parlato originale questa parola segue l'altra senza stacco, e la voce che suona è già
    // arrivata quasi lì, non si riparte: la stessa voce prosegue nella parola nuova (nessuna cucitura)
    if (fl > 0.05f && flow.next > 0)
    {
        const auto& prev = units[flow.next - 1];
        if (std::abs (prev.end - u.start) < contiguous)
            for (auto& v : voices)
                if (v.on && (! v.releasing || v.env > 0.3f) && v.kind == kFlow && v.take == t && ! v.reverse
                    && v.rEnd >= prev.end - 64 && std::abs ((int) v.pos - startAt) <= glueWin)
                {
                    v.releasing = false;
                    v.rEnd = playEnd;
                    v.gateLeft = gateSamples;
                    for (auto& o : voices) if (&o != &v && o.on && o.kind == kFlow) { o.releasing = true; o.relInc = juce::jmax (o.relInc, 1.0f / (float) (0.04 * sr)); }
                    advance();
                    return;
                }
    }

    // FLUID, 2: la parola prima non si taglia di colpo, sfuma sotto la nuova (fino a 170 ms); attacco più morbido
    if (ps.dub) releaseVoices (kFlow, -1, 140.0f);
    else if (ps.gate < 1.45f) releaseVoices (kFlow, -1, 6.0f + 165.0f * fl * fl);
    auto pf = ps;
    pf.attackMs = juce::jmax (ps.attackMs, 1.5f + 9.0f * fl);
    startVoice (t, kFlow, flow.note, u.start, playEnd, semis, g, pf, gateSamples, startAt);
    advance();
}

//======================================================================================
void Engine::noteOn (int note, float vel, const Take* t, const PlaySettings& ps, const Transport& tr, int samplePos)
{
    const float gain = 0.35f + 0.65f * vel;
    if (note >= adlibNote)
    {
        // AD-LIB: da C5 in su ogni tasto è una frase del take delle esclamazioni; suona intera, sopra tutto il resto,
        // e con TUNE acceso su una scala viene intonata anche lei
        const Take* a = adlibPtr.load();
        if (a != nullptr && a->length() > 64 && ! a->phrases.empty())
        {
            const auto& ph = a->phrases[(size_t) ((note - adlibNote) % (int) a->phrases.size())];
            auto pa = ps; pa.reverse = false; pa.stretch = false; pa.melody = false; pa.attackMs = juce::jmax (ps.attackMs, 2.0f);
            SingPlan plan; plan.from = ph.start; plan.note = -1;
            for (auto& v : voices) if (v.on && v.kind == kAdlib && v.note == note) { v.releasing = true; v.relInc = 1.0f / (float) (0.012 * sr); }
            startVoice (a, kAdlib, note, ph.start, ph.end, ps.pitch, gain * 0.9f, pa, -1, -1, &plan);
            return;
        }
    }
    if (t == nullptr || t->length() < 64) return;

    switch (ps.mode)
    {
        case modeFlow:
            // con TUNE acceso, un altro tasto premuto mentre la frase va cambia la nota senza farla ripartire
            if ((ps.tune || flow.score != nullptr) && flow.active && heldCount > 0 && singOn (ps, t))
            {
                if (heldCount < 16) held[heldCount++] = note;
                flow.note = note;
                break;
            }
            heldCount = 0; held[heldCount++] = note;
            releaseVoices (kFlow, -1, 6.0f);
            startFlow (note, gain, t, ps, tr, samplePos);
            break;

        case modeSlice:
        {
            // una fetta per tasto da C1 in su (parole o frasi), una alla volta come nel Simpler
            const bool bySyll = ps.unit == 2 && t->pitch != nullptr && t->pitch->syllCount.load() > 0;
            const bool byPhrase = ps.unit == 1 && ! t->phrases.empty();
            const int count = bySyll ? t->pitch->syllCount.load() : (byPhrase ? (int) t->phrases.size() : (int) t->words.size());
            releaseVoices (kKey, -1, 5.0f);
            if (count <= 0 || note < baseNote) { startVoice (t, kKey, note, 0, t->length(), ps.pitch, gain, ps, -1); break; }
            const int idx = (note - baseNote) % count;
            const int a = bySyll ? t->pitch->sylls[(size_t) idx].start : (byPhrase ? t->phrases[(size_t) idx].start : t->words[(size_t) idx].start);
            int b = bySyll ? t->pitch->sylls[(size_t) idx].end : (byPhrase ? t->phrases[(size_t) idx].end : t->words[(size_t) idx].end);
            if (ps.slicePlay == 2) b = t->length();                 // THRU: da qui in avanti, finché si tiene il tasto
            SingPlan plan; plan.from = a; plan.note = -1;           // in SLICE il tasto sceglie la fetta, non la nota
            startVoice (t, kKey, note, a, b, ps.pitch, gain, ps, -1, -1, &plan);
            if (! bySyll && ! byPhrase) { sliceHit.store (idx); sliceSeq.fetch_add (1); }      // la parola suonata: è quella che gira WORD
            break;
        }

        case modeOneShot:
            releaseVoices (kKey, -1, 5.0f);                         // una voce sola: la nota nuova taglia la precedente
            [[fallthrough]];

        default:    // CLASSIC: intonata su tutta la tastiera, polifonica
        {
            const int len = t->length();
            int a = (int) (juce::jlimit (0.0f, 1.0f, ps.start) * (float) len);
            int b = (int) (juce::jlimit (0.0f, 1.0f, ps.end) * (float) len);
            if (b - a < 64) { a = 0; b = len; }
            SingPlan plan; plan.from = a; plan.note = note; plan.noteSemis = (float) (note - 60);
            addHarmonies (startVoice (t, kKey, note, a, b, (double) (note - 60) + ps.pitch, gain, ps, -1, -1, &plan), ps);
            break;
        }
    }
}

void Engine::noteOff (int note, const PlaySettings& ps)
{
    for (int i = 0; i < heldCount; ++i)
        if (held[i] == note) { for (int k = i; k + 1 < heldCount; ++k) held[k] = held[k + 1]; --heldCount; break; }
    if (flow.active && flow.note == note)
    {
        if ((ps.tune || flow.score != nullptr) && heldCount > 0) flow.note = held[heldCount - 1];   // si torna al tasto ancora tenuto
        else { flow.active = false; flowStep.store (-1); }                                    // la parola in corso finisce da sola
    }
    const bool gated = ps.mode == modeClassic || (ps.mode == modeSlice && ps.slicePlay != 0);
    if (gated) releaseVoices (kKey, note, ps.releaseMs);
}

void Engine::process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi, const Transport& tr, const PlaySettings& ps)
{
    const int n = out.getNumSamples();
    if (n <= 0 || out.getNumChannels() < 2) return;

    rps = ps;
    const Take* take = takePtr.load();
    if (flow.active && flow.score != nullptr && (flow.score != scorePtr.load() || ! ps.melody))
    {
        flow.active = false; flowStep.store (-1);                     // la partitura è cambiata sotto: ci si ferma, non si legge memoria vecchia
    }
    if (take != lastTake)
    {
        releaseVoices (-1, -1, 5.0f);          // il take vecchio resta vivo abbastanza da sfumare
        flow.active = false; flowStep.store (-1);
        lastTake = take;
    }
    if (const Take* ad = adlibPtr.load(); ad != lastAdlib)
    {
        releaseVoices (kAdlib, -1, 5.0f);
        lastAdlib = ad;
    }

    beatsPerSample = juce::jmax (20.0, tr.bpm) / 60.0 / sr;
    blockBeat0 = tr.playing ? tr.ppq : freeBeat;
    if (flow.active)
    {
        if (flow.score == nullptr && (ps.pattern != lastPattern || ps.rate != lastRate || ps.unit != lastUnit || ps.stepsOverride != lastSteps))
            startFlow (flow.note, flow.vel, take, ps, tr, 0);                  // metrica cambiata: la frase riparte
        else
        {
            clock.swing = (pattern (ps.pattern).stepsPerBar % 3 == 0) ? 0.0 : (double) ps.swing;
            if (std::abs (blockBeat0 - expectedBeat) > 0.02) resyncFlow (blockBeat0);
        }
    }

    switch (auditionCmd.exchange (0))
    {
        case 1:
            releaseVoices (-1, -1, 5.0f);
            flow.active = false;
            if (take != nullptr)
            {
                if (ps.mode == modeFlow) startFlow (-100, 0.9f, take, ps, tr, 0);
                else
                {
                    const int len = take->length();
                    int a = ps.mode <= modeOneShot ? (int) (ps.start * (float) len) : 0;
                    int b = ps.mode <= modeOneShot ? (int) (ps.end * (float) len) : len;
                    if (b - a < 64) { a = 0; b = len; }
                    startVoice (take, kAudition, -100, a, b, ps.pitch, 0.9f, ps, -1);
                }
            }
            break;
        case 2:
            releaseVoices (-1, -1, 8.0f);
            flow.active = false; flowStep.store (-1);
            break;
        case 3:
            releaseVoices (kAudition, -1, 5.0f);
            if (take != nullptr) startVoice (take, kAudition, -100, audA.load(), audB.load(), ps.pitch, 0.9f, ps, -1);
            break;
        default: break;
    }

    auto it = midi.begin();
    int pos = 0, guard = 0;
    while (pos < n)
    {
        // eventi MIDI in questo punto
        while (it != midi.end() && (*it).samplePosition <= pos)
        {
            const auto m = (*it).getMessage();
            if (m.isNoteOn())                              noteOn (m.getNoteNumber(), m.getFloatVelocity(), take, ps, tr, pos);
            else if (m.isNoteOff())                        noteOff (m.getNoteNumber(), ps);
            else if (m.isAllNotesOff() || m.isAllSoundOff()) { releaseVoices (-1, -1, 8.0f); flow.active = false; flowStep.store (-1); }
            ++it;
        }
        int segEnd = (it != midi.end()) ? juce::jlimit (pos + 1, n, (*it).samplePosition) : n;

        if (flow.active && take != nullptr)
        {
            const double delta = (flow.nextBeat + flow.shift - flow.pre - beatAt (pos)) / beatsPerSample;
            const int at = pos + (int) std::ceil (delta - 1.0e-6);
            if (at <= pos)
            {
                if (++guard < 256) { flowTrigger (take, ps, tr, pos); continue; }
            }
            else if (at < segEnd) segEnd = at;
        }

        render (out, pos, segEnd);
        pos = segEnd;
    }

    expectedBeat = blockBeat0 + (double) n * beatsPerSample;
    freeBeat = expectedBeat;                      // se il trasporto si ferma, l'orologio interno continua da qui
    processedSamples.fetch_add (n);

    // per l'interfaccia
    const Voice* newest = nullptr;
    for (auto& v : voices) if (v.on && (newest == nullptr || v.age > newest->age)) newest = &v;
    if (newest != nullptr && newest->take != nullptr && newest->take->length() > 0)
        playhead.store ((float) (newest->pos / (double) newest->take->length()));
    else
        playhead.store (-1.0f);
    if (! flow.active && newest == nullptr) flowStep.store (-1);
    busy.store (flow.active || newest != nullptr);
}

//======================================================================================
juce::AudioBuffer<float> renderOffline (const Take& take, PlaySettings ps, const FxParams* fxp, double bpm, double sampleRate, const SingScore* score)
{
    const int block = 512;
    Engine eng;
    eng.prepare (sampleRate);
    eng.setTake (&take);
    eng.setScore (score);
    FxChain chain;
    if (fxp != nullptr) chain.prepare (sampleRate, block);

    ps.loop = false;
    Transport tr; tr.bpm = bpm; tr.playing = true; tr.ppq = 0; tr.barBeats = 4.0;
    const double bps = bpm / 60.0 / sampleRate;

    const int maxLen = (int) (sampleRate * 120.0);
    juce::AudioBuffer<float> out (2, maxLen);
    out.clear();
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.85f), 0);

    int written = 0, quiet = 0, lastLoud = 0;
    FxParams fp; if (fxp != nullptr) { fp = *fxp; fp.bpm = bpm; }
    while (written + block <= maxLen)
    {
        buf.clear();
        tr.ppq = (double) written * bps;
        eng.process (buf, midi, tr, ps);
        midi.clear();
        if (fxp != nullptr) chain.process (buf, fp);
        out.copyFrom (0, written, buf, 0, 0, block);
        out.copyFrom (1, written, buf, 1, 0, block);
        written += block;
        const float pk = juce::jmax (buf.getMagnitude (0, 0, block), buf.getMagnitude (1, 0, block));
        if (pk > 0.0015f) { quiet = 0; lastLoud = written; } else quiet += block;
        if (! eng.isBusy() && quiet > (int) (sampleRate * 0.35) && written > block * 4) break;
    }

    int len = juce::jmin (written, lastLoud + (int) (sampleRate * 0.25));
    if (ps.mode == modeFlow)
    {
        // a battute intere: in Live il clip resta in griglia
        const double barSamples = 4.0 / bps;
        const int bars = juce::jmax (1, (int) std::ceil ((double) len / barSamples - 0.02));
        len = juce::jmin (maxLen, (int) std::llround ((double) bars * barSamples));
    }
    len = juce::jmax (256, len);
    juce::AudioBuffer<float> result (2, len);
    result.clear();
    result.copyFrom (0, 0, out, 0, 0, juce::jmin (len, written));
    result.copyFrom (1, 0, out, 1, 0, juce::jmin (len, written));
    // un file non può superare il fondo scala: se serve, tutto un filo più piano (succede con voci alzate di molto)
    const float top = result.getMagnitude (0, len);
    if (top > 0.985f) result.applyGain (0.985f / top);
    if (ps.mode != modeFlow)
    {
        const int fo = juce::jmin (len, (int) (sampleRate * 0.02));
        result.applyGainRamp (len - fo, fo, 1.0f, 0.0f);
    }
    return result;
}
}
