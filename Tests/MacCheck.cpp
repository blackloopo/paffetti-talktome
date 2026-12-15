// TALKTOME – controllo breve da far girare sul Mac di GitHub: il decoder mp3 ha il ritardo atteso?
// e la mappa delle parole dà gli stessi numeri che dà su Linux?
#include "../Source/Takes.h"
#include "../Source/Melody.h"
#include "../Source/Engine.h"
#include "../Source/Params.h"
#include <iostream>

using namespace ttm;

int main (int argc, char** argv)
{
    if (argc < 2) { std::cout << "uso: TTMMacCheck <cartella Tests>" << std::endl; return 2; }
    juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    int bad = 0;

    // 1) un colpo messo a 0.300 s in un mp3 a 44.1 kHz (fatto con LAME, come quelli di ElevenLabs)
    {
        juce::MemoryBlock mb; dir.getChildFile ("click_44100_128.mp3").loadFileAsData (mb);
        juce::AudioBuffer<float> mono; double sr = 0; juce::String err;
        if (! audio::decode (mb, "mp3_44100_128", mono, sr, err)) { std::cout << "decodifica fallita: " << err << std::endl; return 1; }
        const float pk = mono.getMagnitude (0, 0, mono.getNumSamples());
        int first = 0; while (first < mono.getNumSamples() && std::abs (mono.getSample (0, first)) < pk * 0.5f) ++first;
        const int delay = first - 13230;
        std::cout << "mp3: frequenza " << sr << ", colpo al campione " << first << ", ritardo del decoder " << delay << " campioni (atteso 1105)" << std::endl;
        if (std::abs (delay - 1105) > 12) { std::cout << "  DIVERSO DAL PREVISTO" << std::endl; ++bad; }
    }

    // 2) la mappa delle parole su una frase vera
    {
        auto all = juce::JSON::parse (dir.getChildFile ("real_profiles.json").loadFileAsString());
        static const juce::String b64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (auto* name : { "r1", "r2", "c1", "c3" })
        {
            auto c = all[juce::Identifier (name)];
            Profile pr; pr.hop = (double) c["hop"] / 1000.0;
            auto cv = [] (const juce::String& str, std::vector<float>& out)
            {
                for (auto q = str.getCharPointer(); ! q.isEmpty(); ++q)
                    out.push_back (*q == '/' ? 0.0f : (float) std::pow (10.0, -(double) b64.indexOfChar (*q) / 20.0));
            };
            cv (c["bb"].toString(), pr.bb); cv (c["lo"].toString(), pr.lo);
            Alignment al;
            const auto chars = c["c"].toString();
            for (int i = 0; i < chars.length(); ++i)
            {
                al.chars.add (chars.substring (i, i + 1));
                al.starts.push_back ((double) (*c["s"].getArray())[i] / 1000.0);
                al.ends.push_back ((double) (*c["e"].getArray())[i] / 1000.0);
            }
            if (auto* seg = c["seg"].getArray()) for (auto& g : *seg) al.lineStarts.push_back ((int) (*g.getArray())[0]);
            auto words = mapWords (declaredWords (al), pr, 48000.0, (int) ((double) pr.bb.size() * pr.hop * 48000.0));
            juce::int64 sum = 0;
            for (auto& w : words) sum += (juce::int64) w.start / 48 + 3 * ((juce::int64) w.anchor / 48) + 7 * ((juce::int64) w.end / 48);
            std::cout << name << ": " << words.size() << " parole, somma di controllo " << sum << std::endl;
        }
    }
    // 3) SING: l'altezza di una voce finta (impulsi a 150 Hz) e una melodia canticchiata finta di otto note
    {
        const double sr = 48000.0;
        juce::AudioBuffer<float> v (1, (int) sr); v.clear();
        double ph = 0.0;
        for (int i = 0; i < v.getNumSamples(); ++i)
        {
            double x = 0.0;
            for (int k = 1; k <= 20; ++k) x += std::cos ((double) k * ph) / (double) k;
            v.setSample (0, i, (float) (0.15 * x * juce::jmin (1.0, (double) i / 480.0)));
            ph += juce::MathConstants<double>::twoPi * 150.0 / sr;
        }
        auto pm = analysePitch (v, sr);
        std::vector<float> f; for (float h : pm->f0) if (h > 0.0f) f.push_back (h);
        std::sort (f.begin(), f.end());
        const float med = f.empty() ? 0.0f : f[f.size() / 2];
        int marks = 0; for (auto& m : pm->marks) if (m.voiced) ++marks;
        std::cout << "voce finta a 150 Hz: letta a " << juce::String (med, 2) << " Hz, " << marks << " periodi trovati (attesi circa 150)" << std::endl;
        if (std::abs (med - 150.0f) > 0.8f || std::abs (marks - 150) > 12) { std::cout << "  DIVERSO DAL PREVISTO" << std::endl; ++bad; }

        const int notes[8] = { 50, 52, 53, 57, 55, 53, 52, 50 };
        const double beats[8] = { 0, 0.5, 1, 2, 2.5, 3, 4, 5 }, lens[8] = { 0.5, 0.5, 1, 0.5, 0.5, 1, 1, 2 };
        juce::AudioBuffer<float> hum (1, (int) (4.3 * sr)); hum.clear();
        for (int n = 0; n < 8; ++n)
        {
            const double hz = 440.0 * std::pow (2.0, (notes[n] - 69) / 12.0);
            const int a = (int) (0.2 * sr) + (int) (beats[n] * 0.5 * sr), len = (int) ((lens[n] * 0.5 - 0.03) * sr), cons = (int) (0.018 * sr);
            double p2 = 0.0;
            for (int i = cons; i < len; ++i)
            {
                const double xv = (double) (i - cons) / sr, dur = (double) len / sr;
                const double fq = hz * std::pow (2.0, (-0.6 * std::exp (-xv / 0.03) + 0.15 * std::sin (juce::MathConstants<double>::twoPi * 5.2 * xv) * juce::jmin (1.0, xv / 0.2)) / 12.0);
                const double env = juce::jmin (1.0, xv / 0.02) * juce::jmin (1.0, (dur - (double) i / sr) / 0.04);
                double x = 0.0;
                for (int k = 1; k <= juce::jmax (1, (int) (3000.0 / hz)); ++k) x += std::cos ((double) k * p2) / (double) (k * k) * (k == 1 ? 1.0 : 1.6);
                hum.setSample (0, a + i, (float) (0.35 * env * x));
                p2 += juce::MathConstants<double>::twoPi * fq / sr;
            }
        }
        juce::String rep;
        auto mel = melodyFromAudio (hum, sr, 120.0, 0, rep);
        int right = 0;
        if (mel != nullptr && mel->notes.size() == 8)
            for (size_t i = 0; i < 8; ++i) if (mel->notes[i].midi == notes[i] && std::abs (mel->notes[i].beat - beats[i]) < 0.01) ++right;
        std::cout << "melodia canticchiata finta: " << rep << "  note giuste e al posto giusto: " << right << " su 8" << std::endl;
        if (right != 8) { std::cout << "  DIVERSO DAL PREVISTO" << std::endl; ++bad; }
    }
    // 4) SPEED (0.6.3): una voce vera (LJ Speech, dominio pubblico) rallentata e accelerata dal motore, qui sul Mac.
    //    Deve durare quanto deve, e il soffio dentro le vocali non deve ripetersi uguale (il suono metallico).
    {
        juce::MemoryBlock mb; dir.getChildFile ("voce_vera.wav").loadFileAsData (mb);
        juce::String err;
        auto real = buildTake (mb, "wav", nullptr, "in being comparatively modern.", err);
        if (real == nullptr) { std::cout << "voce vera: non si carica (" << err << ")" << std::endl; ++bad; }
        else
        {
            ensureSing (*real);
            const double sr = 48000.0;
            auto play = [&] (float speedValue, bool plain)
            {
                Engine::plainStretch = plain;
                Engine e; e.prepare (sr); e.setTake (real.get());
                PlaySettings ps; ps.mode = modeOneShot; ps.human = 0.0f; ps.speed = speedValue;
                Transport tr; tr.bpm = 120.0; tr.playing = true;
                const int block = 256, total = (int) ((real->seconds() / (double) speedValue + 0.6) * sr);
                juce::AudioBuffer<float> out (1, total), buf (2, block); out.clear();
                for (int pos = 0; pos + block <= total; pos += block)
                {
                    buf.clear(); juce::MidiBuffer m;
                    if (pos == 0) m.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), 0);
                    tr.ppq = (double) pos / sr * 2.0;
                    e.process (buf, m, tr, ps);
                    out.copyFrom (0, pos, buf, 0, 0, block);
                }
                Engine::plainStretch = false;
                return out;
            };
            auto lastLoud = [&] (const juce::AudioBuffer<float>& b)
            {
                const float* d = b.getReadPointer (0);
                for (int i = b.getNumSamples() - 1; i >= 0; --i) if (std::abs (d[i]) > 0.01f) return (double) i / sr;
                return 0.0;
            };
            // quanta parte dei periodi è identica a quello prima (misurata sui segni dell'uscita)
            auto same = [&] (const juce::AudioBuffer<float>& b)
            {
                auto pm = analysePitch (b, sr, 60.0, 500.0);
                const float* d = b.getReadPointer (0);
                int eq = 0, all = 0;
                for (size_t k = 0; k + 2 < pm->marks.size(); ++k)
                {
                    const auto& m0 = pm->marks[k]; const auto& m1 = pm->marks[k + 1];
                    if (! (m0.voiced && m1.voiced && pm->marks[k + 2].voiced)) continue;
                    const int P = m1.pos - m0.pos;
                    if (P < 60 || P > 800 || m1.pos + P + 3 >= b.getNumSamples()) continue;
                    double best = -1.0;
                    for (int sh = -3; sh <= 3; ++sh)
                    {
                        double ab = 0, aa = 0, bb = 0;
                        for (int i = 0; i < P; ++i) { const double u = d[m0.pos + i], w = d[m1.pos + sh + i]; ab += u * w; aa += u * u; bb += w * w; }
                        if (aa > 1.0e-7 && bb > 1.0e-7) best = juce::jmax (best, ab / std::sqrt (aa * bb));
                    }
                    if (best < 0.0) continue;
                    ++all; if (best > 0.999) ++eq;
                }
                return all > 0 ? 100.0 * eq / all : 100.0;
            };
            auto n0 = play (1.0f, false), slow = play (0.6f, false), slowPlain = play (0.6f, true), fast = play (1.5f, false);
            const double endN = lastLoud (n0), endS = lastLoud (slow), endF = lastLoud (fast);
            const double sN = same (n0), sS = same (slow), sP = same (slowPlain);
            std::cout << "voce vera: naturale " << juce::String (endN, 3) << " s; al 60% " << juce::String (endS, 3) << " s (attesa " << juce::String (endN / 0.6, 3)
                      << "); al 150% " << juce::String (endF, 3) << " s (attesa " << juce::String (endN / 1.5, 3) << "). Periodi ripetuti uguali: naturale "
                      << juce::String (sN, 1) << "%, stretch semplice " << juce::String (sP, 1) << "%, stretch vero " << juce::String (sS, 1) << "%" << std::endl;
            if (std::abs (endS / (endN / 0.6) - 1.0) > 0.03 || std::abs (endF / (endN / 1.5) - 1.0) > 0.04 || sS > 0.5 * sP || sS > sN + 3.0)
            { std::cout << "  DIVERSO DAL PREVISTO" << std::endl; ++bad; }
        }
    }
    std::cout << (bad == 0 ? "CONTROLLO MAC: OK" : "CONTROLLO MAC: DA GUARDARE") << std::endl;
    return bad == 0 ? 0 : 1;
}
