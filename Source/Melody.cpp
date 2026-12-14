#include "Melody.h"

namespace ttm
{
int Melody::medianMidi() const
{
    if (notes.empty()) return 60;
    std::vector<int> v; for (auto& n : notes) v.push_back (n.midi);
    std::nth_element (v.begin(), v.begin() + (long) (v.size() / 2), v.end());
    return v[v.size() / 2];
}

int Melody::phraseCount() const
{
    int c = 0; for (auto& n : notes) c += n.phraseStart ? 1 : 0;
    return juce::jmax (notes.empty() ? 0 : 1, c);
}

std::vector<int> Melody::notesPerPhrase() const
{
    std::vector<int> out;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (i == 0 || notes[i].phraseStart) out.push_back (0);
        ++out.back();
    }
    return out;
}

juce::var Melody::toJson() const
{
    auto* o = new juce::DynamicObject();
    o->setProperty ("name", name); o->setProperty ("len", lengthBeats); o->setProperty ("bpm", hummedBpm); o->setProperty ("cents", tuningCents);
    o->setProperty ("rhythm", rhythm); o->setProperty ("project", projectBpm);
    juce::Array<juce::var> a;
    for (auto& n : raw)
    {
        juce::Array<juce::var> r; r.add (n.start); r.add (n.end); r.add (n.midi);
        a.add (juce::var (r));
    }
    o->setProperty ("raw", a);
    if (! recognised.empty())
    {
        juce::Array<juce::var> b;
        for (auto& n : recognised) { juce::Array<juce::var> r; r.add (n.start); r.add (n.end); r.add (n.midi); b.add (juce::var (r)); }
        o->setProperty ("raw0", b);
    }
    return juce::var (o);
}

bool Melody::mergeShortest()
{
    if (raw.size() < 3) return false;
    if (recognised.empty()) recognised = raw;
    size_t i = 0;
    for (size_t k = 1; k < raw.size(); ++k) if (raw[k].end - raw[k].start < raw[i].end - raw[i].start) i = k;
    // con quale vicina: quella attaccata nel tempo; fra due attaccate, quella con la nota più vicina
    const double gapPrev = i > 0 ? raw[i].start - raw[i - 1].end : 1.0e9, gapNext = i + 1 < raw.size() ? raw[i + 1].start - raw[i].end : 1.0e9;
    bool toPrev = gapPrev <= gapNext;
    if (gapPrev < 0.08 && gapNext < 0.08)
        toPrev = std::abs (raw[i].midi - raw[i - 1].midi) <= std::abs (raw[i].midi - raw[i + 1].midi);
    const size_t j = toPrev ? i - 1 : i + 1;
    const bool keepOther = raw[j].end - raw[j].start >= raw[i].end - raw[i].start;
    Raw m; m.start = juce::jmin (raw[i].start, raw[j].start); m.end = juce::jmax (raw[i].end, raw[j].end); m.midi = keepOther ? raw[j].midi : raw[i].midi;
    raw[juce::jmin (i, j)] = m;
    raw.erase (raw.begin() + (long) juce::jmax (i, j));
    layout (projectBpm, rhythm);
    return true;
}

bool Melody::restoreRecognised()
{
    if (recognised.empty()) return false;
    raw = recognised; recognised.clear();
    layout (projectBpm, rhythm);
    return true;
}

Melody::Ptr Melody::fromJson (const juce::var& v)
{
    auto* arr = v["raw"].getArray();
    if (arr == nullptr || arr->isEmpty()) return nullptr;
    Ptr m = new Melody();
    m->name = v["name"].toString();
    m->tuningCents = (float) (double) v["cents"];
    for (auto& r : *arr)
        if (auto* q = r.getArray(); q != nullptr && q->size() >= 3)
        {
            Raw n; n.start = (double) (*q)[0]; n.end = juce::jmax (n.start + 0.03, (double) (*q)[1]); n.midi = juce::jlimit (0, 127, (int) (*q)[2]);
            m->raw.push_back (n);
        }
    if (m->raw.empty()) return nullptr;
    if (auto* arr0 = v["raw0"].getArray())
        for (auto& r : *arr0)
            if (auto* q = r.getArray(); q != nullptr && q->size() >= 3)
            {
                Raw n; n.start = (double) (*q)[0]; n.end = juce::jmax (n.start + 0.03, (double) (*q)[1]); n.midi = juce::jlimit (0, 127, (int) (*q)[2]);
                m->recognised.push_back (n);
            }
    m->layout (juce::jmax (40.0, (double) v["project"]), (int) v["rhythm"]);
    return m;
}

juce::StringArray Melody::phraseShapes() const
{
    juce::StringArray out;
    if (notes.empty()) return out;
    std::vector<double> lens; for (auto& n : notes) lens.push_back (n.len);
    std::sort (lens.begin(), lens.end());
    const double med = lens[lens.size() / 2];
    juce::String cur;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (i > 0 && notes[i].phraseStart) { out.add (cur.trim()); cur.clear(); }
        const bool last = i + 1 == notes.size() || notes[i + 1].phraseStart;
        cur << ((notes[i].len >= 1.5 * med || last) ? "L " : "s ");
    }
    out.add (cur.trim());
    return out;
}

juce::StringArray rhythmNames() { return { "ON THE GRID", "AUTO TEMPO", "AS HUMMED" }; }

juce::String Melody::describe() const
{
    juce::String d = juce::String ((int) notes.size()) + " notes, " + juce::String (phraseCount()) + (phraseCount() == 1 ? " phrase, " : " phrases, ")
                   + juce::String ((int) (lengthBeats / 4.0)) + (lengthBeats > 4.5 ? " bars" : " bar");
    if (rhythm == 1) d << ", hummed at " << juce::String (hummedBpm, 1) << " BPM";
    if (std::abs (tuningCents) > 12.0f) d << ", " << juce::String ((int) std::lround (std::abs (tuningCents))) << " cents " << (tuningCents > 0 ? "sharp" : "flat") << " (corrected)";
    if (! recognised.empty()) d << ", edited";
    return d;
}

//======================================================================================
// DAI SECONDI AI BATTITI
// rhythm 0: la melodia è stata canticchiata sul tempo del progetto (sopra la traccia o il metronomo): gli attacchi vanno
//           sul sedicesimo più vicino. È il caso più sicuro.
// rhythm 1: il tempo viene stimato dalla voce (per una melodia registrata senza riferimento): si cerca, vicino al tempo
//           del progetto, quello su cui gli attacchi stanno meglio in griglia. Con poche note è una stima, non una certezza.
// rhythm 2: nessuna griglia: gli attacchi restano dove sono stati cantati.
//======================================================================================
void Melody::layout (double P, int mode)
{
    rhythm = juce::jlimit (0, 2, mode);
    projectBpm = P = juce::jlimit (40.0, 240.0, P > 1.0 ? P : 120.0);
    notes.clear();
    if (raw.empty()) return;

    auto gridFit = [&] (double bpm, double& phase)
    {
        // quanto gli attacchi stanno raccolti su una griglia (1 = tutti a tempo). Si guarda sia la griglia di ottavi
        // che quella di sedicesimi: la prima è più robusta, la seconda più fine.
        double total = 0;
        for (int level = 0; level < 2; ++level)
        {
            const double g = 60.0 / bpm / (level == 0 ? 2.0 : 4.0);
            double cx = 0, cy = 0;
            for (auto& r : raw) { const double a = juce::MathConstants<double>::twoPi * r.start / g; cx += std::cos (a); cy += std::sin (a); }
            if (level == 1) phase = std::atan2 (cy, cx) / juce::MathConstants<double>::twoPi * g;
            total += (level == 0 ? 0.5 : 1.0) * std::hypot (cx, cy) / (double) raw.size();
        }
        return total / 1.5;
    };
    double best = P, phase = 0;
    if (rhythm == 1 && raw.size() >= 5)
    {
        const double fitP = gridFit (P, phase);
        double bs = fitP;
        for (double bpm = P * 0.86; bpm <= P * 1.16; bpm += 0.1)
        {
            double ph; const double s = gridFit (bpm, ph) - 0.5 * std::abs (std::log2 (bpm / P));
            if (s > bs) { bs = s; best = bpm; }
        }
        if (bs < fitP + 0.06) best = P;
        for (int pass = 0; pass < 2 && std::abs (best - P) > 1.0e-9; ++pass)
        {
            // rifinitura: la retta che passa meglio fra gli attacchi e i loro posti in griglia
            double ph; gridFit (best, ph);
            const double g = 60.0 / best / 4.0;
            double sx2 = 0, sxy = 0, sx1 = 0, sy1 = 0; const double nn = (double) raw.size();
            for (auto& r : raw) { const double idx = std::round ((r.start - ph) / g); sx1 += idx; sy1 += r.start; sx2 += idx * idx; sxy += idx * r.start; }
            const double den = nn * sx2 - sx1 * sx1;
            if (std::abs (den) > 1.0e-9) { const double gg = (nn * sxy - sx1 * sy1) / den; if (gg > 0.02) best = juce::jlimit (P * 0.8, P * 1.25, 60.0 / (gg * 4.0)); }
        }
    }
    hummedBpm = best;
    gridFit (best, phase);
    const double bps = best / 60.0, g16 = 60.0 / best / 4.0;

    if (rhythm == 2)
    {
        const double t0 = raw.front().start;
        for (auto& r : raw) { MelNote n; n.beat = (r.start - t0) * bps; n.len = juce::jmax (0.1, (r.end - r.start) * bps); n.midi = r.midi; notes.push_back (n); }
    }
    else
    {
        auto stepOf = [&] (double t) { return std::llround ((t - phase) / g16); };
        const auto step0 = stepOf (raw.front().start);
        for (auto& r : raw)
        {
            MelNote n;
            n.beat = (double) (stepOf (r.start) - step0) / 4.0;
            if (! notes.empty()) n.beat = juce::jmax (n.beat, notes.back().beat + 0.25);
            n.len = juce::jmax (0.25, (double) (stepOf (r.end) - step0) / 4.0 - n.beat);
            n.midi = r.midi;
            notes.push_back (n);
        }
    }
    for (size_t i = 0; i < notes.size(); ++i)
    {
        auto& n = notes[i];
        if (i + 1 < notes.size())
        {
            const double gap = notes[i + 1].beat - (n.beat + n.len);
            if (gap < 0.0 || gap <= 0.26) n.len = notes[i + 1].beat - n.beat;            // note legate: nessun buco di un sedicesimo
        }
        // una frase nuova dopo una pausa di almeno tre quarti di battito (o mezzo secondo scarso)
        n.phraseStart = i == 0 || (n.beat - (notes[i - 1].beat + notes[i - 1].len)) >= juce::jmax (0.75, 0.45 * bps);
    }
    const auto& last = notes.back();
    lengthBeats = juce::jmax (4.0, std::ceil ((last.beat + last.len - 0.01) / 4.0) * 4.0);
}

//======================================================================================
// DALLA VOCE ALLE NOTE
// 1) l'altezza istante per istante (la stessa analisi dei take); 2) quanto è crescente o calante chi canta, per
// arrotondare alle note giuste; 3) una nota nuova quando l'altezza si sposta e resta spostata, o quando la voce
// si riarticola (un "na-na" sulla stessa nota); 4) il tempo a cui è stata canticchiata, per riportare il ritmo
// sulla griglia del progetto.
//======================================================================================
Melody::Ptr melodyFromAudio (const juce::AudioBuffer<float>& mono, double sr, double projectBpm, int rhythmMode, juce::String& report)
{
    report = "No melody found: hum or sing one clear line, one voice only.";
    if (mono.getNumSamples() < (int) (sr * 0.3)) return nullptr;
    // due letture dell'altezza: quella del parlato (60-500 Hz, la più solida) e una più larga per il canto acuto (fino a
    // 1100 Hz). Quando una delle due cade un'ottava sotto l'altra, vale quella più alta: è l'errore tipico.
    auto pm = analysePitch (mono, sr);
    {
        const auto wide = analysePitch (mono, sr, 70.0, 1100.0);
        const size_t nf = juce::jmin (pm->f0.size(), wide->f0.size());
        for (size_t i = 0; i < nf; ++i)
        {
            const float a = pm->f0[i], b = wide->f0[i];
            if (a > 0.0f && b > 0.0f)
            {
                const float r = b / a;
                if (r > 1.88f && r < 2.12f) pm->f0[i] = b;                   // la lettura stretta era piegata sotto il suo tetto
                else if (! (r > 0.47f && r < 0.53f) && b > 480.0f) pm->f0[i] = b;
            }
            else if (b > 470.0f) pm->f0[i] = b;
        }
    }
    const int F = (int) pm->f0.size();
    const double hopSec = (double) pm->hop / sr;
    std::vector<float> m ((size_t) F, 0.0f);
    for (int f = 0; f < F; ++f) m[(size_t) f] = pm->f0[(size_t) f] > 0.0f ? scale::midiOf (pm->f0[(size_t) f]) : 0.0f;

    // l'energia, per sentire le riarticolazioni
    const auto pr = makeProfile (mono, sr);
    const int perHop = juce::jmax (1, (int) std::lround (hopSec / pr.hop));
    std::vector<float> en ((size_t) F, 0.0f);
    for (int f = 0; f < F; ++f)
        for (int k = 0; k < perHop; ++k)
        {
            const int i = f * perHop + k - perHop / 2;
            if (i >= 0 && i < (int) pr.bb.size()) en[(size_t) f] += pr.bb[(size_t) i] / (float) perHop;
        }

    // quanto è crescente / calante: la media "circolare" delle frazioni di semitono
    double sx = 0, sy = 0; int nv = 0;
    for (int f = 1; f < F - 1; ++f)
        if (m[(size_t) f] > 0.0f && m[(size_t) (f - 1)] > 0.0f && m[(size_t) (f + 1)] > 0.0f
            && std::abs (m[(size_t) (f + 1)] - m[(size_t) (f - 1)]) < 0.25f)                       // solo dove la nota è ferma
        {
            const double a = juce::MathConstants<double>::twoPi * (double) m[(size_t) f];
            sx += std::cos (a); sy += std::sin (a); ++nv;
        }
    double detune = 0.0;
    if (nv > 8 && std::hypot (sx, sy) / nv > 0.2) detune = std::atan2 (sy, sx) / juce::MathConstants<double>::twoPi;   // in semitoni, fra -0.5 e 0.5

    struct Seg { int a = 0, b = 0; int midi = 60; };
    std::vector<Seg> raw;
    const int minLen = juce::jmax (3, (int) std::lround (0.07 / hopSec));
    const int win = juce::jmax (4, (int) std::lround (0.10 / hopSec));

    for (int f = 0; f < F;)
    {
        if (m[(size_t) f] <= 0.0f) { ++f; continue; }
        int e = f; while (e < F && m[(size_t) e] > 0.0f) ++e;
        const int len = e - f;
        if (len < 3) { f = e; continue; }

        // dentro il tratto con voce [f, e): la sequenza di note più credibile. Ogni istante "vota" per la nota più
        // vicina; cambiare nota costa, così il vibrato, i glissati e gli attacchi presi da sotto non creano note finte.
        float mn = 1.0e9f, mx = -1.0e9f;
        for (int q = f; q < e; ++q) { const float v = m[(size_t) q] - (float) detune; mn = juce::jmin (mn, v); mx = juce::jmax (mx, v); }
        const int lo = (int) std::floor (mn) - 1, K = juce::jlimit (3, 64, (int) std::ceil (mx) + 1 - lo + 1);
        const float sigma = 0.75f, cap = 6.0f, change = 5.0f;
        std::vector<float> cost ((size_t) (len * K));
        std::vector<signed char> from ((size_t) (len * K), 0);
        auto emit = [&] (int q, int k)
        {
            const float d = (m[(size_t) (f + q)] - (float) detune - (float) (lo + k)) / sigma;
            return juce::jmin (cap, 0.5f * d * d);
        };
        for (int k = 0; k < K; ++k) cost[(size_t) k] = emit (0, k);
        for (int q = 1; q < len; ++q)
        {
            int bk = 0; float bv = 1.0e9f;
            for (int k = 0; k < K; ++k) if (cost[(size_t) ((q - 1) * K + k)] < bv) { bv = cost[(size_t) ((q - 1) * K + k)]; bk = k; }
            for (int k = 0; k < K; ++k)
            {
                const float stay = cost[(size_t) ((q - 1) * K + k)];
                const bool keep = stay <= bv + change;
                cost[(size_t) (q * K + k)] = (keep ? stay : bv + change) + emit (q, k);
                from[(size_t) (q * K + k)] = (signed char) (keep ? k : bk);
            }
        }
        std::vector<int> st ((size_t) len);
        {
            int k = 0; float bv = 1.0e9f;
            for (int q = 0; q < K; ++q) if (cost[(size_t) ((len - 1) * K + q)] < bv) { bv = cost[(size_t) ((len - 1) * K + q)]; k = q; }
            for (int q = len - 1; q >= 0; --q) { st[(size_t) q] = k; k = from[(size_t) (q * K + k)]; }
        }
        std::vector<Seg> seg;
        for (int q = 0; q < len;)
        {
            int z = q; while (z < len && st[(size_t) z] == st[(size_t) q]) ++z;
            seg.push_back ({ f + q, f + z, lo + st[(size_t) q] });
            q = z;
        }
        // i pezzi troppo corti (un passaggio) vanno alla nota vicina più simile
        for (bool again = true; again && seg.size() > 1;)
        {
            again = false;
            for (int i = 0; i < (int) seg.size(); ++i)
            {
                if (seg[(size_t) i].b - seg[(size_t) i].a >= minLen) continue;
                const bool hasPrev = i > 0, hasNext = i + 1 < (int) seg.size();
                if (! hasPrev && ! hasNext) break;
                const bool toPrev = hasPrev && (! hasNext || std::abs (seg[(size_t) (i - 1)].midi - seg[(size_t) i].midi) <= std::abs (seg[(size_t) (i + 1)].midi - seg[(size_t) i].midi));
                if (toPrev) seg[(size_t) (i - 1)].b = seg[(size_t) i].b; else seg[(size_t) (i + 1)].a = seg[(size_t) i].a;
                seg.erase (seg.begin() + i); again = true; break;
            }
        }
        for (int i = 0; i + 1 < (int) seg.size();)                     // due pezzi vicini con la stessa nota: uno solo
        {
            if (seg[(size_t) i].midi == seg[(size_t) (i + 1)].midi) { seg[(size_t) i].b = seg[(size_t) (i + 1)].b; seg.erase (seg.begin() + i + 1); }
            else ++i;
        }
        // un salto d'ottava breve che torna subito alla nota di prima è un errore di lettura, non una nota
        for (int i = 1; i + 1 < (int) seg.size();)
        {
            const int d = std::abs (seg[(size_t) i].midi - seg[(size_t) (i - 1)].midi);
            if (seg[(size_t) (i - 1)].midi == seg[(size_t) (i + 1)].midi && (d == 12 || d == 19 || d == 24) && (seg[(size_t) i].b - seg[(size_t) i].a) * hopSec < 0.22)
            {
                seg[(size_t) (i - 1)].b = seg[(size_t) (i + 1)].b;
                seg.erase (seg.begin() + i, seg.begin() + i + 2);
            }
            else ++i;
        }
        // lo stesso all'attacco o in coda a una nota: un pezzo breve un'ottava (o più) sotto la nota vicina è la nota stessa letta male
        for (int i = 0; i < (int) seg.size() && seg.size() > 1;)
        {
            const bool brief = (seg[(size_t) i].b - seg[(size_t) i].a) * hopSec < 0.26;
            auto octaveBelow = [&] (int other) { const int d = seg[(size_t) other].midi - seg[(size_t) i].midi; return d == 12 || d == 19 || d == 24 || d == 26 || d == 28; };
            if (brief && i + 1 < (int) seg.size() && octaveBelow (i + 1)) { seg[(size_t) (i + 1)].a = seg[(size_t) i].a; seg.erase (seg.begin() + i); continue; }
            if (brief && i > 0 && octaveBelow (i - 1)) { seg[(size_t) (i - 1)].b = seg[(size_t) i].b; seg.erase (seg.begin() + i); continue; }
            ++i;
        }
        for (int i = 0; i + 1 < (int) seg.size();)
        {
            if (seg[(size_t) i].midi == seg[(size_t) (i + 1)].midi) { seg[(size_t) i].b = seg[(size_t) (i + 1)].b; seg.erase (seg.begin() + i + 1); }
            else ++i;
        }
        // dove comincia davvero ogni nota: se vicino al cambio c'è una riarticolazione (l'energia cala e risale), è lì;
        // se il passaggio è legato, è dove l'altezza comincia a lasciare la nota di prima
        const int near = juce::jmax (4, (int) std::lround (0.12 / hopSec));
        auto dipAt = [&] (int fromF, int to, int segA, int segB, float thr) -> int
        {
            int bq = -1; float bv = 1.0e9f;
            for (int q = juce::jmax (segA + 2, fromF); q < juce::jmin (segB - 2, to); ++q)
                if (en[(size_t) q] <= en[(size_t) (q - 1)] && en[(size_t) q] <= en[(size_t) (q + 1)] && en[(size_t) q] < bv) { bv = en[(size_t) q]; bq = q; }
            if (bq < 0) return -1;
            float before = 0, after = 0;
            for (int z = juce::jmax (segA, bq - win); z < bq; ++z) before = juce::jmax (before, en[(size_t) z]);
            for (int z = bq + 1; z < juce::jmin (segB, bq + win); ++z) after = juce::jmax (after, en[(size_t) z]);
            return bv < thr * juce::jmin (before, after) ? bq : -1;
        };
        for (int i = 0; i + 1 < (int) seg.size(); ++i)
        {
            const int bnd = seg[(size_t) i].b;
            // si cerca vicino al cambio, ma senza arrivare al cambio successivo (nelle note veloci sono a un sedicesimo)
            const int back = juce::jmin (near, (int) (0.6 * (bnd - seg[(size_t) i].a)));
            const int fwd  = juce::jmin (near, (int) (0.45 * (seg[(size_t) (i + 1)].b - bnd)));
            int dq = dipAt (bnd - back, bnd + 3, seg[(size_t) i].a, seg[(size_t) (i + 1)].b, 0.55f);       // prima lì e poco prima (il caso normale)
            if (dq < 0) dq = dipAt (bnd + 3, bnd + fwd + 1, seg[(size_t) i].a, seg[(size_t) (i + 1)].b, 0.55f);
            int nb = bnd;
            if (dq >= 0) nb = dq;
            else
            {
                const float prev = (float) seg[(size_t) i].midi + (float) detune;
                int q = bnd;
                while (q - 1 > seg[(size_t) i].a + 2 && bnd - q < near && std::abs (m[(size_t) (q - 1)] - prev) > 0.35f) --q;
                nb = q;
            }
            nb = juce::jlimit (seg[(size_t) i].a + 2, seg[(size_t) (i + 1)].b - 2, nb);
            seg[(size_t) i].b = nb; seg[(size_t) (i + 1)].a = nb;
        }
        // la nota di ogni pezzo, riletta sulla sua parte ferma (senza l'attacco preso da sotto o il glissato d'arrivo)
        for (auto& sg : seg)
        {
            const int len2 = sg.b - sg.a;
            if (len2 < 6) continue;
            std::vector<float> v;
            for (int q = sg.a + (len2 * 2) / 5; q < sg.b - len2 / 10; ++q) v.push_back (m[(size_t) q] - (float) detune);
            if (v.size() < 3) continue;
            std::nth_element (v.begin(), v.begin() + (long) (v.size() / 2), v.end());
            const int refined = (int) std::lround (v[v.size() / 2]);
            if (std::abs (refined - sg.midi) == 1) sg.midi = refined;
        }
        // le riarticolazioni sulla stessa nota (na-na, la-la), lontane dai cambi di nota
        for (auto& sg : seg)
        {
            int start = sg.a;
            for (int q = sg.a + near; q + near <= sg.b; ++q)
            {
                if (q - start < near) continue;
                if (dipAt (q, q + 1, start, sg.b, 0.45f) == q) { raw.push_back ({ start, q, sg.midi }); start = q; }
            }
            if (sg.b - start >= 2) raw.push_back ({ start, sg.b, sg.midi });
        }
        f = e;
    }
    // note isolate brevissime (meno di 50 ms): rumori
    raw.erase (std::remove_if (raw.begin(), raw.end(), [&] (const Seg& r) { return (r.b - r.a) * hopSec < 0.05; }), raw.end());
    if (raw.empty()) return nullptr;

    Melody::Ptr mel = new Melody();
    mel->tuningCents = (float) (detune * 100.0);
    for (auto& r : raw) mel->raw.push_back ({ r.a * hopSec, r.b * hopSec, juce::jlimit (24, 108, r.midi) });
    mel->layout (projectBpm, rhythmMode);
    report = mel->describe() + ".";
    return mel;
}

//======================================================================================
// LE PAROLE SULLA MELODIA
//======================================================================================
juce::StringArray fitNames() { return { "NOTE BY NOTE", "PHRASES", "LONG VOWELS", "WORD PER NOTE" }; }

SingScore::Ptr buildScore (const Take& t, const Melody& mel, int fit)
{
    SingScore::Ptr sc = new SingScore();
    if (t.pitch == nullptr || mel.notes.empty()) return sc;
    const int S = t.pitch->syllCount.load();
    const int N = (int) mel.notes.size();
    if (S <= 0) return sc;
    const auto& sy = t.pitch->sylls;
    const double loop = juce::jmax (1.0, mel.lengthBeats);
    // la melodia va nell'ottava della voce; cantando si sta un po' sopra il proprio parlato, quindi il centro è 4 semitoni più su
    sc->transpose = 12 * (int) std::lround ((t.pitch->medianMidi + 4.0f - (float) mel.medianMidi()) / 12.0f);
    auto add = [&] (double beat, double len, int syl, int midi) { sc->events.push_back ({ beat, juce::jmax (0.05, len), syl, midi }); };
    int loops = 1;

    if (fit == 0)
    {
        // una sillaba per nota, in fila: la melodia ricomincia finché ci sono sillabe
        for (int i = 0; i < S; ++i)
        {
            const auto& n = mel.notes[(size_t) (i % N)];
            add ((i / N) * loop + n.beat, n.len, i, n.midi);
        }
        loops = (S + N - 1) / N;
    }
    else if (fit == 3)
    {
        // una parola per nota: le sue sillabe si dividono la nota
        int w = -1, first = 0, wi = 0;
        auto flush = [&] (int end)
        {
            if (end <= first) return;
            const auto& n = mel.notes[(size_t) (wi % N)];
            const int k = end - first;
            for (int q = 0; q < k; ++q) add ((wi / N) * loop + n.beat + n.len * q / k, n.len / k, first + q, n.midi);
            ++wi;
        };
        for (int i = 0; i < S; ++i)
        {
            if (sy[(size_t) i].word != w) { flush (i); first = i; w = sy[(size_t) i].word; }
        }
        flush (S);
        loops = juce::jmax (1, (wi + N - 1) / N);
    }
    else
    {
        // frasi del testo sulle frasi della melodia
        std::vector<std::pair<int, int>> mph;                          // [prima nota, dopo l'ultima]
        for (int i = 0; i < N; ++i)
        {
            if (i == 0 || mel.notes[(size_t) i].phraseStart) mph.push_back ({ i, i + 1 });
            else mph.back().second = i + 1;
        }
        std::vector<std::pair<int, int>> tph;                          // [prima sillaba, dopo l'ultima]
        {
            auto phraseOfWord = [&] (int word)
            {
                for (int p = 0; p < (int) t.phrases.size(); ++p)
                    if (word >= t.phrases[(size_t) p].firstWord && word <= t.phrases[(size_t) p].lastWord) return p;
                return -1;
            };
            int cur = -2;
            for (int i = 0; i < S; ++i)
            {
                const int p = phraseOfWord (sy[(size_t) i].word);
                if (p != cur || tph.empty()) { tph.push_back ({ i, i + 1 }); cur = p; }
                else tph.back().second = i + 1;
            }
        }
        int mq = 0, L = 0;
        for (auto& tp : tph)
        {
            int s0 = tp.first; const int s1 = tp.second;
            while (s0 < s1)
            {
                const auto ph = mph[(size_t) mq];
                const int nn = ph.second - ph.first;
                // quante sillabe può portare ogni nota: una ogni sedicesimo, al massimo quattro; il resto va alla frase dopo
                std::vector<int> cap ((size_t) nn, 1); int capSum = 0;
                for (int q = 0; q < nn; ++q)
                {
                    cap[(size_t) q] = juce::jlimit (1, 4, (int) std::floor (mel.notes[(size_t) (ph.first + q)].len / 0.25 + 1.0e-6));
                    capSum += cap[(size_t) q];
                }
                const int ss = juce::jmin (s1 - s0, capSum);
                const double base = L * loop;
                if (ss <= nn)
                {
                    // più note che sillabe: qualche sillaba tiene più note (la vocale si allunga e cambia nota)
                    std::vector<int> cnt ((size_t) ss, 1);
                    int extra = nn - ss;
                    if (fit == 1) cnt.back() += extra;
                    else
                        while (extra > 0)
                        {
                            int bi = 0; double bv = -1;
                            for (int q = 0; q < ss; ++q)
                            {
                                const auto& y = sy[(size_t) (s0 + q)];
                                const double v = (double) (y.end - y.anchor) / (double) cnt[(size_t) q] * (y.midi > 0.0f ? 1.0 : 0.2);
                                if (v > bv) { bv = v; bi = q; }
                            }
                            ++cnt[(size_t) bi]; --extra;
                        }
                    int ni = ph.first;
                    for (int q = 0; q < ss; ++q)
                    {
                        const auto& firstN = mel.notes[(size_t) ni];
                        const auto& lastN = mel.notes[(size_t) (ni + cnt[(size_t) q] - 1)];
                        add (base + firstN.beat, lastN.beat + lastN.len - firstN.beat, s0 + q, firstN.midi);
                        for (int z = 1; z < cnt[(size_t) q]; ++z) add (base + mel.notes[(size_t) (ni + z)].beat, mel.notes[(size_t) (ni + z)].len, -1, mel.notes[(size_t) (ni + z)].midi);
                        ni += cnt[(size_t) q];
                    }
                }
                else
                {
                    // più sillabe che note: le note più lunghe si dividono
                    std::vector<int> cnt ((size_t) nn, 1);
                    for (int extra = ss - nn; extra > 0; --extra)
                    {
                        int bi = 0; double bv = -1;
                        for (int q = 0; q < nn; ++q)
                        {
                            const double v = mel.notes[(size_t) (ph.first + q)].len / (double) cnt[(size_t) q];
                            if (cnt[(size_t) q] < cap[(size_t) q] && v > bv) { bv = v; bi = q; }
                        }
                        ++cnt[(size_t) bi];
                    }
                    int si = s0;
                    for (int q = 0; q < nn; ++q)
                    {
                        const auto& n = mel.notes[(size_t) (ph.first + q)];
                        for (int z = 0; z < cnt[(size_t) q]; ++z) add (base + n.beat + n.len * z / cnt[(size_t) q], n.len / cnt[(size_t) q], si++, n.midi);
                    }
                }
                s0 += ss;
                if (++mq >= (int) mph.size()) { mq = 0; ++L; }
            }
        }
        loops = juce::jmax (1, mq == 0 ? L : L + 1);
    }
    std::stable_sort (sc->events.begin(), sc->events.end(), [] (const ScoreEvent& a, const ScoreEvent& b) { return a.beat < b.beat; });
    sc->lengthBeats = loops * loop;
    return sc;
}
}
