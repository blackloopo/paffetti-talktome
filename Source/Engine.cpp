#include "Engine.h"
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
bool Engine::singOn (const PlaySettings& ps, const Take* t) const noexcept
{
    return (ps.stretch || ps.tune || std::abs (ps.formant) > 0.02f || (ps.melody && ps.mode == modeFlow && scorePtr.load() != nullptr)) && ! ps.reverse
           && t != nullptr && t->pitch != nullptr && t->pitch->marks.size() > 4;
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
        v->rng = 22695477u * (juce::uint32) v->age + 1u;
        std::memset (rings[v - voices], 0, sizeof (rings[0]));
        if (v->gateLeft > 0) v->gateLeft += v->latency;
    }
    return v;
}

//======================================================================================
// SING: un periodo della voce alla volta. Ogni periodo è una piccola finestra presa dal take attorno a un colpo
// delle corde vocali; rimettendole più vicine o più lontane cambia la nota ma non il timbro; ripetendole o
// saltandole cambia la durata ma non la nota.
//======================================================================================
void Engine::emitGrain (Voice& v, float* ring)
{
    const auto& pm = *v.pm;
    const Take* t = v.take;
    const int n = t->length();
    const float* d = t->audio.getReadPointer (0);
    const double ratio = t->sampleRate / sr;                 // campioni del take per campione d'uscita
    const auto& M = pm.marks;
    const int last = (int) M.size() - 1;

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
            v.untilGrain += ahead / ratio;
            v.src = (double) M[(size_t) k].pos;
            v.mark = k;
            return;
        }
    }
    v.wasVoiced = M[(size_t) k].voiced;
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
    const double local = v.src < (double) v.stretchFrom ? 1.0 : (double) (m.voiced ? v.stretchV : v.stretchU);

    double centre = (double) m.pos, tsOut = nat / ratio;
    float gain = 1.0f;
    if (m.voiced)
    {
        const float natMidi = scale::midiOf ((float) (t->sampleRate / nat));
        const float smoothMidi = scale::midiOf ((float) (t->sampleRate / ta));
        const int note = v.liveNote ? (flow.note >= 0 ? flow.note : 60) : v.singNote;
        const float semis = (v.liveNote ? (float) (flow.note >= 0 ? flow.note - 60 : 0) : v.noteSemis) + rps.pitch;
        float outMidi = natMidi + semis;
        if (rps.tune || v.melody)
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
            const float lock = juce::jlimit (0.0f, 1.0f, rps.lock);
            if (v.curNote < -500.0f) v.curNote = target;
            else
            {
                const double glide = 0.004 + 0.07 * (1.0 - (double) lock);
                v.curNote += (target - v.curNote) * (float) (1.0 - std::exp (-(tsOut / sr) / glide));
            }
            // lock = 1: nota ferma; meno: resta una parte della cantilena naturale (e del tremolio della voce)
            outMidi = v.curNote + (smoothMidi - base) * (1.0f - lock) + (natMidi - smoothMidi) * (1.0f - lock);
        }
        const double hz = juce::jlimit (45.0, 1100.0, (double) scale::hzOf (outMidi));
        tsOut = sr / hz;
        gain = (float) juce::jlimit (0.5, 1.6, std::sqrt (tsOut / juce::jmax (1.0, juce::jmin ((double) v.latency, nat / step))));
    }
    else
    {
        // senza voce (s, f, respiri) non c'è una nota: si legge dove si è arrivati; se si sta allungando, ogni finestra
        // viene presa un po' più in qua o in là, così il soffio non diventa un ronzio
        centre = v.src;
        if (local > 1.05)
        {
            v.rng = v.rng * 1664525u + 1013904223u;
            centre += ((double) (v.rng >> 8) / 16777216.0 - 0.5) * ta;
        }
    }

    const int h = (int) half;
    if (h >= 2)
    {
        const double inv = juce::MathConstants<double>::pi / half;
        for (int i = -h; i < h; ++i)
        {
            const double sp = centre + (double) i * step;
            if (sp < 0.0 || sp >= (double) (n - 1)) continue;
            const int i0 = (int) sp; const float fr = (float) (sp - (double) i0);
            const float smp = d[i0] + (d[i0 + 1] - d[i0]) * fr;
            const float w = 0.5f + 0.5f * (float) std::cos ((double) i * inv);
            ring[(v.ringPos + v.latency + i) & ringMask] += w * gain * smp;
        }
    }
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
        L[i] += s; R[i] += s;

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
        }
    }
    else
    {
        for (auto& w : t->words)
        {
            if (unitCount >= maxUnits) break;
            auto& u = units[unitCount++];
            u.start = w.start; u.end = w.end; u.sentenceEnd = w.sentenceEnd;
            u.anchor = juce::jlimit (u.start, juce::jmax (u.start, u.end - 1), w.anchor);
            u.tSec = (double) u.anchor / t->sampleRate; u.offStep = 0;       // sul beat va l'appoggio (l'attacco della voce), non l'inizio del soffio
        }
    }
    if (unitCount == 0 && t->length() > 64)
    {
        auto& u = units[unitCount++];
        u.start = 0; u.end = t->length(); u.anchor = 0; u.sentenceEnd = true; u.tSec = 0; u.offStep = 0;
    }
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
        // MELODY: le sillabe sulle note della melodia. Si parte dal prossimo sedicesimo (o subito, a trasporto fermo).
        auto pu = ps; pu.unit = 2;
        buildUnits (t, pu);
        if (! tr.playing) blockBeat0 = -(double) samplePos * beatsPerSample;
        const double now = beatAt (samplePos);
        const double lateTol = 0.045 * tr.bpm / 60.0;
        flow = Flow();
        flow.note = note; flow.vel = vel; flow.score = sc;
        flow.origin = std::ceil ((now - lateTol) * 4.0 - 1.0e-9) / 4.0;
        flow.ev = 0;
        flow.nextBeat = flow.origin + sc->events[0].beat;
        flow.melNote = (float) (sc->events[0].midi + sc->transpose);
        flow.active = true;
        const auto& e0 = sc->events[0];
        flow.pre = (e0.syl >= 0 && e0.syl < unitCount) ? preBeatsFor (t, units[e0.syl], ps, tr, 0.0) : (double) singLatency (t) * beatsPerSample;
        lastPattern = ps.pattern; lastRate = ps.rate; lastUnit = ps.unit;
        return;
    }
    buildUnits (t, ps);
    if (unitCount == 0) { flow.active = false; flowStep.store (-1); return; }

    // a trasporto fermo si parte subito, dall'inizio della battuta
    if (! tr.playing) blockBeat0 = -(double) samplePos * beatsPerSample;

    const auto& pat = pattern (ps.pattern);
    clock.set (pat, tr.barBeats, ps.rate, ps.swing);
    const double now = beatAt (samplePos);
    const double lateTol = 0.045 * tr.bpm / 60.0;        // chi suona 45 ms dopo il passo parte comunque subito

    flow = Flow();
    flow.note = note; flow.vel = vel; flow.natural = pat.natural;

    if (flow.natural)
    {
        // il parlato tiene il suo fraseggio: ogni parola va sul passo più vicino; quelle che cadono
        // sullo stesso passo restano unite
        const double pitchRate = singOn (ps, t) ? 1.0 : std::pow (2.0, ((double) (note >= 0 ? note - 60 : 0) + ps.pitch) / 12.0);
        const double t0 = units[0].tSec;
        int m = 0;
        for (int k = 0; k < unitCount; ++k)
        {
            const double beats = (units[k].tSec - t0) / pitchRate * tr.bpm / 60.0;
            const auto off = (juce::int64) std::llround (beats / clock.stepBeats);
            if (m > 0 && off <= units[m - 1].offStep)
            {
                units[m - 1].end = units[k].end;
                units[m - 1].sentenceEnd = units[m - 1].sentenceEnd || units[k].sentenceEnd;
            }
            else
            {
                units[m] = units[k];
                units[m].offStep = off;
                ++m;
            }
        }
        unitCount = m;
        flow.startStep = clock.stepAtOrAfterBeat (now - lateTol);
        flow.nextBeat = clock.timeOf (flow.startStep + units[0].offStep);
    }
    else
    {
        flow.step = clock.onsetAtOrAfter (clock.stepAtOrAfterBeat (now - lateTol));
        flow.nextBeat = clock.timeOf (flow.step);
    }
    flow.next = 0;
    flow.active = true;
    flow.pre = preBeatsFor (t, units[0], ps, tr, 0.0);
    lastPattern = ps.pattern; lastRate = ps.rate; lastUnit = ps.unit;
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
        flow.startStep = clock.stepAtOrAfterBeat (now) - units[juce::jlimit (0, unitCount - 1, flow.next)].offStep;
        flow.nextBeat = clock.timeOf (flow.startStep + units[juce::jlimit (0, unitCount - 1, flow.next)].offStep);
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
    };

    flow.melNote = (float) (e.midi + sc.transpose);                  // vale subito: una vocale tenuta cambia nota senza ripartire
    flowStep.store ((int) std::floor (std::fmod (juce::jmax (0.0, e.beat), bar) * 4.0 + 1.0e-6) % 16);
    if (e.syl < 0 || e.syl >= unitCount) { advance(); return; }

    const auto& u = units[e.syl];
    const int anchor = u.anchor;
    const double srcPerBeat = 60.0 / juce::jmax (20.0, tr.bpm) * t->sampleRate;
    const double leadBeats = juce::jmax (0.0, here - nowBeat - latBeats);
    const double keepLate = juce::jmin ((double) (anchor - u.start), 0.060 * t->sampleRate);
    const int startAt = juce::jmax (u.start, anchor - (int) std::lround (juce::jmax (leadBeats * srcPerBeat, keepLate)));
    const double anchorBeat = nowBeat + latBeats + (double) (anchor - startAt) / srcPerBeat;

    // la sillaba deve durare quanto la sua nota (o le sue note): si allunga o si stringe la vocale
    const double gate = (double) juce::jlimit (0.25f, 1.0f, ps.gate);
    const double noteBeats = juce::jmax (0.05, e.len * gate - juce::jmax (0.0, anchorBeat - here));
    const double target = noteBeats * 60.0 / juce::jmax (20.0, tr.bpm);
    SingPlan plan; plan.from = anchor; plan.liveNote = true; plan.melody = true; plan.note = flow.note >= 0 ? flow.note : 60;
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
    startVoice (t, kFlow, flow.note, u.start, u.end, 0.0, flow.vel, pf, gateSamples, startAt, &plan);
    advance();
}

void Engine::flowTrigger (const Take* t, const PlaySettings& ps, const Transport& tr, int samplePos)
{
    if (flow.score != nullptr) { flowTriggerScore (t, ps, tr, samplePos); return; }
    const auto& u = units[flow.next];
    const double here = flow.nextBeat;                    // il passo della griglia: qui deve cadere l'appoggio
    const double nowBeat = beatAt (samplePos);            // adesso (di norma un po' prima del passo)
    const double semis = (double) (flow.note >= 0 ? flow.note - 60 : 0) + ps.pitch;
    const bool sing = singOn (ps, t);
    const double pitchRate = sing ? 1.0 : std::pow (2.0, semis / 12.0);          // in SING la nota non cambia la velocità
    const double latBeats = sing ? (double) singLatency (t) * beatsPerSample : 0.0;
    const int anchor = ps.reverse ? u.start : u.anchor;
    // con STRETCH una parola si può stringere fino a metà: conta così per "WHOLE WORDS"
    const double durBeats = (double) (u.end - anchor) / t->sampleRate / pitchRate * tr.bpm / 60.0 * (sing && ps.stretch ? 0.55 : 1.0);
    const double bar = juce::jmax (1.0, tr.barBeats);

    bool ended = false, accent = true;
    double nextBeat = here;
    int nextIdx = flow.next + 1;

    if (flow.natural)
    {
        if (nextIdx < unitCount)
            nextBeat = clock.timeOf (flow.startStep + units[nextIdx].offStep);
        else if (ps.loop)
        {
            const double boundary = std::ceil ((here + durBeats) / bar - 1.0e-6) * bar;
            flow.startStep = clock.stepAtOrAfterBeat (boundary);
            nextIdx = 0;
            nextBeat = clock.timeOf (flow.startStep + units[0].offStep);
        }
        else ended = true;
        flowStep.store (clock.idx (flow.startStep + u.offStep));
    }
    else
    {
        accent = clock.isAccent (flow.step);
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
    }

    // di quanto partirà in anticipo la parola dopo
    double preNext = 0.0;
    if (! ended)
    {
        nextBeat = juce::jmax (nextBeat, here + 1.0e-4);
        preNext = preBeatsFor (t, units[nextIdx], ps, tr, nextBeat - here);
    }

    // da dove si entra nella parola: quello che c'è prima dell'appoggio deve stare nel tempo che manca al passo.
    // Se il tempo non c'è (la prima parola, suonata dal vivo) si tengono al massimo 60 ms di attacco.
    const double leadBeats = juce::jmax (0.0, here - nowBeat - latBeats);
    const double srcPerBeat = 60.0 / juce::jmax (20.0, tr.bpm) * pitchRate * t->sampleRate;       // campioni del take per battito
    const double preSrc = (double) (anchor - u.start);
    double keepLate = juce::jmin (preSrc, 0.060 * pitchRate * t->sampleRate);
    if (! ended) keepLate = juce::jmin (keepLate, 0.25 * (nextBeat - here) * srcPerBeat);          // a ritmi fitti ancora meno
    const double keepSrc = juce::jmax (leadBeats * srcPerBeat, keepLate);
    const int startAt = juce::jmax (u.start, anchor - (int) std::lround (keepSrc));
    const double anchorBeat = nowBeat + latBeats + (double) (anchor - startAt) / srcPerBeat;      // quando suonerà davvero l'appoggio

    // durata della parola: fino all'attacco della prossima × GATE (oppure intera)
    int gateSamples = -1;
    const bool full = ps.gate >= 1.95f;
    if (! full && ! ended)
    {
        const double fromAnchor = juce::jmax (0.0, (nextBeat - (preNext - latBeats)) - anchorBeat) * (double) ps.gate;
        gateSamples = juce::jmax (32, (int) ((juce::jmax (0.0, anchorBeat - nowBeat) + fromAnchor) / beatsPerSample));
    }
    const float fl = ps.reverse ? 0.0f : juce::jlimit (0.0f, 1.0f, ps.fluid);
    const float g = flow.vel * (accent ? 1.0f : 1.0f - 0.55f * juce::jlimit (0.0f, 1.0f, ps.accent));
    if (gateSamples > 0 && fl > 0.0f && ! ended)
        gateSamples += (int) (juce::jmin (0.5 * (nextBeat - here), 0.12 * tr.bpm / 60.0) * fl / beatsPerSample);    // un filo di coda in più

    if (sing)
    {
        // SING: quanto deve durare la parola (dall'appoggio in poi) per arrivare giusta all'attacco della prossima
        SingPlan plan;
        plan.from = anchor; plan.liveNote = true; plan.note = flow.note >= 0 ? flow.note : 60;
        if (ps.stretch && ! ended)
        {
            double vSec = 0, uSec = 0;
            t->pitch->voicedUnvoiced (anchor, u.end, t->sampleRate, vSec, uSec);
            const double wordSec = vSec + uSec;
            const double gapSec = juce::jmax (0.02, (nextBeat - (preNext - latBeats)) - anchorBeat) * 60.0 / juce::jmax (20.0, tr.bpm);
            double target;
            if (flow.natural)
            {
                // il fraseggio resta quello del parlato: la parola cresce o cala quanto lo spazio fino alla successiva
                const auto& nx = units[nextIdx];
                const double natGap = nextIdx == flow.next + 1 && nx.start > anchor ? (double) (nx.start - anchor) / t->sampleRate : wordSec;
                target = wordSec * gapSec / juce::jmax (0.02, natGap);
            }
            else target = gapSec * (double) juce::jlimit (0.25f, 1.0f, ps.gate);          // metriche fisse: la parola riempie il suo passo
            if (wordSec > 0.02)
            {
                if (target >= wordSec) plan.sv = vSec > 0.03 ? (float) juce::jmin (3.0, (target - uSec) / vSec) : 1.0f;
                else if (vSec > 0.03 && target - uSec >= 0.5 * vSec) plan.sv = (float) ((target - uSec) / vSec);
                else plan.sv = plan.su = (float) juce::jmax (0.45, target / wordSec);
            }
        }
        if (ps.gate < 1.45f) releaseVoices (kFlow, -1, 6.0f + 165.0f * fl * fl);
        auto pf = ps;
        pf.attackMs = juce::jmax (ps.attackMs, 1.5f + 9.0f * fl);
        startVoice (t, kFlow, flow.note, u.start, u.end, semis, g, pf, gateSamples, startAt, &plan);
        if (ended) { flow.active = false; flow.pre = 0.0; }
        else       { flow.next = nextIdx; flow.nextBeat = nextBeat; flow.pre = preNext; }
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
                    if (ended) { flow.active = false; flow.pre = 0.0; }
                    else       { flow.next = nextIdx; flow.nextBeat = nextBeat; flow.pre = preNext; }
                    return;
                }
    }

    // FLUID, 2: la parola prima non si taglia di colpo, sfuma sotto la nuova (fino a 170 ms); attacco più morbido
    if (ps.gate < 1.45f) releaseVoices (kFlow, -1, 6.0f + 165.0f * fl * fl);
    auto pf = ps;
    pf.attackMs = juce::jmax (ps.attackMs, 1.5f + 9.0f * fl);
    startVoice (t, kFlow, flow.note, u.start, playEnd, semis, g, pf, gateSamples, startAt);

    if (ended) { flow.active = false; flow.pre = 0.0; }
    else       { flow.next = nextIdx; flow.nextBeat = nextBeat; flow.pre = preNext; }
}

//======================================================================================
void Engine::noteOn (int note, float vel, const Take* t, const PlaySettings& ps, const Transport& tr, int samplePos)
{
    if (t == nullptr || t->length() < 64) return;
    const float gain = 0.35f + 0.65f * vel;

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
            startVoice (t, kKey, note, a, b, (double) (note - 60) + ps.pitch, gain, ps, -1, -1, &plan);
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

    beatsPerSample = juce::jmax (20.0, tr.bpm) / 60.0 / sr;
    blockBeat0 = tr.playing ? tr.ppq : freeBeat;
    if (flow.active)
    {
        if (flow.score == nullptr && (ps.pattern != lastPattern || ps.rate != lastRate || ps.unit != lastUnit))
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
            const double delta = (flow.nextBeat - flow.pre - beatAt (pos)) / beatsPerSample;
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
