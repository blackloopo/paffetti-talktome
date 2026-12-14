// TALKTOME – la catena del "carattere": banda, grana, saturazione, nastro, compressione, eco, stanza, rumore
#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>

namespace ttm
{
struct FxParams
{
    float loCut = 20.0f, hiCut = 20000.0f;
    float grit = 0, drive = 0, wobble = 0, squash = 0;
    float noise = 0; int noiseType = 0;
    float echo = 0; int echoDiv = 2; float echoFb = 0.35f;
    float space = 0, size = 0.5f;
    float outDb = 0;
    double bpm = 120.0;
    bool dub = false;               // DUB VERSION: l'eco sale almeno a un livello da versione dub, qualunque sia la manopola
};

namespace fx
{
struct Svf
{
    float ic1 = 0, ic2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 1;
    void set (float fc, float q, double sr)
    {
        fc = juce::jlimit (10.0f, (float) (sr * 0.49), fc);
        const float g = std::tan (juce::MathConstants<float>::pi * fc / (float) sr);
        k = 1.0f / q; a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline void tick (float v0, float& lp, float& bp, float& hp) noexcept
    {
        const float v3 = v0 - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1; ic2 = 2.0f * v2 - ic2;
        lp = v2; bp = v1; hp = v0 - k * v1 - v2;
    }
    inline float lowpass  (float x) noexcept { float l, b, h; tick (x, l, b, h); return l; }
    inline float highpass (float x) noexcept { float l, b, h; tick (x, l, b, h); return h; }
    inline float bandpass (float x) noexcept { float l, b, h; tick (x, l, b, h); return b; }
    void reset() { ic1 = ic2 = 0; }
};

struct OnePole
{
    float z = 0, a = 0;
    void setLp (float fc, double sr) { a = std::exp (-juce::MathConstants<float>::twoPi * fc / (float) sr); }
    inline float lp (float x) noexcept { z = x + a * (z - x); return z; }
    inline float hp (float x) noexcept { return x - lp (x); }
    void reset() { z = 0; }
};

struct Delay
{
    std::vector<float> buf; int w = 0, mask = 0;
    void setMax (int samples)
    {
        int n = 1; while (n < samples + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
    }
    inline void write (float x) noexcept { buf[(size_t) w] = x; w = (w + 1) & mask; }
    inline float read (int d) const noexcept { return buf[(size_t) ((w - 1 - d) & mask)]; }
    inline float readFrac (float d) const noexcept
    {
        const int i = (int) d; const float f = d - (float) i;
        const float a = read (i), b = read (i + 1);
        return a + (b - a) * f;
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); }
};

/** Allpass per il riverbero (struttura di Schroeder). */
struct Allpass
{
    Delay d; int len = 1; float g = 0.5f;
    inline float tick (float x) noexcept
    {
        const float z = d.read (len - 1);
        const float v = x - g * z;      // forma con guadagno positivo in avanti
        d.write (v);
        return z + g * v;
    }
    inline float tickMod (float x, float lenF) noexcept
    {
        const float z = d.readFrac (lenF - 1.0f);
        const float v = x + g * z;      // l'allpass modulato del plate usa il segno opposto
        d.write (v);
        return z - g * v;
    }
};

/** Riverbero a piastra (schema Dattorro), con dimensione e coda regolabili.
    I buffer si allocano una volta sola alla dimensione massima: girare SIZE non alloca mai memoria. */
class Plate
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const float mx = maxScale;
        auto S = [&] (int n) { return juce::jmax (2, (int) ((double) n * sr / 29761.0 * mx)) + 96; };
        in1.d.setMax (S (142)); in2.d.setMax (S (107)); in3.d.setMax (S (379)); in4.d.setMax (S (277));
        apL1.d.setMax (S (672) + 64); apR1.d.setMax (S (908) + 64); apL2.d.setMax (S (1800)); apR2.d.setMax (S (2656));
        dL1.setMax (S (4453)); dL2.setMax (S (3720)); dR1.setMax (S (4217)); dR2.setMax (S (3163));
        pre.setMax ((int) (sr * 0.12));
        inHp.set (220.0f, 0.707f, sr);
        lfoInc = (float) (juce::MathConstants<double>::twoPi * 0.7 / sr);
        scale = 0; setSize (0.5f);
        reset();
    }
    void reset()
    {
        for (auto* a : { &in1, &in2, &in3, &in4, &apL1, &apL2, &apR1, &apR2 }) a->d.reset();
        for (auto* dl : { &dL1, &dL2, &dR1, &dR2, &pre }) dl->reset();
        inHp.reset();
        dampL = dampR = bw = 0; fbL = fbR = 0; lfo = 0;
    }
    void setSize (float size01)
    {
        size01 = juce::jlimit (0.0f, 1.0f, size01);
        const float sc = 0.75f + (maxScale - 0.75f) * size01;
        if (std::abs (sc - scale) > 0.02f) applyScale (sc);
        decay   = 0.30f + 0.63f * size01;
        damping = 0.22f + 0.30f * size01;
        preLen  = (float) (sr * (0.004 + 0.045 * size01));
    }
    inline void process (float in, float& outL, float& outR) noexcept
    {
        pre.write (inHp.highpass (in));
        float x = pre.readFrac (preLen);
        bw = x * 0.9995f + bw * 0.0005f; x = bw;
        x = in1.tick (x); x = in2.tick (x); x = in3.tick (x); x = in4.tick (x);

        lfo += lfoInc; if (lfo > juce::MathConstants<float>::twoPi) lfo -= juce::MathConstants<float>::twoPi;
        const float mod = std::sin (lfo) * exc;

        // ramo sinistro
        float l = x + fbR * decay;
        l = apL1.tickMod (l, (float) apL1.len + mod);
        dL1.write (l);
        l = dL1.read (lenL1 - 1);
        dampL = l * (1.0f - damping) + dampL * damping; l = dampL * decay;
        l = apL2.tick (l);
        dL2.write (l);
        // ramo destro
        float r = x + fbL * decay;
        r = apR1.tickMod (r, (float) apR1.len - mod);
        dR1.write (r);
        r = dR1.read (lenR1 - 1);
        dampR = r * (1.0f - damping) + dampR * damping; r = dampR * decay;
        r = apR2.tick (r);
        dR2.write (r);

        fbL = dL2.read (lenL2 - 1);
        fbR = dR2.read (lenR2 - 1);

        outL = 0.6f * (dR1.read (t (266)) + dR1.read (t (2974)) - apR2.d.read (t (1913)) + dR2.read (t (1996))
                       - dL1.read (t (1990)) - apL2.d.read (t (187)) - dL2.read (t (1066)));
        outR = 0.6f * (dL1.read (t (353)) + dL1.read (t (3627)) - apL2.d.read (t (1228)) + dL2.read (t (2673))
                       - dR1.read (t (2111)) - apR2.d.read (t (335)) - dR2.read (t (121)));
    }
private:
    int s (int n) const { return juce::jmax (2, (int) ((double) n * sr / 29761.0 * scale)); }
    int t (int n) const noexcept { return (int) ((float) n * tapScale); }
    void applyScale (float sc)
    {
        scale = sc; tapScale = (float) (sr / 29761.0 * scale);
        in1.len = s (142); in1.g = 0.75f; in2.len = s (107); in2.g = 0.75f;
        in3.len = s (379); in3.g = 0.625f; in4.len = s (277); in4.g = 0.625f;
        apL1.len = s (672); apL1.g = 0.70f; apR1.len = s (908); apR1.g = 0.70f;
        apL2.len = s (1800); apL2.g = 0.50f; apR2.len = s (2656); apR2.g = 0.50f;
        lenL1 = s (4453); lenL2 = s (3720); lenR1 = s (4217); lenR2 = s (3163);
        exc = (float) (16.0 * sr / 29761.0 * 0.5);
    }
    static constexpr float maxScale = 1.5f;
    double sr = 48000.0; float scale = 0, tapScale = 1;
    Allpass in1, in2, in3, in4, apL1, apL2, apR1, apR2;
    Delay dL1, dL2, dR1, dR2, pre; Svf inHp;
    int lenL1 = 1, lenL2 = 1, lenR1 = 1, lenR2 = 1;
    float decay = 0.5f, damping = 0.3f, preLen = 1, dampL = 0, dampR = 0, bw = 0, fbL = 0, fbR = 0;
    float lfo = 0, lfoInc = 0, exc = 8;
};
}

//======================================================================================
class FxChain
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
        os->initProcessing ((size_t) juce::jmax (16, maxBlock));
        for (int c = 0; c < 2; ++c)
        {
            wob[c].setMax ((int) (sr * 0.05));
            echoLine[c].setMax ((int) (sr * 2.6));
            echoHp[c].setLp (170.0f, sr); echoLp[c].setLp (3600.0f, sr);
            hissHp[c].setLp (2500.0f, sr); rumble[c].setLp (35.0f, sr);
            crackBp[c].set (3200.0f, 2.5f, sr);
            radioBp[c].set (1100.0f, 0.6f, sr);
        }
        plate.prepare (sr);
        curLo = 20.0f; curHi = 20000.0f; echoTime = (float) (sr * 0.25);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < 2; ++c)
        {
            for (auto& f : hp[c]) f.reset();
            for (auto& f : lp[c]) f.reset();
            wob[c].reset(); echoLine[c].reset(); echoHp[c].reset(); echoLp[c].reset();
            hissHp[c].reset(); rumble[c].reset(); crackBp[c].reset(); radioBp[c].reset();
            gritHeld[c] = 0;
        }
        if (os) os->reset();
        plate.reset();
        gritPhase = 0; compEnv = 0; actEnv = 0; wowPh = flutPh = 0; wobDrift = 0; wobAmt = 0; radioLfo = 0;
        driveSm = 0; echoSm = 0; spaceSm = 0; noiseSm = 0; outSm = 1.0f;
    }

    /** true finché c'è ancora coda (eco/riverbero) da far uscire */
    bool hasTail() const noexcept { return tailCounter > 0; }

    void process (juce::AudioBuffer<float>& buf, const FxParams& p)
    {
        const int n = buf.getNumSamples();
        if (n == 0 || buf.getNumChannels() < 2) return;
        float* ch[2] = { buf.getWritePointer (0), buf.getWritePointer (1) };

        // attività in ingresso (serve al rumore e alle code)
        const float inPeak = juce::jmax (buf.getMagnitude (0, 0, n), buf.getMagnitude (1, 0, n));

        //---- taglio basso (prima della saturazione)
        curLo += (p.loCut - curLo) * 0.4f; curHi += (p.hiCut - curHi) * 0.4f;
        const bool useHp = curLo > 24.0f, useLp = curHi < 19000.0f;
        static const float q4[2] = { 0.5412f, 1.3066f };
        if (useHp) for (int c = 0; c < 2; ++c) for (int s = 0; s < 2; ++s) hp[c][s].set (curLo, q4[s], sr);
        if (useLp) for (int c = 0; c < 2; ++c) for (int s = 0; s < 2; ++s) lp[c][s].set (curHi, q4[s], sr);
        if (useHp)
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i) ch[c][i] = hp[c][1].highpass (hp[c][0].highpass (ch[c][i]));

        //---- grana: campionatore vecchio (frequenza e bit ridotti)
        if (p.grit > 0.002f)
        {
            const float g = juce::jlimit (0.0f, 1.0f, p.grit);
            const float rate = std::exp (juce::jmap (g, std::log (30000.0f), std::log (4500.0f)));
            const float inc = juce::jmin (1.0f, rate / (float) sr);
            const float levels = std::pow (2.0f, juce::jmap (g, 13.0f, 6.0f));
            const float mix = juce::jmin (1.0f, g * 10.0f);
            for (int i = 0; i < n; ++i)
            {
                gritPhase += inc;
                const bool take = gritPhase >= 1.0f;
                if (take) gritPhase -= 1.0f;
                for (int c = 0; c < 2; ++c)
                {
                    if (take) gritHeld[c] = std::round (ch[c][i] * levels) / levels;
                    ch[c][i] += (gritHeld[c] - ch[c][i]) * mix;
                }
            }
        }

        //---- saturazione (2x)
        if (p.drive > 0.002f || driveSm > 0.002f)
        {
            juce::dsp::AudioBlock<float> block (ch, 2, (size_t) n);
            auto up = os->processSamplesUp (block);
            const int un = (int) up.getNumSamples();
            const float target = juce::jlimit (0.0f, 1.0f, p.drive);
            const float step = (target - driveSm) / (float) juce::jmax (1, un);
            for (int c = 0; c < 2; ++c)
            {
                auto* d = up.getChannelPointer ((size_t) c);
                float dv = driveSm;
                for (int i = 0; i < un; ++i)
                {
                    dv += step;
                    const float pre  = 1.0f + dv * dv * 22.0f + dv * 3.0f;
                    const float bias = 0.18f * dv;
                    const float y = std::tanh (d[i] * pre + bias) - std::tanh (bias);
                    const float makeup = 1.0f / (1.0f + 0.62f * (pre - 1.0f) / (1.0f + 0.045f * (pre - 1.0f)));
                    d[i] = y * makeup * (1.0f + 0.35f * dv);
                }
            }
            driveSm = target;
            os->processSamplesDown (block);
        }

        //---- taglio alto (dopo la saturazione)
        if (useLp)
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i) ch[c][i] = lp[c][1].lowpass (lp[c][0].lowpass (ch[c][i]));

        //---- nastro: wow & flutter
        {
            const float wv = juce::jlimit (0.0f, 1.0f, p.wobble);
            const float wowInc  = (float) (juce::MathConstants<double>::twoPi * 0.55 / sr);
            const float flutInc = (float) (juce::MathConstants<double>::twoPi * 6.3 / sr);
            const bool on = wv > 0.002f || wobAmt > 0.002f;
            for (int i = 0; i < n; ++i)
            {
                wob[0].write (ch[0][i]); wob[1].write (ch[1][i]);
                if (! on) continue;
                wobAmt += (wv - wobAmt) * 0.0005f;
                wowPh += wowInc;   if (wowPh  > juce::MathConstants<float>::twoPi) wowPh  -= juce::MathConstants<float>::twoPi;
                flutPh += flutInc; if (flutPh > juce::MathConstants<float>::twoPi) flutPh -= juce::MathConstants<float>::twoPi;
                wobDrift += ((rng.nextFloat() * 2.0f - 1.0f) - wobDrift) * 0.00004f;
                const float wowD  = wobAmt * wobAmt * 0.0040f * (float) sr;
                const float flutD = wobAmt * 0.00013f * (float) sr;
                const float d = 1.0f + wowD * (0.5f + 0.5f * std::sin (wowPh + wobDrift * 40.0f)) + flutD * (0.5f + 0.5f * std::sin (flutPh));
                ch[0][i] = wob[0].readFrac (d); ch[1][i] = wob[1].readFrac (d);
            }
        }

        //---- compressione "da trasmissione"
        if (p.squash > 0.002f)
        {
            const float sq = juce::jlimit (0.0f, 1.0f, p.squash);
            const float thrDb = -32.0f * sq, ratio = 1.5f + 7.0f * sq;
            const float makeup = juce::Decibels::decibelsToGain (-thrDb * (1.0f - 1.0f / ratio) * 0.48f);
            const float att = std::exp (-1.0f / (0.004f * (float) sr)), rel = std::exp (-1.0f / (0.14f * (float) sr));
            for (int i = 0; i < n; ++i)
            {
                const float pk = juce::jmax (std::abs (ch[0][i]), std::abs (ch[1][i]));
                compEnv = pk > compEnv ? pk + att * (compEnv - pk) : pk + rel * (compEnv - pk);
                const float lvl = juce::Decibels::gainToDecibels (compEnv + 1.0e-6f);
                float over = lvl - thrDb, gr = 0;
                const float knee = 6.0f;
                if (over > knee * 0.5f)        gr = over * (1.0f - 1.0f / ratio);
                else if (over > -knee * 0.5f)  { const float x = over + knee * 0.5f; gr = (1.0f - 1.0f / ratio) * x * x / (2.0f * knee); }
                const float g = juce::Decibels::decibelsToGain (-gr) * makeup;
                ch[0][i] *= g; ch[1][i] *= g;
            }
        }

        //---- eco a nastro, a tempo
        const float echoTarget = juce::jlimit (0.0f, 1.0f, p.dub ? juce::jmax (p.echo, 0.46f) : p.echo);
        if (echoTarget > 0.001f || echoSm > 0.001f || echoTail > 0)
        {
            const float targetTime = juce::jlimit (32.0f, (float) (sr * 2.5), (float) (echoDivBeatsLocal (p.echoDiv) * 60.0 / juce::jmax (40.0, p.bpm) * sr));
            const float fb = juce::jlimit (0.0f, 0.92f, p.dub ? juce::jmax (p.echoFb, 0.60f) : p.echoFb);
            const float step = (echoTarget - echoSm) / (float) n;
            for (int i = 0; i < n; ++i)
            {
                echoSm += step;
                echoTime += (targetTime - echoTime) * 0.0004f;
                const float dl = echoLine[0].readFrac (echoTime);
                const float dr = echoLine[1].readFrac (echoTime * 1.012f);
                float fl = echoLp[0].lp (echoHp[0].hp (dl * 0.82f + dr * 0.18f));
                float fr = echoLp[1].lp (echoHp[1].hp (dr * 0.82f + dl * 0.18f));
                fl = std::tanh (fl * 1.1f); fr = std::tanh (fr * 1.1f);
                echoLine[0].write (ch[0][i] * echoSm + fl * fb);
                echoLine[1].write (ch[1][i] * echoSm + fr * fb);
                ch[0][i] += dl * 0.9f; ch[1][i] += dr * 0.9f;
            }
            if (echoTarget > 0.001f && inPeak > 1.0e-4f) echoTail = (int) (sr * 6.0);
            else echoTail = juce::jmax (0, echoTail - n);
        }

        //---- stanza (riverbero a piastra)
        const float spaceTarget = juce::jlimit (0.0f, 1.0f, p.space);
        if (spaceTarget > 0.001f || spaceSm > 0.001f || spaceTail > 0)
        {
            plate.setSize (juce::jlimit (0.0f, 1.0f, p.size));
            const float step = (spaceTarget - spaceSm) / (float) n;
            for (int i = 0; i < n; ++i)
            {
                spaceSm += step;
                float wl, wr;
                plate.process ((ch[0][i] + ch[1][i]) * 0.5f * spaceSm, wl, wr);
                const float dry = 1.0f - 0.25f * spaceSm;
                ch[0][i] = ch[0][i] * dry + wl * 1.1f; ch[1][i] = ch[1][i] * dry + wr * 1.1f;
            }
            if (spaceTarget > 0.001f && inPeak > 1.0e-4f) spaceTail = (int) (sr * 8.0);
            else spaceTail = juce::jmax (0, spaceTail - n);
        }

        //---- rumore del supporto: c'è solo mentre la voce "va in onda"
        const float noiseTarget = juce::jlimit (0.0f, 1.0f, p.noise);
        if (noiseTarget > 0.001f || noiseSm > 0.001f)
        {
            const float actRel = std::exp (-1.0f / (0.9f * (float) sr));
            const float step = (noiseTarget - noiseSm) / (float) n;
            const float in = inPeak;
            for (int i = 0; i < n; ++i)
            {
                noiseSm += step;
                actEnv = in > actEnv ? in : in + actRel * (actEnv - in);
                const float gate = juce::jmin (1.0f, actEnv * 30.0f);
                const float lvl = noiseSm * noiseSm * gate;
                for (int c = 0; c < 2; ++c)
                {
                    const float w = rng.nextFloat() * 2.0f - 1.0f;
                    float nz = 0;
                    if (p.noiseType == 0)            // HISS
                        nz = hissHp[c].hp (w) * 0.09f;
                    else if (p.noiseType == 1)       // VINYL
                    {
                        float click = 0;
                        if (rng.nextFloat() < (6.0f + 26.0f * noiseSm) / (float) sr) click = (rng.nextFloat() * 2.0f - 1.0f) * (0.6f + 2.4f * rng.nextFloat());
                        nz = crackBp[c].bandpass (click) * 1.6f + hissHp[c].hp (w) * 0.016f + rumble[c].lp (w) * 0.5f;
                    }
                    else                              // RADIO
                    {
                        radioLfo += ((rng.nextFloat() * 2.0f - 1.0f) - radioLfo) * 0.00012f;
                        nz = radioBp[c].bandpass (w) * (0.25f + juce::jmin (1.5f, std::abs (radioLfo) * 150.0f)) * 0.35f;
                    }
                    ch[c][i] += nz * lvl;
                }
            }
        }

        //---- uscita, con un limite morbido di sicurezza
        const float outTarget = juce::Decibels::decibelsToGain (p.outDb);
        const float ostep = (outTarget - outSm) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            outSm += ostep;
            for (int c = 0; c < 2; ++c)
            {
                float x = ch[c][i] * outSm;
                const float ax = std::abs (x);
                if (ax > 0.85f) x = (x > 0 ? 1.0f : -1.0f) * (0.85f + 0.15f * std::tanh ((ax - 0.85f) / 0.15f));
                ch[c][i] = x;
            }
        }
        tailCounter = juce::jmax (echoTail, spaceTail);
    }

private:
    static double echoDivBeatsLocal (int i)
    {
        static const double b[] = { 0.25, 1.0 / 3.0, 0.5, 0.75, 1.0, 1.5, 2.0 };
        return b[juce::jlimit (0, 6, i)];
    }

    double sr = 48000.0;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    fx::Svf hp[2][2], lp[2][2], crackBp[2], radioBp[2];
    fx::Delay wob[2], echoLine[2];
    fx::OnePole echoHp[2], echoLp[2], hissHp[2], rumble[2];
    fx::Plate plate;
    juce::Random rng { 0x7a11c };
    float curLo = 20, curHi = 20000, gritPhase = 0, gritHeld[2] = { 0, 0 };
    float compEnv = 0, actEnv = 0, wowPh = 0, flutPh = 0, wobDrift = 0, wobAmt = 0, radioLfo = 0;
    float driveSm = 0, echoSm = 0, spaceSm = 0, noiseSm = 0, outSm = 1.0f, echoTime = 12000;
    int echoTail = 0, spaceTail = 0, tailCounter = 0;
};
}
