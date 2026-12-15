#include "Sing.h"
#include "Takes.h"
#include <map>

namespace ttm
{
//======================================================================================
float PitchMap::hzAt (int sample) const noexcept
{
    if (f0.empty()) return 0.0f;
    return f0[(size_t) juce::jlimit (0, (int) f0.size() - 1, (sample + hop / 2) / hop)];
}

int PitchMap::markIndexAt (int sample) const noexcept
{
    int lo = 0, hi = (int) marks.size() - 1;
    if (hi < 0) return -1;
    while (lo < hi)
    {
        const int mid = (lo + hi + 1) / 2;
        if (marks[(size_t) mid].pos <= sample) lo = mid; else hi = mid - 1;
    }
    return lo;
}

void PitchMap::voicedUnvoiced (int from, int to, double sr, double& v, double& u) const noexcept
{
    v = 0.0; u = 0.0;
    if (to <= from || f0.empty()) { u = juce::jmax (0, to - from) / sr; return; }
    const int fa = (from + hop / 2) / hop, fb = (to - 1 + hop / 2) / hop;
    double tail = 0.0;                                   // silenzio non ancora seguito da un suono
    for (int f = fa; f <= fb; ++f)
    {
        const int a = juce::jmax (from, f * hop - hop / 2), b = juce::jmin (to, f * hop + hop / 2);
        if (b <= a) continue;
        // l'istante a cavallo della fine appartiene per metà a quello che viene dopo: vale quello prima
        const int fs = juce::jlimit (juce::jmin ((from + hop - 1) / hop, (to - 1) / hop), juce::jmax ((from + hop - 1) / hop, (to - 1) / hop), f);
        const bool voiced = fs < (int) f0.size() && f0[(size_t) fs] > 0.0f;
        const bool silent = ! voiced && fs < (int) quiet.size() && quiet[(size_t) fs] != 0;
        const double d = (double) (b - a) / sr;
        if (silent) { tail += d; continue; }
        u += tail; tail = 0.0;                            // un silenzio in mezzo alla parola (una t, una k) fa parte della parola
        (voiced ? v : u) += d;
    }
}

void PitchMap::stretchPlan (int from, int to, double length, float& amount, float& uniform) const noexcept
{
    amount = 0.0f; uniform = 0.0f;
    if (std::abs (length - 1.0) < 0.004 || to <= from || marks.empty()) return;
    const int last = (int) marks.size() - 1;
    double D = 0.0, DE = 0.0;                             // campioni in tutto, e campioni "elastici"
    for (int k = juce::jmax (0, markIndexAt (from)); k <= last && marks[(size_t) k].pos < to; ++k)
    {
        const auto& m = marks[(size_t) k];
        const int a = juce::jmax (from, m.pos), b = juce::jmin (to, k < last ? marks[(size_t) (k + 1)].pos : m.pos + (int) m.period);
        if (b <= a) continue;
        D += (double) (b - a);
        DE += (double) (b - a) * (double) m.e * (1.0 / 255.0);
    }
    if (D <= 0.0) return;
    const double want = (length - 1.0) * D;               // campioni da aggiungere (o da togliere)
    const double cap = length > 1.0 ? 7.0 : -0.65;        // un punto del tutto elastico: al più 8 volte più lungo, o al 35%
    if (DE > 1.0e-6 && std::abs (want / DE) <= std::abs (cap)) { amount = (float) (want / DE); return; }
    if (D - DE > 1.0e-6)
    {
        // i punti elastici non bastano: cedono anche gli altri, solo quanto serve
        const double u = (want / cap - DE) / (D - DE);
        if (u <= 1.0) { amount = (float) cap; uniform = (float) juce::jlimit (0.0, 1.0, u); return; }
    }
    amount = (float) juce::jlimit (-0.8, 15.0, length - 1.0); uniform = 1.0f;       // tutto alla stessa velocità
}

/** Dice che cosa c'è in ogni punto del take (voce, soffio, silenzio, colpo) e quanto quel punto è elastico. */
static void classifyMarks (PitchMap& pm, const float* x, int n, double sr)
{
    auto& M = pm.marks;
    const int count = (int) M.size();
    if (count == 0 || n < 64) return;

    // il profilo del suono: valore efficace su finestre di 2.7 ms, una ogni 1.3 ms
    const int hopE = juce::jmax (16, (int) std::lround (sr * 0.00133)), winE = 2 * hopE;
    const int ne = n / hopE + 1;
    std::vector<float> env ((size_t) ne, 0.0f);
    float peak = 0.0f;
    for (int j = 0; j < ne; ++j)
    {
        const int a = j * hopE, b = juce::jmin (n, a + winE);
        double e = 0;
        for (int i = a; i < b; ++i) e += (double) x[i] * x[i];
        env[(size_t) j] = b > a ? (float) std::sqrt (e / (double) (b - a)) : 0.0f;
        peak = juce::jmax (peak, env[(size_t) j]);
    }
    const float floorLevel = juce::jmax (1.0e-6f, peak * 0.004f);              // 48 dB sotto il punto più forte
    auto maxIn = [&] (int a, int b)
    {
        float m = 0.0f;
        for (int j = juce::jmax (0, a) / hopE; j <= juce::jmin (ne - 1, juce::jmax (0, b - 1) / hopE); ++j) m = juce::jmax (m, env[(size_t) j]);
        return m;
    };
    auto meanIn = [&] (int a, int b)
    {
        if (b <= 0) return 0.0f;
        double sum = 0; int c = 0;
        for (int j = juce::jmax (0, a) / hopE; j <= juce::jmin (ne - 1, juce::jmax (0, b - 1) / hopE); ++j) { sum += env[(size_t) j]; ++c; }
        return c > 0 ? (float) (sum / c) : 0.0f;
    };
    auto quietAt = [&] (int pos)
    {
        const int f = (pos + pm.hop / 2) / pm.hop;
        return f >= 0 && f < (int) pm.quiet.size() && pm.quiet[(size_t) f] != 0;
    };

    // 1) le classi di base
    for (auto& m : M)
    {
        m.cls = m.voiced ? clsVoiced : (quietAt (m.pos) ? clsQuiet : clsNoise);
        m.e = (unsigned char) (m.voiced ? 255 : (m.cls == clsQuiet ? 77 : 102));
    }

    // 2) i colpi nei tratti senza voce: il suono sale di scatto (oltre il triplo di quello dei 25 ms prima).
    //    Restano com'erano il punto prima, quello del colpo e i due dopo: una ventina di millisecondi.
    const int pre0 = (int) (0.030 * sr), pre1 = (int) (0.005 * sr);
    for (int k = 0; k < count; ++k)
    {
        if (M[(size_t) k].voiced) continue;
        const int p = M[(size_t) k].pos, q = k + 1 < count ? M[(size_t) (k + 1)].pos : p + (int) M[(size_t) k].period;
        const float cur = maxIn (p, q);
        if (cur < 4.0f * floorLevel) continue;
        const float before = juce::jmax (floorLevel, meanIn (p - pre0, p - pre1));
        if (cur > 3.2f * before)
            for (int j = k - 1; j <= k + 2; ++j)
                if (j >= 0 && j < count && ! M[(size_t) j].voiced) { M[(size_t) j].cls = clsHit; M[(size_t) j].e = 0; }
    }

    // 3) la voce: ferma, o in movimento da un suono all'altro? Ogni periodo si confronta con quello dopo, sotto i
    //    2.5 kHz (conta la forma della bocca, non il soffio che c'è sopra). Uguali = vocale ferma.
    std::vector<float> lp ((size_t) n);
    {
        const double a = 1.0 - std::exp (-juce::MathConstants<double>::twoPi * 2500.0 / sr);
        double y1 = 0, y2 = 0;
        for (int i = 0; i < n; ++i) { y1 += a * ((double) x[i] - y1); y2 += a * (y1 - y2); lp[(size_t) i] = (float) y2; }
    }
    std::vector<float> sim ((size_t) count, 1.0f);
    for (int k = 0; k + 1 < count; ++k)
    {
        if (! (M[(size_t) k].voiced && M[(size_t) (k + 1)].voiced)) continue;
        const int P = M[(size_t) (k + 1)].pos - M[(size_t) k].pos;
        if (P < 8 || P > (int) (sr / 40.0)) continue;
        const int a = M[(size_t) k].pos - P / 2, b = M[(size_t) (k + 1)].pos - P / 2;
        if (a < 0 || b + P > n) continue;
        double ab = 0, aa = 0, bb = 0;
        for (int i = 0; i < P; ++i) { const double u = lp[(size_t) (a + i)], w = lp[(size_t) (b + i)]; ab += u * w; aa += u * u; bb += w * w; }
        float sv = (aa > 1.0e-12 && bb > 1.0e-12) ? (float) (ab / std::sqrt (aa * bb)) : 0.0f;
        const double lev = aa > 1.0e-12 ? std::sqrt (bb / aa) : 1.0;
        if (lev > 1.4 || lev < 0.71) sv = juce::jmin (sv, 0.84f);              // cambia molto di forza: sta attaccando o chiudendo
        sim[(size_t) k] = sv;
    }
    std::vector<unsigned char> el ((size_t) count, 0);
    for (int k = 0; k < count; ++k)
    {
        if (! M[(size_t) k].voiced) continue;
        const float sv = juce::jmin (sim[(size_t) k], k > 0 && M[(size_t) (k - 1)].voiced ? sim[(size_t) (k - 1)] : 1.0f);
        el[(size_t) k] = (unsigned char) (sv >= 0.93f ? 255 : (sv <= 0.80f ? 90 : 90 + (int) std::lround ((sv - 0.80f) / 0.13f * 165.0f)));
    }
    for (int k = 0; k < count;)
    {
        if (! M[(size_t) k].voiced) { ++k; continue; }
        int b = k; while (b + 1 < count && M[(size_t) (b + 1)].voiced) ++b;        // un tratto con voce: da k a b
        // un punto isolato non fa storia: vale quello di mezzo fra lui e i due vicini
        for (int j = k; j <= b; ++j)
        {
            const unsigned char p = el[(size_t) juce::jmax (k, j - 1)], c = el[(size_t) j], q = el[(size_t) juce::jmin (b, j + 1)];
            M[(size_t) j].e = juce::jmax (juce::jmin (p, c), juce::jmin (juce::jmax (p, c), q));
        }
        const int len = b - k + 1;
        // l'attacco dopo un silenzio o un colpo resta com'è (due periodi); gli altri bordi si muovono poco
        const bool fromNothing = k == 0 || M[(size_t) (k - 1)].cls == clsQuiet || M[(size_t) (k - 1)].cls == clsHit;
        for (int j = 0; j < juce::jmin (2, len / 3); ++j)
        {
            auto& m = M[(size_t) (k + j)];
            if (fromNothing) { m.cls = clsHit; m.e = 0; } else m.e = juce::jmin (m.e, (unsigned char) 128);
            auto& z = M[(size_t) (b - j)];
            z.e = juce::jmin (z.e, (unsigned char) 128);
        }
        k = b + 1;
    }
}

//======================================================================================
// L'ALTEZZA DELLA VOCE
// Metodo YIN (differenza fra il segnale e se stesso spostato) su una copia a 8 kHz, con più candidati per
// istante e un percorso ottimo fra i candidati (così un salto d'ottava isolato non passa). Poi i segni dei
// periodi, uno per ogni picco della forma d'onda.
//======================================================================================
PitchMap::Ptr analysePitch (const juce::AudioBuffer<float>& mono, double sr, double minHz, double maxHz)
{
    PitchMap::Ptr pm = new PitchMap();
    const int n = mono.getNumSamples();
    pm->hop = juce::jmax (64, (int) std::lround (sr * 0.010));
    const int unvStep = juce::jmax (48, (int) std::lround (sr * 0.00533));
    pm->maxPeriod = unvStep;
    auto fillUnvoiced = [&] (int from, int to)
    {
        for (int p = from; p < to; p += unvStep) pm->marks.push_back ({ p, (float) unvStep, false });
    };
    if (n < pm->hop * 8) { fillUnvoiced (0, n); return pm; }
    const float* x = mono.getReadPointer (0);

    // 1) passa-basso a 1.2 kHz e discesa a circa 8 kHz
    // la copia ridotta tiene 16 punti per il periodo più corto cercato (8 kHz per il parlato, 16 kHz per il canto acuto)
    const int dec = juce::jmax (1, (int) std::floor (sr / (16.0 * maxHz)));
    const double lpHz = juce::jmin (0.45 * sr / dec, juce::jmax (1200.0, 2.4 * maxHz));
    const double dsr = sr / dec;
    const int M = 4 * dec;                               // metà del filtro
    std::vector<float> h ((size_t) (2 * M + 1));
    {
        const double fc = lpHz / sr; double sum = 0;
        for (int k = -M; k <= M; ++k)
        {
            const double s = k == 0 ? 2.0 * fc : std::sin (juce::MathConstants<double>::twoPi * fc * k) / (juce::MathConstants<double>::pi * k);
            const double w = 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * k / (M + 1));
            h[(size_t) (k + M)] = (float) (s * w); sum += s * w;
        }
        for (auto& v : h) v = (float) (v / sum);
    }
    const int W = (int) std::lround (0.040 * dsr);
    const int tmin = juce::jmax (4, (int) std::floor (dsr / maxHz)), tmax = (int) std::ceil (dsr / minHz);
    const int pad = W + tmax + 8;
    const int nd = n / dec + 1;
    std::vector<float> y ((size_t) (nd + 2 * pad), 0.0f);
    for (int i = 0; i < nd; ++i)
    {
        const int c = i * dec;
        double s = 0;
        const int k0 = juce::jmax (-M, -c), k1 = juce::jmin (M, n - 1 - c);
        for (int k = k0; k <= k1; ++k) s += (double) h[(size_t) (k + M)] * x[c + k];
        y[(size_t) (i + pad)] = (float) s;
    }

    // 2) candidati per ogni istante
    const int fhop = pm->hop / dec;
    const int frames = n / pm->hop + 1;
    struct Cand { float tau = 0, cost = 0; };
    enum { maxCand = 5 };
    std::vector<Cand> cands ((size_t) (frames * maxCand));
    std::vector<int> ncand ((size_t) frames, 0);
    std::vector<float> rms ((size_t) frames, 0.0f);
    std::vector<double> d ((size_t) (tmax + 2)), dn ((size_t) (tmax + 2));
    float peakRms = 0.0f;
    for (int f = 0; f < frames; ++f)
    {
        const int c = f * fhop + pad;
        double e = 0;
        for (int j = 0; j < W; ++j) { const float v = y[(size_t) (c - W / 2 + j)]; e += (double) v * v; }
        rms[(size_t) f] = (float) std::sqrt (e / W);
        peakRms = juce::jmax (peakRms, rms[(size_t) f]);

        d[0] = 0; dn[0] = 1;
        double run = 0;
        for (int tau = 1; tau <= tmax; ++tau)
        {
            // la finestra è centrata sull'istante per ogni spostamento: così il valore è di "adesso", non di 5 ms prima
            const float* s = y.data() + c - (W + tau) / 2;
            double acc = 0;
            for (int j = 0; j < W; ++j) { const double df = (double) s[j] - (double) s[j + tau]; acc += df * df; }
            d[(size_t) tau] = acc; run += acc;
            dn[(size_t) tau] = run > 1.0e-12 ? acc * tau / run : 1.0;
        }
        int k = 0;
        for (int tau = juce::jmax (2, tmin); tau < tmax; ++tau)
        {
            const double v = dn[(size_t) tau];
            if (v < 0.80 && v <= dn[(size_t) (tau - 1)] && v < dn[(size_t) (tau + 1)])
            {
                // interpolazione parabolica del minimo
                const double a = dn[(size_t) (tau - 1)], b = v, cc = dn[(size_t) (tau + 1)];
                const double den = a - 2.0 * b + cc;
                const double off = std::abs (den) > 1.0e-12 ? 0.5 * (a - cc) / den : 0.0;
                Cand cd; cd.tau = (float) (tau + juce::jlimit (-0.5, 0.5, off)); cd.cost = (float) juce::jmax (0.0, b - 0.25 * den * off * off);
                auto* row = &cands[(size_t) (f * maxCand)];
                if (k < maxCand) row[k++] = cd;
                else
                {
                    int worst = 0; for (int q = 1; q < maxCand; ++q) if (row[q].cost > row[worst].cost) worst = q;
                    if (cd.cost < row[worst].cost) row[worst] = cd;
                }
            }
        }
        ncand[(size_t) f] = k;
    }

    // 3) il percorso migliore: stato 0 = senza voce, poi i candidati
    const float gate = juce::jmax (peakRms * 0.025f, 1.0e-5f);
    const float costUnv = 0.50f, costSwitch = 0.10f;
    const float octaveBias = maxHz > 600.0 ? 0.11f : 0.035f;       // nel canto (note tenute, acute) il rischio è l'ottava sotto
    const int S = maxCand + 1;
    std::vector<float> best ((size_t) (frames * S), 1.0e9f);
    std::vector<signed char> back ((size_t) (frames * S), 0);
    auto local = [&] (int f, int st) -> float
    {
        if (st == 0) return rms[(size_t) f] < gate ? 0.0f : costUnv;
        if (st - 1 >= ncand[(size_t) f] || rms[(size_t) f] < gate) return 1.0e9f;
        // a parità, meglio il periodo più corto: l'errore tipico è scambiare due periodi per uno (un'ottava sotto)
        const auto& cd = cands[(size_t) (f * maxCand + st - 1)];
        // sotto una certa soglia due candidati sono "buoni uguale" (il periodo e il suo doppio lo sono sempre): decide il più corto
        return juce::jmax (0.10f, cd.cost) + octaveBias * std::log2 (cd.tau / (float) tmin);
    };
    for (int st = 0; st < S; ++st) best[(size_t) st] = local (0, st);
    for (int f = 1; f < frames; ++f)
        for (int st = 0; st < S; ++st)
        {
            const float lc = local (f, st);
            if (lc >= 1.0e8f) continue;
            float bv = 1.0e9f; int bp = 0;
            for (int pv = 0; pv < S; ++pv)
            {
                const float prev = best[(size_t) ((f - 1) * S + pv)];
                if (prev >= 1.0e8f) continue;
                float tr;
                if (st == 0 && pv == 0) tr = 0.0f;
                else if (st == 0 || pv == 0) tr = costSwitch;
                else
                {
                    const float r = std::abs (std::log2 (cands[(size_t) (f * maxCand + st - 1)].tau / cands[(size_t) ((f - 1) * maxCand + pv - 1)].tau));
                    tr = juce::jmin (1.5f, 1.4f * r);
                }
                if (prev + tr < bv) { bv = prev + tr; bp = pv; }
            }
            best[(size_t) (f * S + st)] = bv + lc;
            back[(size_t) (f * S + st)] = (signed char) bp;
        }
    pm->f0.assign ((size_t) frames, 0.0f);
    {
        // dove c'è silenzio (sotto il 3% del picco del take): serve a non contare come "parola" la pausa che la segue
        std::vector<float> pk ((size_t) frames, 0.0f);
        float top = 0.0f;
        for (int f = 0; f < frames; ++f)
        {
            const int a = juce::jmax (0, f * pm->hop - pm->hop / 2), b = juce::jmin (n, f * pm->hop + pm->hop / 2);
            float m = 0.0f;
            for (int i = a; i < b; ++i) m = juce::jmax (m, std::abs (x[i]));
            pk[(size_t) f] = m; top = juce::jmax (top, m);
        }
        pm->quiet.assign ((size_t) frames, 0);
        for (int f = 0; f < frames; ++f) pm->quiet[(size_t) f] = pk[(size_t) f] < 0.03f * top ? 1 : 0;
    }
    {
        int st = 0; float bv = 1.0e9f;
        for (int q = 0; q < S; ++q) if (best[(size_t) ((frames - 1) * S + q)] < bv) { bv = best[(size_t) ((frames - 1) * S + q)]; st = q; }
        for (int f = frames - 1; f >= 0; --f)
        {
            if (st > 0) pm->f0[(size_t) f] = (float) (dsr / cands[(size_t) (f * maxCand + st - 1)].tau);
            st = back[(size_t) (f * S + st)];
        }
    }

    // 4) pulizia: via i tratti con voce più corti di 30 ms; si chiudono i buchi di 1-2 istanti
    auto& f0 = pm->f0;
    for (int f = 0; f < frames;)
    {
        if (f0[(size_t) f] <= 0.0f) { ++f; continue; }
        int e = f; while (e < frames && f0[(size_t) e] > 0.0f) ++e;
        if (e - f < 3) for (int q = f; q < e; ++q) f0[(size_t) q] = 0.0f;
        f = e;
    }
    for (int f = 1; f < frames - 1; ++f)
    {
        if (f0[(size_t) f] > 0.0f || f0[(size_t) (f - 1)] <= 0.0f) continue;
        int e = f; while (e < frames && f0[(size_t) e] <= 0.0f) ++e;
        if (e < frames && e - f <= 2)
        {
            const float a = f0[(size_t) (f - 1)], b = f0[(size_t) e];
            if (std::abs (std::log2 (b / a)) < 0.26f)
                for (int q = f; q < e; ++q) f0[(size_t) q] = a + (b - a) * (float) (q - f + 1) / (float) (e - f + 1);
        }
        f = e;
    }

    // 5) i segni dei periodi, sui picchi del segnale filtrato (sotto i 700 Hz)
    std::vector<float> lp ((size_t) n);
    {
        const double a = 1.0 - std::exp (-juce::MathConstants<double>::twoPi * 700.0 / sr);
        double y1 = 0, y2 = 0;
        for (int i = 0; i < n; ++i) { y1 += a * ((double) x[i] - y1); y2 += a * (y1 - y2); lp[(size_t) i] = (float) y2; }
    }
    auto periodAt = [&] (int pos) -> double
    {
        const double fpos = (double) pos / pm->hop;
        const int i0 = juce::jlimit (0, frames - 1, (int) fpos), i1 = juce::jmin (frames - 1, i0 + 1);
        const float a = f0[(size_t) i0], b = f0[(size_t) i1];
        const double fr = fpos - i0;
        const double hz = (a > 0.0f && b > 0.0f) ? a + (b - a) * fr : (a > 0.0f && (b <= 0.0f || fr < 0.5) ? a : (b > 0.0f ? b : a));
        return hz > 0.0 ? sr / hz : 0.0;
    };
    std::vector<float> med, periods;
    int cursor = 0;
    double voicedSamples = 0;
    for (int f = 0; f < frames;)
    {
        if (f0[(size_t) f] <= 0.0f) { ++f; continue; }
        int e = f; while (e < frames && f0[(size_t) e] > 0.0f) ++e;
        const int sa = juce::jmax (0, f * pm->hop - pm->hop / 2), sb = juce::jmin (n - 1, (e - 1) * pm->hop + pm->hop / 2);
        for (int q = f; q < e; ++q) med.push_back (scale::midiOf (f0[(size_t) q]));
        voicedSamples += sb - sa;

        float mx = 0, mn = 0;
        for (int i = sa; i <= sb; ++i) { mx = juce::jmax (mx, lp[(size_t) i]); mn = juce::jmin (mn, lp[(size_t) i]); }
        const float pol = mx >= -mn ? 1.0f : -1.0f;
        auto peakIn = [&] (int a, int b)
        {
            a = juce::jmax (sa, a); b = juce::jmin (sb, b);
            int bi = juce::jlimit (sa, sb, (a + b) / 2);
            for (int i = a; i <= b; ++i) if (pol * lp[(size_t) i] > pol * lp[(size_t) bi]) bi = i;
            return bi;
        };
        const int mid = (sa + sb) / 2;
        const double tm = juce::jmax (8.0, periodAt (mid));
        const int c = peakIn (mid - (int) (0.6 * tm), mid + (int) (0.6 * tm));
        std::vector<PitchMark> run;
        run.push_back ({ c, (float) juce::jmax (8.0, periodAt (c)), true });
        for (int p = c;;)
        {
            const double t = juce::jmax (8.0, periodAt (p));
            const int q = p + (int) std::lround (t);
            if (q > sb) break;
            const int r = juce::jmax (p + (int) (0.5 * t), peakIn (q - (int) (0.18 * t), q + (int) (0.18 * t)));
            run.push_back ({ r, (float) juce::jmax (8.0, periodAt (r)), true });
            p = r;
        }
        for (int p = c;;)
        {
            const double t = juce::jmax (8.0, periodAt (p));
            const int q = p - (int) std::lround (t);
            if (q < sa) break;
            const int r = juce::jmin (p - (int) (0.5 * t), peakIn (q - (int) (0.18 * t), q + (int) (0.18 * t)));
            run.insert (run.begin(), { r, (float) juce::jmax (8.0, periodAt (r)), true });
            p = r;
        }
        fillUnvoiced (cursor, run.front().pos - (int) (0.75f * run.front().period));
        for (auto& m : run) { pm->marks.push_back (m); periods.push_back (m.period); }
        cursor = run.back().pos + (int) (0.75f * run.back().period);
        f = e;
    }
    fillUnvoiced (cursor, n);
    if (pm->marks.empty()) fillUnvoiced (0, n);
    if (! periods.empty())
    {
        // il periodo più lungo "vero": il 97° percentile (un errore isolato non deve allungare il ritardo di tutta la voce)
        const auto k = (long) ((double) (periods.size() - 1) * 0.97);
        std::nth_element (periods.begin(), periods.begin() + k, periods.end());
        pm->maxPeriod = (int) std::ceil (periods[(size_t) k] * 1.08f);
    }
    pm->maxPeriod = juce::jlimit (unvStep, (int) (sr / minHz), pm->maxPeriod);
    pm->voicedSeconds = voicedSamples / sr;
    if (! med.empty())
    {
        std::nth_element (med.begin(), med.begin() + (long) (med.size() / 2), med.end());
        pm->medianMidi = med[med.size() / 2];
    }
    classifyMarks (*pm, x, n, sr);
    return pm;
}

//======================================================================================
// LE SILLABE
// Dentro ogni parola: i nuclei (le vocali) sono i picchi dell'energia sotto i 900 Hz; il confine fra due
// sillabe è dove finisce la vocale di prima (le consonanti vanno con la sillaba che segue).
//======================================================================================
void buildSyllables (PitchMap& pm, const Take& t)
{
    const double sr = t.sampleRate;
    const int n = t.length();
    std::vector<Syllable> out;
    if (n < 64) { pm.syllCount.store (0); return; }
    const auto pr = makeProfile (t.audio, sr);
    const int hopS = juce::jmax (1, (int) std::lround (pr.hop * sr));
    const int nf = (int) pr.lo.size();
    std::vector<float> env ((size_t) nf, 0.0f);
    for (int i = 0; i < nf; ++i)
    {
        float s = 0; int c = 0;
        for (int k = -2; k <= 2; ++k) if (i + k >= 0 && i + k < nf) { s += pr.lo[(size_t) (i + k)]; ++c; }
        env[(size_t) i] = c > 0 ? s / (float) c : 0.0f;
    }
    auto voicedNear = [&] (int frame)
    {
        for (int k = -3; k <= 3; ++k) if (pm.hzAt ((frame + k) * hopS) > 0.0f) return true;
        return false;
    };
    auto noteOf = [&] (int from, int to)
    {
        std::vector<float> v;
        for (int f = (from + pm.hop / 2) / pm.hop; f * pm.hop < to + pm.hop / 2 && f < (int) pm.f0.size(); ++f)
            if (pm.f0[(size_t) f] > 0.0f) v.push_back (scale::midiOf (pm.f0[(size_t) f]));
        if (v.empty()) return 0.0f;
        std::nth_element (v.begin(), v.begin() + (long) (v.size() / 2), v.end());
        return v[v.size() / 2];
    };

    std::vector<Word> words = t.words;
    if (words.empty()) { Word w; w.start = 0; w.end = n; w.anchor = 0; w.sentenceEnd = true; words.push_back (w); }
    const int minGap = juce::jmax (2, (int) std::lround (0.075 / pr.hop));

    for (int wi = 0; wi < (int) words.size(); ++wi)
    {
        const auto& w = words[(size_t) wi];
        const int a = juce::jlimit (0, juce::jmax (0, nf - 1), w.start / hopS), b = juce::jlimit (a, nf, (w.end + hopS - 1) / hopS);
        float peak = 0; for (int i = a; i < b; ++i) peak = juce::jmax (peak, env[(size_t) i]);
        int kmax = w.text.isEmpty() || w.text.startsWithChar ('(') ? 64 : maxSyllablesOfWord (w.text);

        struct Nuc { int f; float v; };
        std::vector<Nuc> nuc;
        if (peak > 0.0f && b - a >= 4)
            for (int i = a + 1; i < b - 1; ++i)
            {
                const float v = env[(size_t) i];
                if (v < 0.12f * peak || v < env[(size_t) (i - 1)] || v <= env[(size_t) (i + 1)] || ! voicedNear (i)) continue;
                if (! nuc.empty())
                {
                    auto& last = nuc.back();
                    float valley = v; for (int q = last.f; q <= i; ++q) valley = juce::jmin (valley, env[(size_t) q]);
                    if (i - last.f < minGap || valley > 0.72f * juce::jmin (last.v, v)) { if (v > last.v) last = { i, v }; continue; }
                }
                nuc.push_back ({ i, v });
            }
        auto valleyBetween = [&] (int f0i, int f1i, int& at)
        {
            float vv = env[(size_t) f0i]; at = f0i;
            for (int q = f0i; q <= f1i; ++q) if (env[(size_t) q] < vv) { vv = env[(size_t) q]; at = q; }
            return vv;
        };
        while ((int) nuc.size() > juce::jmax (1, kmax))
        {
            // via il nucleo meno staccato dai vicini
            int worst = 0; float wp = 1.0e9f;
            for (int k = 0; k < (int) nuc.size(); ++k)
            {
                int at; float hi = 0;
                if (k > 0) hi = juce::jmax (hi, valleyBetween (nuc[(size_t) (k - 1)].f, nuc[(size_t) k].f, at));
                if (k + 1 < (int) nuc.size()) hi = juce::jmax (hi, valleyBetween (nuc[(size_t) k].f, nuc[(size_t) (k + 1)].f, at));
                const float prom = nuc[(size_t) k].v / juce::jmax (1.0e-9f, hi);
                if (prom < wp) { wp = prom; worst = k; }
            }
            nuc.erase (nuc.begin() + worst);
        }

        const int count = juce::jmax (1, (int) nuc.size());
        int prevStart = w.start;
        for (int k = 0; k < count; ++k)
        {
            Syllable s; s.word = wi; s.wordStart = k == 0;
            s.start = prevStart;
            s.anchor = k == 0 ? juce::jlimit (w.start, juce::jmax (w.start, w.end - 1), w.anchor) : s.start;
            s.end = w.end;
            if (k + 1 < count)
            {
                int vAt; const float vv = valleyBetween (nuc[(size_t) k].f, nuc[(size_t) (k + 1)].f, vAt);
                int bf = vAt;                                           // dove finisce la vocale di questa sillaba
                for (int q = nuc[(size_t) k].f; q <= vAt; ++q) if (env[(size_t) q] <= vv * 1.41f) { bf = q; break; }
                s.end = juce::jlimit (s.start + hopS, w.end - hopS, bf * hopS);
            }
            if (k > 0)
            {
                // l'appoggio: dove l'energia della vocale risale
                const int pf = nuc[(size_t) k].f;
                int af = s.start / hopS;
                for (int q = af; q <= pf; ++q) if (env[(size_t) q] >= 0.45f * nuc[(size_t) k].v) { af = q; break; }
                s.anchor = juce::jlimit (s.start, juce::jmax (s.start, s.end - 1), af * hopS);
            }
            s.midi = noteOf (s.anchor, s.end);
            s.sentenceEnd = (k == count - 1) && w.sentenceEnd;
            prevStart = s.end;
            if (s.end > s.start) out.push_back (s);
        }
    }

    if (pm.sylls.capacity() == 0) pm.sylls.reserve ((size_t) juce::jmax (64, (int) out.size() * 2 + 32));
    const int m = juce::jmin ((int) out.size(), (int) pm.sylls.capacity());
    pm.sylls.resize ((size_t) m);                        // dentro la memoria già riservata: nessuna riallocazione
    for (int i = 0; i < m; ++i) pm.sylls[(size_t) i] = out[(size_t) i];
    pm.syllCount.store (m);
}

void ensureSing (Take& t)
{
    if (t.length() < 64) return;
    if (t.pitch == nullptr) t.pitch = analysePitch (t.audio, t.sampleRate);
    if (t.pitch->syllCount.load() == 0) buildSyllables (*t.pitch, t);
}

//======================================================================================
namespace scale
{
    static const int masks[] = {
        0xFFF,                                                              // PLAYED KEY (non usata per agganciare)
        (1<<0)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8)|(1<<10),                  // MINOR
        (1<<0)|(1<<2)|(1<<4)|(1<<5)|(1<<7)|(1<<9)|(1<<11),                  // MAJOR
        (1<<0)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<9)|(1<<10),                  // DORIAN
        (1<<0)|(1<<1)|(1<<3)|(1<<5)|(1<<7)|(1<<8)|(1<<10),                  // PHRYGIAN
        (1<<0)|(1<<2)|(1<<4)|(1<<5)|(1<<7)|(1<<9)|(1<<10),                  // MIXOLYDIAN
        (1<<0)|(1<<3)|(1<<5)|(1<<7)|(1<<10),                                // MINOR PENTA
        (1<<0)|(1<<2)|(1<<4)|(1<<7)|(1<<9),                                 // MAJOR PENTA
        (1<<0)|(1<<3)|(1<<5)|(1<<6)|(1<<7)|(1<<10),                         // BLUES
        (1<<0)|(1<<2)|(1<<3)|(1<<5)|(1<<7)|(1<<8)|(1<<11),                  // HARMONIC MINOR
        (1<<0)|(1<<7),                                                      // ROOT + FIFTH
        (1<<0),                                                             // ROOT ONLY
        0xFFF                                                               // CHROMATIC
    };
    juce::StringArray names()
    {
        return { "PLAYED KEY", "MINOR", "MAJOR", "DORIAN", "PHRYGIAN", "MIXOLYDIAN", "MINOR PENTA", "MAJOR PENTA",
                 "BLUES", "HARMONIC MINOR", "ROOT + FIFTH", "ROOT ONLY", "CHROMATIC" };
    }
    juce::StringArray keyNames() { return { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; }

    float snap (float midi, int key, int scaleIndex) noexcept
    {
        const int mask = masks[juce::jlimit (1, (int) (sizeof (masks) / sizeof (masks[0])) - 1, scaleIndex)];
        const int base = (int) std::floor (midi + 0.5f);
        int bestNote = base; float bd = 1.0e9f;
        for (int k = -7; k <= 7; ++k)
        {
            const int note = base + k;
            if (((mask >> (((note - key) % 12 + 12) % 12)) & 1) == 0) continue;
            const float dd = std::abs ((float) note - midi);
            if (dd < bd - 1.0e-4f) { bd = dd; bestNote = note; }
        }
        return (float) bestNote;
    }

    int size (int scaleIndex) noexcept
    {
        const int mask = masks[juce::jlimit (0, (int) (sizeof (masks) / sizeof (masks[0])) - 1, scaleIndex)];
        int c = 0;
        for (int i = 0; i < 12; ++i) c += (mask >> i) & 1;
        return c;
    }

    float shiftDegrees (float midi, int key, int scaleIndex, int degrees) noexcept
    {
        const int mask = masks[juce::jlimit (1, (int) (sizeof (masks) / sizeof (masks[0])) - 1, scaleIndex)];
        int note = (int) snap (midi, key, scaleIndex);
        const int dir = degrees >= 0 ? 1 : -1;
        int left = std::abs (degrees);
        for (int guard = 0; left > 0 && guard < 96; ++guard)
        {
            note += dir;
            if (((mask >> (((note - key) % 12 + 12) % 12)) & 1) != 0) --left;
        }
        return (float) note;
    }
}

//======================================================================================
// CONTARE LE SILLABE DI UN TESTO
//======================================================================================
static bool isKana (juce::juce_wchar c)  { return (c >= 0x3040 && c <= 0x30FF) || (c >= 0xFF66 && c <= 0xFF9F); }
static bool isHan (juce::juce_wchar c)   { return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || c == 0x3005; }
static bool isHangul (juce::juce_wchar c){ return c >= 0xAC00 && c <= 0xD7AF; }
static bool isSmallKana (juce::juce_wchar c)
{
    return c == 0x3083 || c == 0x3085 || c == 0x3087 || c == 0x30E3 || c == 0x30E5 || c == 0x30E7     // ゃゅょ ャュョ
        || c == 0x3041 || c == 0x3043 || c == 0x3045 || c == 0x3047 || c == 0x3049                    // ぁぃぅぇぉ
        || c == 0x30A1 || c == 0x30A3 || c == 0x30A5 || c == 0x30A7 || c == 0x30A9;
}
static bool isVowelAny (juce::juce_wchar c)
{
    static const juce::String v = juce::String::fromUTF8 ("aeiouyàáâãäåèéêëìíîïòóôõöùúûüýœæ");
    return v.containsChar (juce::CharacterFunctions::toLowerCase (c));
}
static bool isStrongVowel (juce::juce_wchar c)
{
    static const juce::String v = juce::String::fromUTF8 ("aeoàáâãèéêòóôõíú");
    return v.containsChar (juce::CharacterFunctions::toLowerCase (c));
}

static int englishWord (const juce::String& raw)
{
    static const std::map<juce::String, int> fixed = {
        { "people", 2 }, { "every", 2 }, { "everything", 3 }, { "everybody", 4 }, { "everyone", 3 }, { "rhythm", 2 }, { "quiet", 2 },
        { "science", 2 }, { "fire", 1 }, { "hour", 1 }, { "our", 1 }, { "real", 1 }, { "prayer", 1 }, { "flower", 2 }, { "power", 2 },
        { "heaven", 2 }, { "evening", 2 }, { "different", 2 }, { "business", 2 }, { "beautiful", 3 }, { "area", 3 }, { "idea", 3 },
        { "create", 2 }, { "poem", 2 }, { "poet", 2 }, { "lion", 2 }, { "riot", 2 }, { "maybe", 2 }, { "naked", 2 }, { "sacred", 2 },
        { "blessed", 1 }, { "hundred", 2 }, { "something", 2 }, { "someone", 2 }, { "somebody", 3 }, { "sometimes", 2 },
        { "somewhere", 2 }, { "anyone", 3 }, { "nowhere", 2 }, { "movement", 2 }, { "basement", 2 }, { "statement", 2 },
        { "hallelujah", 4 }, { "amen", 2 }, { "million", 2 }, { "being", 2 }, { "ruin", 2 }, { "fluid", 2 }, { "really", 2 },
        { "family", 3 }, { "memory", 3 }, { "history", 3 }, { "century", 3 }, { "lonely", 2 }, { "lovely", 2 }, { "safely", 2 },
        { "surely", 2 }, { "purely", 2 }, { "whole", 1 }, { "while", 1 }, { "smile", 1 }, { "style", 1 }, { "mile", 1 }, { "rule", 1 },
        { "role", 1 }, { "soul", 1 }, { "i", 1 }, { "a", 1 }, { "o", 1 }, { "eyes", 1 }, { "eye", 1 }, { "aye", 1 }, { "yeah", 1 },
        { "choir", 2 }, { "wire", 1 }, { "tired", 1 }, { "desire", 2 }, { "higher", 2 }, { "liar", 2 }, { "dial", 2 }, { "trial", 2 },
        { "radio", 3 }, { "studio", 3 }, { "audio", 3 }, { "video", 3 }, { "stereo", 3 }, { "piano", 3 }, { "mm", 1 }, { "hmm", 1 },
        { "wagwan", 2 }, { "riddim", 2 }, { "likkle", 2 }, { "bredda", 2 }, { "nuh", 1 }, { "yuh", 1 }, { "inna", 2 }, { "pon", 1 }
    };
    juce::String w;
    const auto lower = raw.toLowerCase();
    for (auto p = lower.getCharPointer(); ! p.isEmpty(); ++p)
        if (juce::CharacterFunctions::isLetter (*p)) w << juce::String::charToString (*p);
    if (w.isEmpty()) return juce::CharacterFunctions::isDigit (raw[0]) ? raw.length() : 0;
    auto it = fixed.find (w);
    if (it != fixed.end()) return it->second;

    const int n = w.length();
    // la y è una consonante quando sta davanti a una vocale (you, beyond, saying), una vocale altrimenti (they, rhythm)
    auto V = [&w, n] (int i)
    {
        if (i < 0 || i >= n) return false;
        const auto c = w[i];
        if (c == 'y') return ! (i + 1 < n && juce::String ("aeiou").containsChar (w[i + 1]));
        return juce::String ("aeiou").containsChar (c);
    };
    int count = 0;
    for (int i = 0; i < n; ++i) if (V (i) && ! V (i - 1)) ++count;
    // gruppi che di solito sono due sillabe
    for (int i = 0; i + 1 < n; ++i)
    {
        const auto a = w[i], b = w[i + 1];
        const auto pre = i > 0 ? w[i - 1] : (juce::juce_wchar) ' ';
        if (a == 'i' && b == 'o' && ! juce::String ("tsgcx").containsChar (pre)) ++count;
        else if (a == 'i' && b == 'a' && ! juce::String ("ctg").containsChar (pre)) ++count;
        else if (a == 'u' && b == 'a' && ! juce::String ("qg").containsChar (pre)) ++count;
        else if (a == 'e' && b == 'o' && i + 2 >= n) ++count;
        else if (a == 'i' && b == 'u') ++count;
    }
    if (n > 4 && w.endsWith ("ing") && V (n - 4) && w[n - 4] != 'u') ++count;                    // being, going, saying
    if (count > 1)
    {
        if (w.endsWith ("es"))
        {
            const auto p = w[n - 3];
            const bool keep = juce::String ("sxzcg").containsChar (p) || w.endsWith ("ches") || w.endsWith ("shes");
            if (! keep && ! V (n - 3)) --count;
        }
        else if (w.endsWith ("ed"))
        {
            const auto p = w[n - 3];
            if (p != 't' && p != 'd' && ! V (n - 3)) --count;
        }
        else if (w.endsWith ("e"))
        {
            const bool le = w[n - 2] == 'l' && n >= 3 && ! V (n - 3);                               // table, little
            if (! le && ! V (n - 2)) --count;
        }
    }
    return juce::jmax (1, count);
}

static int romanceWord (const juce::String& raw, bool french, bool portuguese)
{
    const auto w = raw.toLowerCase();
    const int n = w.length();
    int count = 0;
    for (int i = 0; i < n;)
    {
        if (! isVowelAny (w[i])) { ++i; continue; }
        int j = i; int strong = 0;
        while (j < n && isVowelAny (w[j]))
        {
            const bool nasalPair = portuguese && j > i && (w[j - 1] == 0x00E3 || w[j - 1] == 0x00F5);   // ão, õe: una sillaba
            if (isStrongVowel (w[j]) && ! nasalPair) ++strong;
            ++j;
        }
        // "qu" e "gu" davanti a vocale: la u non conta
        if (french)
        {
            // un gruppo di vocali è una sillaba sola (eau, oui, nuit), tranne dove c'è uno iato segnato da un accento
            // o da una dieresi: cré-é, po-ète, thé-âtre, na-ïf, no-ël
            int add = 1;
            for (int q = i + 1; q < j; ++q)
            {
                const auto a = w[q - 1], b = w[q];
                const bool marked = a == 0x00E9 || a == 0x00E8 || b == 0x00E9 || b == 0x00E8 || b == 0x00EF || b == 0x00EB;
                const bool muteE = a == 0x00E9 && b == 'e' && (q == n - 1 || (q == n - 2 && w[n - 1] == 's'));      // "ée" in fondo: la e non si sente
                if (marked && ! muteE) ++add;
            }
            count += add;
        }
        else count += juce::jmax (1, strong);
        i = j;
    }
    if (french && count > 1)
    {
        // la e muta in fondo (anche con la s del plurale): non è una sillaba, se è lei da sola a fare il gruppo
        const int k = w.endsWith ("es") ? n - 2 : (w.endsWith ("e") ? n - 1 : -1);
        if (k >= 1)
        {
            const auto prev = w[k - 1];
            const bool afterQu = prev == 'u' && k >= 2 && (w[k - 2] == 'q' || w[k - 2] == 'g');      // musique, langue
            if (! isVowelAny (prev) || afterQu) --count;
        }
        else if (w.endsWith ("ent") && n > 4)
        {
            // "-ent" tace solo nei verbi (ils parlent); nei nomi, negli aggettivi e negli avverbi si sente (moment, souvent)
            static const juce::StringArray verbsInMent { "aiment", "dorment", "ferment", "fument", "forment", "calment", "nomment", "riment", "arment",
                                                         "charment", "expriment", "allument", "consomment", "estiment", "animent", "enferment" };
            static const juce::StringArray notVerbs { "souvent", "content", "absent", "argent", "accident", "violent", "urgent", "patient", "talent",
                                                      "parent", "client", "serpent", "couvent", "agent", "ardent", "innocent", "torrent", "continent",
                                                      "occident", "orient", "excellent", "apparent", "transparent", "prudent", "silent", "accent", "moment" };
            const bool said = (w.endsWith ("ment") && ! verbsInMent.contains (w)) || notVerbs.contains (w)
                              || w.endsWith (juce::String::fromUTF8 ("r\xC3\xA9""cent")) || w.endsWith (juce::String::fromUTF8 ("pr\xC3\xA9sent"))
                              || w.endsWith (juce::String::fromUTF8 ("diff\xC3\xA9rent")) || w.endsWith (juce::String::fromUTF8 ("\xC3\xA9vident"))
                              || w.endsWith (juce::String::fromUTF8 ("fr\xC3\xA9quent"));
            if (! said) --count;
        }
    }
    return juce::jmax (n > 0 ? 1 : 0, count);
}

/** Sinalefe (italiano, spagnolo, portoghese): la vocale che chiude una parola e quella che apre la successiva
    stanno nella stessa sillaba, se in mezzo non c'è un segno di punteggiatura. */
static bool startsWithVowelSound (const juce::String& w)
{
    if (w.isEmpty()) return false;
    const auto c = juce::CharacterFunctions::toLowerCase (w[0]);
    if (c == 'h') return w.length() > 1 && isVowelAny (w[1]);          // la h non si sente: ho, hai, la hora
    if (c == 'y') return w.length() == 1 || ! isVowelAny (w[1]);       // "y" da sola è una vocale; in "yo", "ya" è una consonante
    return isVowelAny (c);
}
static bool endsWithSoftVowel (const juce::String& w)
{
    if (w.isEmpty()) return false;
    const auto c = juce::CharacterFunctions::toLowerCase (w.getLastCharacter());
    static const juce::String stressed = juce::String::fromUTF8 ("\xC3\xA0\xC3\xA8\xC3\xA9\xC3\xAC\xC3\xB2\xC3\xB9\xC3\xA1\xC3\xAD\xC3\xB3\xC3\xBA\xC3\xA3\xC3\xB5");
    if (stressed.containsChar (c)) return false;                       // città, perché, está: la vocale accentata resta a sé
    if (c == 'y') return w.length() == 1;                              // soy, hoy, muy: la y finale non si lega; "y" da sola sì
    return isVowelAny (c);
}

int maxSyllablesOfWord (const juce::String& word)
{
    int cjk = 0, groups = 0; bool inV = false;
    for (auto p = word.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        if (isHan (c)) cjk += 2;
        else if (isKana (c) || isHangul (c)) cjk += isSmallKana (c) ? 0 : 1;
        const bool v = isVowelAny (c);
        if (v && ! inV) ++groups;
        if (v && inV && isStrongVowel (c)) ++groups;         // due vocali forti vicine: possono essere due sillabe
        inV = v;
    }
    if (cjk == 0 && groups == 0) return 64;               // nessuna lettera (pezzi senza testo): decide il suono
    return juce::jmax (1, cjk > 0 ? cjk : groups);
}

int countSyllables (const juce::String& text, int language)
{
    int total = 0, depth = 0;
    juce::String cur;
    const bool sinalefe = language == 2 || language == 5 || language == 6;
    bool prevSoft = false;                                 // la parola prima finisce con una vocale non accentata, e non c'è stata una pausa
    auto flush = [&]
    {
        if (cur.isEmpty()) return;
        if (sinalefe)
        {
            total += romanceWord (cur, false, language == 2);
            if (prevSoft && startsWithVowelSound (cur) && total > 1) --total;       // le due vocali fanno una sillaba sola
            prevSoft = endsWithSoftVowel (cur);
        }
        else if (language == 7) total += romanceWord (cur, true, false);
        else total += englishWord (cur);
        cur.clear();
    };
    for (auto p = text.getCharPointer(); ! p.isEmpty(); ++p)
    {
        const auto c = *p;
        if (c == '[') { flush(); ++depth; continue; }
        if (c == ']') { depth = juce::jmax (0, depth - 1); continue; }
        if (depth > 0) continue;
        if (isHan (c))                    { flush(); total += language == 3 ? 2 : 1; }
        else if (isKana (c))              { flush(); total += isSmallKana (c) ? 0 : 1; }
        else if (isHangul (c))            { flush(); total += 1; }
        else if (juce::CharacterFunctions::isLetterOrDigit (c) || c == '\'' || c == 0x2019 || (c > 0x7f && c < 0x2000)) cur << juce::String::charToString (c);
        else
        {
            flush();
            if (! juce::CharacterFunctions::isWhitespace (c) && c != '~') prevSoft = false;      // una virgola, un punto: la voce si ferma, niente sinalefe
        }
    }
    flush();
    return total;
}
}
