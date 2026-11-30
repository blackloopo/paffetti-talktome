// TALKTOME – controllo breve da far girare sul Mac di GitHub: il decoder mp3 ha il ritardo atteso?
// e la mappa delle parole dà gli stessi numeri che dà su Linux?
#include "../Source/Takes.h"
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
    std::cout << (bad == 0 ? "CONTROLLO MAC: OK" : "CONTROLLO MAC: DA GUARDARE") << std::endl;
    return bad == 0 ? 0 : 1;
}
