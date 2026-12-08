// Test hors DAW : chaque substance traite 6 s de mélodie dans 3 configurations,
// on vérifie stabilité, crêtes et volume. --snap <dossier> : captures de l'interface.
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <atomic>
#include <complex>
#include <cstdlib>
#include <new>

//==============================================================================
// 2.0 (P0.1) : compteur d'allocations. Actif seulement sur le fil qui appelle processBlock, et
// seulement pendant processBlock, dans le test "ALLOCATIONS" (les autres fils de JUCE, comme le
// minuteur, ne sont pas comptés). operator new est compté sur toutes les plateformes ;
// malloc / calloc / realloc en plus sous Linux (JUCE HeapBlock passe par malloc).
static thread_local bool gCountAllocs = false;
static std::atomic<long> gAllocs { 0 };
static inline void countAlloc() noexcept { if (gCountAllocs) gAllocs.fetch_add (1, std::memory_order_relaxed); }

void* operator new (std::size_t n) { countAlloc(); if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { countAlloc(); if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new (std::size_t n, const std::nothrow_t&) noexcept { countAlloc(); return std::malloc (n ? n : 1); }
void* operator new[] (std::size_t n, const std::nothrow_t&) noexcept { countAlloc(); return std::malloc (n ? n : 1); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

#if defined (__linux__) && defined (__GLIBC__)
extern "C"
{
    void* __libc_malloc (size_t);
    void* __libc_calloc (size_t, size_t);
    void* __libc_realloc (void*, size_t);
    void* malloc (size_t n) { countAlloc(); return __libc_malloc (n); }
    void* calloc (size_t a, size_t b) { countAlloc(); return __libc_calloc (a, b); }
    void* realloc (void* p, size_t n) { countAlloc(); return __libc_realloc (p, n); }
}
#endif

static void setP (HitrProcessor& p, const char* id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static void snapshot (juce::Component& c, const juce::File& f)
{
    for (int i = 0; i < 30; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
    auto img = c.createComponentSnapshot (c.getLocalBounds());
    f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat().writeImageToStream (img, out);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;

    if (argc > 2 && juce::String (argv[1]) == "--snap")
    {
        juce::File dir (juce::String::fromUTF8 (argv[2]));
        dir.createDirectory();
        HitrProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        p.prepareToPlay (48000.0, 512);
        p.outputLevel.store (0.15f);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* he = dynamic_cast<HitrEditor*> (ed.get());
        for (int m = 0; m < hitr::numModes; ++m)
        {
            setP (p, "mode", (float) m);
            snapshot (*ed, dir.getChildFile (juce::String (m + 1).paddedLeft ('0', 2) + ".png"));
        }
        // mélange + pages
        setP (p, "mode", 2.f); setP (p, "mode2", 6.f); setP (p, "blend2", 0.7f); setP (p, "mode3", 17.f);
        setP (p, "heat", 0.6f); setP (p, "thermType", 2.f);
        for (int pg = 0; pg < 4; ++pg) { he->setPage (pg); snapshot (*ed, dir.getChildFile ("page" + juce::String (pg) + ".png")); }
        he->setPage (0);
        setP (p, "overdose", 1.f);
        snapshot (*ed, dir.getChildFile ("overdose.png"));
        setP (p, "overdose", 0.f); setP (p, "sobriety", 1.f);
        snapshot (*ed, dir.getChildFile ("sobriete.png"));
        setP (p, "sobriety", 0.f);
        he->showPresetBrowser (true);
        snapshot (*ed, dir.getChildFile ("presets.png"));
        return 0;
    }

    const double sr = 48000.0;
    const int block = 512, seconds = 6;
    const float notes[] = { 440.f, 523.25f, 659.25f, 587.33f, 493.88f, 392.f, 440.f, 329.63f };

    // 2.0 : signal de mesure commun (mélodie à -6 dBFS + basse à 80 Hz, pour solliciter grave et aigu)
    auto fillMelody = [&] (juce::AudioBuffer<float>& b, int pos, double& ph, double& phB)
    {
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const int nIdx = ((pos + i) / (int) (sr / 4)) % 8;
            ph += notes[nIdx] / sr; phB += 80.0 / sr;
            const float s = 0.35f * (float) std::sin (juce::MathConstants<double>::twoPi * ph)
                          + 0.15f * (float) std::sin (juce::MathConstants<double>::twoPi * phB);
            b.setSample (0, i, s); b.setSample (1, i, s);
        }
    };

    // --render <dossier> : 6 s de chaque substance (dose 100 %), en WAV 32 bits flottants, pour comparer
    // deux versions (avant / après une correction DSP). Rien n'est vérifié ici.
    if (argc > 2 && juce::String (argv[1]) == "--render")
    {
        juce::File dir (juce::String::fromUTF8 (argv[2]));
        dir.createDirectory();
        for (int m = 0; m < hitr::numModes; ++m)
        {
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            setP (p, "mode", (float) m);
            setP (p, "dose", 1.0f);
            p.prepareToPlay (sr, block);
            juce::AudioBuffer<float> all (2, (int) sr * seconds), buf (2, block);
            juce::MidiBuffer midi;
            double ph = 0.0, phB = 0.0;
            for (int pos = 0; pos + block <= all.getNumSamples(); pos += block)
            {
                fillMelody (buf, pos, ph, phB);
                p.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, block);
            }
            auto f = dir.getChildFile (juce::String (m + 1).paddedLeft ('0', 2) + ".wav");
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 32, {}, 0));
            if (w != nullptr) w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        }
        // transitions.wav : 12 s, changement de substance toutes les 2 s entre des réglages de grave /
        // aigu très différents (KÉTAMINE grave -3 dB, CANNABIS grave +4 / aigu -2, 3-MMC aigu +5)
        {
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            setP (p, "dose", 1.0f);
            p.prepareToPlay (sr, block);
            const int seq[] = { 1, 0, 23, 1, 0, 23 };
            juce::AudioBuffer<float> all (2, (int) sr * 12), buf (2, block);
            juce::MidiBuffer midi;
            double ph = 0.0, phB = 0.0;
            for (int pos = 0; pos + block <= all.getNumSamples(); pos += block)
            {
                setP (p, "mode", (float) seq[juce::jlimit (0, 5, pos / ((int) sr * 2))]);
                fillMelody (buf, pos, ph, phB);
                p.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, block);
            }
            auto f = dir.getChildFile ("transitions.wav");
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 32, {}, 0));
            if (w != nullptr) w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        }
        return 0;
    }
    // --p02render <dossier> : 2.0 (P0.2) rendus déterministes du master (THERMAL FUZZ, FATTEN, CLIP +6 SOFT, BODY)
    // dans chaque mode, et un rendu avec changements de mode pendant la lecture. Uniquement setP / processBlock :
    // compile aussi avec l'ancienne version (-DHITR_OLD) pour comparer avant / après.
    if (argc > 2 && juce::String (argv[1]) == "--p02render")
    {
        juce::File dir (juce::String::fromUTF8 (argv[2]));
        dir.createDirectory();
        auto master = [] (HitrProcessor& p)
        {
            setP (p, "mode", 42.f); setP (p, "dose", 0.f); setP (p, "grain", 0.f);
            setP (p, "heat", 0.6f); setP (p, "thermType", 1.f); setP (p, "fatten", 0.5f);
            setP (p, "clip", 6.f); setP (p, "clipShape", 1.f); setP (p, "body", 1.f);
        };
        auto write = [&] (const juce::AudioBuffer<float>& all, const juce::String& name)
        {
            auto f = dir.getChildFile (name);
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 32, {}, 0));
            if (w != nullptr) w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        };
        const char* names[5] = { "master_x1.wav", "master_x2.wav", "master_x4.wav", "master_x8.wav", "master_nolatency.wav" };
        for (int path = 0; path < 5; ++path)
        {
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            master (p);
            if (path == 4) setP (p, "noLatency", 1.f); else setP (p, "os", (float) path);
            p.prepareToPlay (sr, block);
            juce::AudioBuffer<float> all (2, (int) sr * seconds), buf (2, block);
            juce::MidiBuffer midi;
            double ph = 0.0, phB = 0.0;
            for (int pos = 0; pos + block <= all.getNumSamples(); pos += block)
            {
                fillMelody (buf, pos, ph, phB);
                p.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, block);
            }
            write (all, names[path]);
        }
        // changements_de_mode.wav : 12 s ; x1 x2 x4 x8 x4 x2 x1 (une seconde chacun), x1 jusqu'à 8 s,
        // NO LATENCY de 8 à 10 s, puis x1
        {
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            master (p);
            setP (p, "os", 0.f);
            p.prepareToPlay (sr, block);
            juce::AudioBuffer<float> all (2, (int) sr * 12), buf (2, block);
            juce::MidiBuffer midi;
            double ph = 0.0, phB = 0.0;
            const int seq[7] = { 0, 1, 2, 3, 2, 1, 0 };
            for (int pos = 0; pos + block <= all.getNumSamples(); pos += block)
            {
                const int sec = pos / (int) sr;
                if (sec < 7) { setP (p, "noLatency", 0.f); setP (p, "os", (float) seq[sec]); }
                else if (sec >= 8 && sec < 10) setP (p, "noLatency", 1.f);
                else setP (p, "noLatency", 0.f);
                fillMelody (buf, pos, ph, phB);
                p.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, block);
            }
            write (all, "changements_de_mode.wav");
        }
        // changements_de_mode_sinus.wav : même séquence, master neutre et sinus pur 220 Hz à -12 dBFS
        // (tout clic ou trou devient visible une fois le sinus retiré)
        {
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            setP (p, "mode", 42.f); setP (p, "dose", 0.f); setP (p, "grain", 0.f);
            setP (p, "os", 0.f);
            p.prepareToPlay (sr, block);
            juce::AudioBuffer<float> all (2, (int) sr * 12), buf (2, block);
            juce::MidiBuffer midi;
            const int seq[7] = { 0, 1, 2, 3, 2, 1, 0 };
            for (int pos = 0; pos + block <= all.getNumSamples(); pos += block)
            {
                const int sec = pos / (int) sr;
                if (sec < 7) { setP (p, "noLatency", 0.f); setP (p, "os", (float) seq[sec]); }
                else if (sec >= 8 && sec < 10) setP (p, "noLatency", 1.f);
                else setP (p, "noLatency", 0.f);
                for (int i = 0; i < block; ++i)
                {
                    const float v = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * 220.0 * (pos + i) / sr);
                    buf.setSample (0, i, v); buf.setSample (1, i, v);
                }
                p.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, block);
            }
            write (all, "changements_de_mode_sinus.wav");
        }
        return 0;
    }

    // --p04render <dossier> : 2.0 (P0.4) écoute avant / après de la protection de sortie (48 kHz, 6 s, mélodie)
    // substance 9 à dose 100 % avec OUTPUT +6 dB (x2 par défaut, puis NO LATENCY). Compile aussi avec -DHITR_OLD.
    if (argc > 2 && juce::String (argv[1]) == "--p04render")
    {
        juce::File dir (juce::String::fromUTF8 (argv[2]));
        dir.createDirectory();
        for (int nl = 0; nl < 2; ++nl)
        {
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            setP (p, "mode", 8.f); setP (p, "dose", 1.f); setP (p, "output", 6.f);
            if (nl) setP (p, "noLatency", 1.f);
            p.prepareToPlay (sr, block);
            juce::AudioBuffer<float> all (2, (int) sr * seconds), buf (2, block);
            juce::MidiBuffer midi;
            double ph = 0.0, phB = 0.0;
            for (int pos = 0; pos + block <= all.getNumSamples(); pos += block)
            {
                fillMelody (buf, pos, ph, phB);
                p.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c) all.copyFrom (c, pos, buf, c, 0, block);
            }
            auto f = dir.getChildFile (nl ? "substance9_output+6_nolatency.wav" : "substance9_output+6_x2.wav");
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (new juce::FileOutputStream (f), sr, 2, 32, {}, 0));
            if (w != nullptr) w->writeFromAudioSampleBuffer (all, 0, all.getNumSamples());
        }
        return 0;
    }

    // 2.0 (P0.3) : --slots-save <fichier> écrit un projet à 4 slots (actif : C) ; --state-load <fichier> le
    // relit et affiche les réglages actifs. --state-load compile aussi avec l'ancienne version (-DHITR_OLD) :
    // sert à vérifier qu'une 1.2.3 relit un projet 2.0 sans se tromper de réglages.
    if (argc > 2 && juce::String (argv[1]) == "--slots-save")
    {
        HitrProcessor p;
        p.setPlayConfigDetails (2, 2, sr, block);
        p.prepareToPlay (sr, block);
        const float modes[4] = { 3.f, 10.f, 27.f, 44.f }, doses[4] = { 0.2f, 0.4f, 0.6f, 0.8f };
        for (int k : { 0, 1, 3, 2 }) { p.selectSlot (k); setP (p, "mode", modes[k]); setP (p, "dose", doses[k]); }
        juce::MemoryBlock mb;
        p.getStateInformation (mb);
        juce::File (juce::String::fromUTF8 (argv[2])).replaceWithData (mb.getData(), mb.getSize());
        return 0;
    }
    if (argc > 2 && juce::String (argv[1]) == "--state-load")
    {
        juce::MemoryBlock mb;
        juce::File (juce::String::fromUTF8 (argv[2])).loadFileAsData (mb);
        HitrProcessor p;
        p.setPlayConfigDetails (2, 2, sr, block);
        p.setStateInformation (mb.getData(), (int) mb.getSize());
        p.prepareToPlay (sr, block);
        std::printf ("mode %g dose %g slot actif %d\n", p.apvts.getRawParameterValue ("mode")->load(),
                     p.apvts.getRawParameterValue ("dose")->load(), p.getABSlot());
        return 0;
    }

    int failures = 0;
    const char* titles[] = { "== Réglages par défaut (BPM)",
                             "== Extrêmes : MS, FREEZE, GRAIN 100%, WIDTH 200%, GAMME LIBRE",
                             "== Mélange 3 couches + OVERDOSE + THERMAL + FATTENER + OTT + CLIP +6 + BODY + x4 + AUTO GAIN" };

    for (int config = 0; config < 3; ++config)
    {
        std::printf ("%s%s\n", config ? "\n" : "", titles[config]);
        for (int m = 0; m < hitr::numModes; ++m)
        {
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            setP (p, "mode", (float) m);
            setP (p, "dose", 1.0f);
            if (config == 1)
            {
                setP (p, "sync", 0.f); setP (p, "grain", 1.f); setP (p, "width", 2.f); setP (p, "transpose", 1.f);
                setP (p, "gsize", 4.f); setP (p, "gdens", 4.f);
            }
            if (config == 2)
            {
                setP (p, "mode2", (float) ((m + 7) % hitr::numModes + 1)); setP (p, "blend2", 0.8f);
                setP (p, "mode3", (float) ((m + 23) % hitr::numModes + 1)); setP (p, "blend3", 0.6f);
                setP (p, "overdose", 1.f); setP (p, "heat", 0.7f); setP (p, "thermType", (float) (m % 6));
                setP (p, "thermMove", 0.8f); setP (p, "fatten", 0.4f); setP (p, "ott", 0.5f);
                setP (p, "clip", 6.f); setP (p, "clipShape", 1.f); setP (p, "body", 1.f); setP (p, "os", 2.f);
                setP (p, "autoGain", 1.f); setP (p, "tone", 3.f); setP (p, "widthFreq", 300.f);
            }
            p.prepareToPlay (sr, block);

            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            double phase = 0.0, inE = 0.0, outE = 0.0;
            float peak = 0.f;
            bool bad = false;
            const int total = (int) (sr * seconds);
            for (int pos = 0; pos < total; pos += block)
            {
                if (config == 1 && pos >= (int) (sr * 1.5) && pos < (int) (sr * 1.5) + block)
                    setP (p, "freeze", 1.f);
                for (int i = 0; i < block; ++i)
                {
                    const int nIdx = ((pos + i) / (int) (sr / 4)) % 8;
                    phase += notes[nIdx] / sr;
                    const float s = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * phase);
                    buf.setSample (0, i, s); buf.setSample (1, i, s);
                    if (pos > sr * 1.5) inE += s * s;
                }
                p.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < block; ++i)
                    {
                        const float v = buf.getSample (c, i);
                        if (! std::isfinite (v)) bad = true;
                        peak = juce::jmax (peak, std::abs (v));
                        if (pos > sr * 1.5) outE += 0.5 * v * v;
                    }
            }
            const double gainDb = 10.0 * std::log10 ((outE + 1e-12) / (inE + 1e-12));
            const bool holes = hitr::modes()[(size_t) m].values[hitr::DROPOUT] > 0.0f || config == 2;
            const double floorDb = (holes ? -9.0 : -4.0) - (config == 1 ? 1.5 : 0.0);
            const bool ok = ! bad && peak <= 1.0f && gainDb < 4.0 && gainDb > floorDb;
            if (! ok) ++failures;
            std::printf ("%2d %-10s peak %.2f  gain %+6.1f dB  %s\n", m + 1, hitr::modes()[(size_t) m].shortName, peak, gainDb, ok ? "OK" : "PROBLEME");
        }
    }

    // SOBRIÉTÉ : la sortie doit être le signal d'origine (retardé de la latence)
    {
        HitrProcessor p;
        p.setPlayConfigDetails (2, 2, sr, block);
        setP (p, "sobriety", 1.f);
        p.prepareToPlay (sr, block);
        const int lat = p.getLatencySamples();
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        std::vector<float> in, out;
        juce::Random rnd (1);
        for (int b = 0; b < 40; ++b)
        {
            for (int i = 0; i < block; ++i) { const float s = rnd.nextFloat() * 0.5f - 0.25f; buf.setSample (0, i, s); buf.setSample (1, i, s); in.push_back (s); }
            p.processBlock (buf, midi);
            for (int i = 0; i < block; ++i) out.push_back (buf.getSample (0, i));
        }
        double err = 0;
        for (size_t i = (size_t) block * 10; i < out.size(); ++i) err = juce::jmax (err, (double) std::abs (out[i] - in[i - (size_t) lat]));
        const bool ok = err < 1.0e-5;
        if (! ok) ++failures;
        std::printf ("\nSOBRIÉTÉ (bypass) : latence %d éch., écart max %.2e  %s\n", lat, err, ok ? "OK" : "PROBLEME");
    }

    // 1.2.2 : THERMAL / FATTEN — pas de pic à l'activation, volume stable, montée douce
    {
        std::printf ("\n");
        // joue 3 s de mélodie à -12 dBFS ; "change" est appliqué à 1,5 s ; renvoie crête avant / après et RMS avant / après
        auto run = [&] (std::function<void (HitrProcessor&)> before, std::function<void (HitrProcessor&)> change,
                        float& pkBefore, float& pkAfter, double& rmsBefore, double& rmsAfter)
        {
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            setP (p, "mode", 42.f); setP (p, "dose", 0.f); setP (p, "grain", 0.f);   // CBD à dose 0 : on n'entend que le master
            before (p);
            p.prepareToPlay (sr, block);
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            double ph = 0, eB = 0, eA = 0; long nB = 0, nA = 0;
            pkBefore = pkAfter = 0.f;
            for (int pos = 0; pos < (int) (sr * 3.0); pos += block)
            {
                if (pos >= (int) (sr * 1.5) && pos < (int) (sr * 1.5) + block) change (p);
                for (int i = 0; i < block; ++i)
                {
                    ph += notes[((pos + i) / (int) (sr / 4)) % 8] / sr;
                    const float s = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * ph);
                    buf.setSample (0, i, s); buf.setSample (1, i, s);
                }
                p.processBlock (buf, midi);
                for (int i = 0; i < block; ++i)
                {
                    const float v = buf.getSample (0, i);
                    const int t = pos + i;
                    if (t > (int) (sr * 0.8) && t < (int) (sr * 1.5)) { pkBefore = juce::jmax (pkBefore, std::abs (v)); eB += v * v; ++nB; }
                    if (t >= (int) (sr * 1.5) && t < (int) (sr * 1.8)) pkAfter = juce::jmax (pkAfter, std::abs (v));
                    if (t > (int) (sr * 2.2)) { eA += v * v; ++nA; }
                }
            }
            rmsBefore = std::sqrt (eB / juce::jmax (1L, nB)); rmsAfter = std::sqrt (eA / juce::jmax (1L, nA));
        };
        auto db = [] (double a, double b) { return 20.0 * std::log10 ((a + 1e-12) / (b + 1e-12)); };

        for (int type = 0; type < 6; ++type)
        {
            float pb, pa; double rb, ra;
            run ([] (HitrProcessor&) {}, [type] (HitrProcessor& p) { setP (p, "thermType", (float) type); setP (p, "heat", 0.8f); }, pb, pa, rb, ra);
            const double peakJump = db (pa, pb), level = db (ra, rb);
            const bool ok = peakJump < 1.5 && std::abs (level) < 3.0;   // crête tenue à +1,5 dB max
            if (! ok) ++failures;
            std::printf ("THERMAL %-8s activé à 80 %% : pic %+5.1f dB, volume %+5.1f dB  %s\n",
                         HitrProcessor::thermalTypeNames()[type].toRawUTF8(), peakJump, level, ok ? "OK" : "PROBLEME");
        }
        {
            // HEAT à 15 % : doit rester discret (écart au son propre bien en dessous du signal)
            HitrProcessor a, b;
            for (auto* p : { &a, &b }) { p->setPlayConfigDetails (2, 2, sr, block); setP (*p, "mode", 42.f); setP (*p, "dose", 0.f); setP (*p, "grain", 0.f); setP (*p, "thermType", 1.f); }
            setP (b, "heat", 0.15f);
            a.prepareToPlay (sr, block); b.prepareToPlay (sr, block);
            juce::AudioBuffer<float> ba (2, block), bb (2, block);
            juce::MidiBuffer midi;
            double ph = 0, eSig = 0, eDiff = 0;
            for (int pos = 0; pos < (int) (sr * 2.0); pos += block)
            {
                for (int i = 0; i < block; ++i)
                {
                    ph += notes[((pos + i) / (int) (sr / 4)) % 8] / sr;
                    const float s = 0.25f * (float) std::sin (juce::MathConstants<double>::twoPi * ph);
                    ba.setSample (0, i, s); ba.setSample (1, i, s); bb.setSample (0, i, s); bb.setSample (1, i, s);
                }
                a.processBlock (ba, midi); b.processBlock (bb, midi);
                if (pos > sr * 0.5)
                    for (int i = 0; i < block; ++i) { const float x = ba.getSample (0, i), y = bb.getSample (0, i); eSig += x * x; eDiff += (y - x) * (y - x); }
            }
            const double rel = 10.0 * std::log10 ((eDiff + 1e-12) / (eSig + 1e-12));
            const bool ok = rel < -14.0;
            if (! ok) ++failures;
            std::printf ("THERMAL FUZZ à 15 %% : distorsion ajoutée %.1f dB sous le signal  %s\n", rel, ok ? "OK (montée douce)" : "PROBLEME");
        }
        {
            float pb, pa; double rb, ra;
            run ([] (HitrProcessor&) {}, [] (HitrProcessor& p) { setP (p, "fatten", 1.f); }, pb, pa, rb, ra);
            const double level = db (ra, rb), peakJump = db (pa, pb);
            const bool ok = level < 2.5 && peakJump < 4.0;
            if (! ok) ++failures;
            std::printf ("FATTEN 0 -> 100 %% : volume %+5.1f dB, pic %+5.1f dB  %s\n", level, peakJump, ok ? "OK" : "PROBLEME");
        }
        {
            // LINK : IN +4 dB -> CLIPPER -4 dB (et RESET remet tout)
            HitrProcessor p;
            // (on appelle la logique de LINK directement : sur un serveur sans écran, les minuteurs ne tournent pas)
            setP (p, "link", 1.f);
            p.linkTick();
            setP (p, "in", 4.f);
            p.linkTick();
            const float clipAfter = p.apvts.getRawParameterValue ("clip")->load();
            setP (p, "clip", 2.f);
            p.linkTick();
            const float inAfter = p.apvts.getRawParameterValue ("in")->load();
            const bool okLink = std::abs (clipAfter + 4.f) < 0.05f && std::abs (inAfter - (4.f - 6.f)) < 0.05f;
            if (! okLink) ++failures;
            std::printf ("LINK : IN +4 -> CLIPPER %+.1f dB ; CLIPPER -4 -> +2 -> IN %+.1f dB  %s\n", clipAfter, inAfter, okLink ? "OK" : "PROBLEME");
            setP (p, "heat", 0.7f); setP (p, "mode2", 5.f); setP (p, "sobriety", 1.f);
            p.resetAll();
            const bool okReset = p.apvts.getRawParameterValue ("heat")->load() == 0.f && p.apvts.getRawParameterValue ("in")->load() == 0.f
                                 && p.apvts.getRawParameterValue ("mode2")->load() == 0.f && p.apvts.getRawParameterValue ("sobriety")->load() > 0.5f;
            if (! okReset) ++failures;
            std::printf ("RESET : tout par défaut, SOBRIÉTÉ gardée  %s\n", okReset ? "OK" : "PROBLEME");
            // RESET d'onglet : THERMAL seul
            setP (p, "heat", 0.6f); setP (p, "thermType", 3.f); setP (p, "fatten", 0.5f); setP (p, "grain", 0.9f);
            p.resetPage (1);
            const bool okPage = p.apvts.getRawParameterValue ("heat")->load() == 0.f && p.apvts.getRawParameterValue ("thermType")->load() == 0.f
                                && std::abs (p.apvts.getRawParameterValue ("fatten")->load() - 0.5f) < 1e-4f
                                && std::abs (p.apvts.getRawParameterValue ("grain")->load() - 0.9f) < 1e-4f;
            if (! okPage) ++failures;
            std::printf ("RESET onglet THERMAL : THERMAL remis à zéro, les autres onglets intacts  %s\n", okPage ? "OK" : "PROBLEME");
        }
    }

    // COMPATIBILITÉ : un projet sauvé en 1.0 ou 1.1 doit se rouvrir à l'identique
    {
        auto check = [&] (const char* label, const char* xmlText, std::initializer_list<std::pair<const char*, float>> expect)
        {
            auto xml = juce::parseXML (juce::String (xmlText));
            juce::MemoryBlock mb;
            juce::AudioProcessor::copyXmlToBinary (*xml, mb);
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            p.setStateInformation (mb.getData(), (int) mb.getSize());
            p.prepareToPlay (sr, block);
            bool ok = true;
            for (auto& [id, v] : expect)
            {
                const float got = p.apvts.getRawParameterValue (id)->load();
                if (std::abs (got - v) > 1.0e-4f) { ok = false; std::printf ("   %s : %g au lieu de %g\n", id, got, v); }
            }
            // et ça doit sonner sans souci
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            for (int b = 0; b < 100; ++b)
            {
                for (int i = 0; i < block; ++i) { const float s = 0.4f * std::sin ((float) (b * block + i) * 0.05f); buf.setSample (0, i, s); buf.setSample (1, i, s); }
                p.processBlock (buf, midi);
                for (int i = 0; i < block; ++i) if (! std::isfinite (buf.getSample (0, i))) ok = false;
            }
            if (! ok) ++failures;
            std::printf ("Projet %s : %s\n", label, ok ? "OK" : "PROBLEME");
        };
        std::printf ("\n");
        // état tel que l'écrivait la 1.0 (5 paramètres)
        check ("1.0 (Salvia, dose 45 %, mix 80 %)",
               "<HITR><PARAM id=\"mode\" value=\"16\"/><PARAM id=\"dose\" value=\"0.45\"/><PARAM id=\"mix\" value=\"0.8\"/>"
               "<PARAM id=\"trip\" value=\"1.5\"/><PARAM id=\"output\" value=\"-3\"/></HITR>",
               { { "mode", 16.f }, { "dose", 0.45f }, { "mix", 0.8f }, { "trip", 1.5f }, { "output", -3.f },
                 { "mode2", 0.f }, { "heat", 0.f }, { "clip", 0.f }, { "sobriety", 0.f }, { "overdose", 0.f },
                 { "width", 1.f }, { "grain", 0.5f }, { "sync", 1.f }, { "transpose", 0.f } });
        // état tel que l'écrivait la 1.1
        check ("1.1 (DXM, MS 420 ms, freeze, width 150 %)",
               "<HITR><PARAM id=\"mode\" value=\"24\"/><PARAM id=\"dose\" value=\"0.9\"/><PARAM id=\"mix\" value=\"1\"/>"
               "<PARAM id=\"trip\" value=\"1\"/><PARAM id=\"output\" value=\"0\"/><PARAM id=\"width\" value=\"1.5\"/>"
               "<PARAM id=\"grain\" value=\"0.7\"/><PARAM id=\"gsize\" value=\"2\"/><PARAM id=\"gdens\" value=\"1\"/>"
               "<PARAM id=\"freeze\" value=\"1\"/><PARAM id=\"sync\" value=\"0\"/><PARAM id=\"division\" value=\"6\"/>"
               "<PARAM id=\"delayms\" value=\"420\"/><PARAM id=\"transpose\" value=\"1\"/></HITR>",
               { { "mode", 24.f }, { "dose", 0.9f }, { "width", 1.5f }, { "grain", 0.7f }, { "gsize", 2.f }, { "freeze", 1.f },
                 { "sync", 0.f }, { "division", 6.f }, { "delayms", 420.f }, { "transpose", 1.f },
                 { "mode2", 0.f }, { "heat", 0.f }, { "fatten", 0.f }, { "ott", 0.f }, { "sobriety", 0.f } });
    }

    // 2.0 (P0.1) : shelfs grave / aigu. Le nouveau filtre (gdsp::Shelf, double, sans allocation) doit avoir
    // la même réponse que l'ancien (juce::dsp::IIR makeLowShelf / makeHighShelf), et des transitions
    // plus propres : on compare les deux à une référence idéale (coefficients recalculés à chaque échantillon).
    {
        std::printf ("\n");
        double worstResp = 0.0;
        for (const double rate : { 44100.0, 48000.0, 96000.0 })
            for (int low = 0; low < 2; ++low)
                for (int gdb = -12; gdb <= 12; ++gdb)
                {
                    const double f0 = low ? 160.0 : 7000.0;
                    auto jc = low ? juce::dsp::IIR::Coefficients<double>::makeLowShelf (rate, f0, 0.7, juce::Decibels::decibelsToGain ((double) gdb))
                                  : juce::dsp::IIR::Coefficients<double>::makeHighShelf (rate, f0, 0.7, juce::Decibels::decibelsToGain ((double) gdb));
                    gdsp::Shelf sh; sh.prepare (rate, f0, 0.7, low == 1); sh.setGainDb ((double) gdb);
                    for (int k = 0; k < 200; ++k)
                    {
                        const double f = 20.0 * std::pow (1000.0, (double) k / 199.0);
                        if (f >= rate * 0.49) break;
                        const double mj = jc->getMagnitudeForFrequency (f, rate);
                        const auto& b = sh.ch[0];
                        const std::complex<double> z = std::polar (1.0, -juce::MathConstants<double>::twoPi * f / rate);
                        const auto h = (b.b0 + b.b1 * z + b.b2 * z * z) / (1.0 + b.a1 * z + b.a2 * z * z);
                        worstResp = juce::jmax (worstResp, std::abs (juce::Decibels::gainToDecibels (std::abs (h)) - juce::Decibels::gainToDecibels (mj)));
                    }
                }
        const bool okResp = worstResp < 0.001;
        if (! okResp) ++failures;
        std::printf ("SHELFS grave 160 Hz / aigu 7 kHz : ecart de reponse max avec l'ancien filtre %.6f dB (44,1 / 48 / 96 kHz, -12..+12 dB)  %s\n",
                     worstResp, okResp ? "OK" : "PROBLEME");

        // transitions : BASS 0 -> +6 dB et AIR 0 -> -6 dB à 0,5 s, retour à 0 à 1,5 s (lissage des substances : 0,3 s)
        const double rate = 48000.0;
        const int n = block, total = (int) (rate * 2.5);
        juce::dsp::IIR::Filter<float> oldF[2];
        gdsp::Shelf newF[2], ideal[2];
        const double f0[2] = { 160.0, 7000.0 };
        for (int k = 0; k < 2; ++k)
        {
            newF[k].prepare (rate, f0[k], 0.7, k == 0); ideal[k].prepare (rate, f0[k], 0.7, k == 0);
            oldF[k].coefficients = k == 0 ? juce::dsp::IIR::Coefficients<float>::makeLowShelf (rate, 160.f, 0.7f, 1.f)
                                          : juce::dsp::IIR::Coefficients<float>::makeHighShelf (rate, 7000.f, 0.7f, 1.f);
        }
        double cur[2] = { 0, 0 }, live[2] = { 0, 0 }, last[2] = { 0, 0 };
        double maxOld = 0, maxNew = 0, sqOld = 0, sqNew = 0;
        for (int pos = 0; pos < total; pos += n)
        {
            const double t = (double) pos / rate;
            const double target[2] = { (t >= 0.5 && t < 1.5) ? 6.0 : 0.0, (t >= 0.5 && t < 1.5) ? -6.0 : 0.0 };
            const double kk = 1.0 - std::exp (-(double) n / (0.3 * rate));
            double step[2];
            for (int k = 0; k < 2; ++k)
            {
                cur[k] += (target[k] - cur[k]) * kk;
                step[k] = (cur[k] - live[k]) / (double) n;
                if (std::abs (cur[k] - last[k]) > 0.05)   // ancien code : nouveaux coefficients (allocation) au-delà de 0,05 dB
                {
                    last[k] = cur[k];
                    oldF[k].coefficients = k == 0 ? juce::dsp::IIR::Coefficients<float>::makeLowShelf (rate, 160.f, 0.7f, juce::Decibels::decibelsToGain ((float) last[k]))
                                                  : juce::dsp::IIR::Coefficients<float>::makeHighShelf (rate, 7000.f, 0.7f, juce::Decibels::decibelsToGain ((float) last[k]));
                }
            }
            for (int i = 0; i < n; ++i)
            {
                const double x = 0.3 * std::sin (juce::MathConstants<double>::twoPi * 80.0 * (pos + i) / rate)
                               + 0.3 * std::sin (juce::MathConstants<double>::twoPi * 9000.0 * (pos + i) / rate);
                double yo = x, yn = x, yi = x;
                for (int k = 0; k < 2; ++k)
                {
                    live[k] += step[k];
                    if ((i & 15) == 0) newF[k].setGainDb (live[k]);
                    ideal[k].setGainDb (live[k]);
                    yo = oldF[k].processSample ((float) yo);
                    yn = newF[k].process (0, yn);
                    yi = ideal[k].process (0, yi);
                }
                maxOld = juce::jmax (maxOld, std::abs (yo - yi)); sqOld += (yo - yi) * (yo - yi);
                maxNew = juce::jmax (maxNew, std::abs (yn - yi)); sqNew += (yn - yi) * (yn - yi);
            }
        }
        auto dbfs = [] (double v) { return juce::Decibels::gainToDecibels (v, -200.0); };
        const bool okTr = maxNew <= maxOld;
        if (! okTr) ++failures;
        std::printf ("SHELFS transitions (ecart a la reference ideale) : ancien crete %.1f dBFS / RMS %.1f dBFS ; nouveau crete %.1f dBFS / RMS %.1f dBFS  %s\n",
                     dbfs (maxOld), dbfs (std::sqrt (sqOld / total)), dbfs (maxNew), dbfs (std::sqrt (sqNew / total)), okTr ? "OK" : "PROBLEME");
    }

    // 2.0 (P0.1) : AUCUNE allocation sur le fil audio pendant les changements de substance,
    // de mélange, de DOSE / OVERDOSE et de TONE LOW / AIR (44,1 / 48 / 96 kHz)
    {
        std::printf ("\n");
        struct Scene { const char* name; std::function<void (HitrProcessor&, int)> change; };
        const Scene scenes[] = {
            { "stable (aucun changement)",          [] (HitrProcessor&, int) {} },
            { "changement de substance / 12 blocs", [] (HitrProcessor& p, int b) { if (b % 12 == 0) setP (p, "mode", (float) ((b / 12) % hitr::numModes)); } },
            { "melange : couches et dosages",       [] (HitrProcessor& p, int b) { if (b % 10 == 0) { setP (p, "mode2", (float) ((b / 10) % 51)); setP (p, "mode3", (float) ((b / 10 + 17) % 51));
                                                                                                         setP (p, "blend2", (float) ((b / 10) % 11) / 10.f); } } },
            { "DOSE et OVERDOSE",                   [] (HitrProcessor& p, int b) { setP (p, "dose", (float) (b % 40) / 40.f); if (b % 30 == 0) setP (p, "overdose", (float) ((b / 30) % 2)); } },
            { "TONE LOW / AIR",                     [] (HitrProcessor& p, int b) { setP (p, "toneLow", -6.f + (float) (b % 25) * 0.5f); setP (p, "toneAir", 6.f - (float) (b % 25) * 0.5f); } },
            { "x1/x2/x4/x8 et NO LATENCY (P0.2)",   [] (HitrProcessor& p, int b) { if (b % 9 == 0) setP (p, "os", (float) ((b / 9) % 4));
                                                                                     if (b % 41 == 0) setP (p, "noLatency", (float) ((b / 41) % 2)); } },
        };
        for (const double rate : { 44100.0, 48000.0, 96000.0 })
            for (auto& sc : scenes)
            {
                HitrProcessor p;
                p.setPlayConfigDetails (2, 2, rate, block);
                p.prepareToPlay (rate, block);
                juce::AudioBuffer<float> buf (2, block);
                juce::MidiBuffer midi;
                double ph = 0.0, phB = 0.0;
                const int warm = 20, blocks = 600;
                long allocs = 0; int blocksWith = 0;
                for (int b = 0; b < warm + blocks; ++b)
                {
                    if (b >= warm) sc.change (p, b - warm);
                    fillMelody (buf, b * block, ph, phB);
                    const long before = gAllocs.load();
                    gCountAllocs = b >= warm;
                    p.processBlock (buf, midi);
                    gCountAllocs = false;
                    const long n = gAllocs.load() - before;
                    allocs += n; if (n > 0) ++blocksWith;
                }
                const bool ok = allocs == 0;
                if (! ok) ++failures;
                std::printf ("ALLOCATIONS %5.1f kHz  %-36s %6ld allocations, %4d blocs sur %d  %s\n",
                             rate / 1000.0, sc.name, allocs, blocksWith, blocks, ok ? "OK" : "PROBLEME");
            }
    }


    // 2.0 (P0.4) : garde-fou True Peak. Mesure du VRAI True Peak de la sortie avec un compteur de référence
    // indépendant du limiteur (suréchantillonnage 16x par sinus cardinal fenêtré de 128 points).
    // x1..x8 : <= -0,3 dBTP ; NO LATENCY : crête ÉCHANTILLON <= -0,3 dBFS (True Peak non garanti, affiché).
    // N'utilise que setP / processBlock : compile aussi avec l'ancienne version (-DHITR_OLD) pour l'avant / après.
    {
        std::printf ("\n");
        // compteur True Peak de référence
        constexpr int ovs = 16, half = 64;
        static float tpk[ovs][2 * half];
        static bool tpkInit = false;
        if (! tpkInit)
        {
            for (int ph = 0; ph < ovs; ++ph)
                for (int j = 0; j < 2 * half; ++j)
                {
                    const double d = (double) (j - (half - 1)) - (double) ph / ovs;
                    const double sinc = std::abs (d) < 1e-12 ? 1.0 : std::sin (juce::MathConstants<double>::pi * d) / (juce::MathConstants<double>::pi * d);
                    const double u = (d + half) / (2.0 * half);   // 0..1
                    const double w = 0.42 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * u) + 0.08 * std::cos (2.0 * juce::MathConstants<double>::twoPi * u);
                    tpk[ph][j] = (float) (sinc * w);
                }
            tpkInit = true;
        }
        auto truePeak = [&] (const std::vector<float>& x, size_t from)
        {
            double m = 0;
            for (size_t i = from; i < x.size(); ++i) m = juce::jmax (m, (double) std::abs (x[i]));
            const double thr = m * 0.4;   // les crêtes entre échantillons dépassent rarement +8 dB des voisins
            for (size_t i = juce::jmax (from, (size_t) half); i + half < x.size(); ++i)
            {
                if (std::abs (x[i]) < thr && std::abs (x[i + 1]) < thr) continue;
                for (int ph = 1; ph < ovs; ++ph)
                {
                    double y = 0;
                    const float* k = tpk[ph];
                    const float* xx = x.data() + i - (half - 1);
                    for (int j = 0; j < 2 * half; ++j) y += (double) k[j] * xx[j];
                    m = juce::jmax (m, std::abs (y));
                }
            }
            return m;
        };
        auto samplePeak = [] (const std::vector<float>& x, size_t from)
        { double m = 0; for (size_t i = from; i < x.size(); ++i) m = juce::jmax (m, (double) std::abs (x[i])); return m; };
        auto db = [] (double v) { return juce::Decibels::gainToDecibels (v, -200.0); };

        const char* sigName[7] = { "sinus fs/4 déphasé", "sinus 997 Hz", "sinus 15 kHz", "carré 1 kHz", "transitoires", "bruit blanc", "mélodie" };
        auto makeSig = [] (int kind, double rate, int len, std::vector<float>& l, std::vector<float>& r)
        {
            l.assign ((size_t) len, 0.f); r.assign ((size_t) len, 0.f);
            juce::Random rnd (11);
            const double tp = juce::MathConstants<double>::twoPi;
            double ph = 0, phB = 0;
            for (int i = 0; i < len; ++i)
            {
                const double t = i / rate;
                double v = 0, w = 0;
                switch (kind)
                {
                    case 0: v = 0.89 * std::sin (juce::MathConstants<double>::halfPi * i + juce::MathConstants<double>::pi / 4); break;
                    case 1: v = 0.89 * std::sin (tp * 997.0 * t); break;
                    case 2: v = 0.89 * std::sin (tp * 15000.0 * t); break;
                    case 3: v = std::fmod (t * 1000.0, 1.0) < 0.5 ? 0.7 : -0.7; break;
                    case 4:
                    {
                        const double tt = std::fmod (t, 0.25);
                        v = 0.89 * std::exp (-tt * 18.0) * std::sin (tp * 55.0 * tt * (1.0 + 2.0 * std::exp (-tt * 40.0)));
                        const int k = i % (int) (rate * 0.125);
                        if (k == 100) v = 0.89; else if (k == 101) v = -0.89;   // clics : paire +/-, pire cas entre deux échantillons
                        break;
                    }
                    case 5: v = (rnd.nextFloat() * 2.f - 1.f) * 0.89f; w = (rnd.nextFloat() * 2.f - 1.f) * 0.89f; break;
                    default:
                    {
                        static const double notes[] = { 440., 523.25, 659.25, 587.33, 493.88, 392., 440., 329.63 };
                        ph += notes[(i / (int) (rate / 4)) % 8] / rate; phB += 80.0 / rate;
                        v = 0.6 * std::sin (tp * ph) + 0.3 * std::sin (tp * phB);
                        break;
                    }
                }
                l[(size_t) i] = (float) v; r[(size_t) i] = (float) (kind == 5 ? w : v);
            }
        };
        const char* pathName[3] = { "x1", "x8", "NO LATENCY" };
        const double ceilDb = -0.3;
        for (const double rate : { 44100.0, 48000.0, 96000.0 })
            for (int path = 0; path < 3; ++path)
            {
                double worstTp = -200, worstSp = -200;
                juce::String worstWhat;
                for (int kind = 0; kind < 7; ++kind)
                    for (const float outDb : { 0.f, 6.f, 12.f })
                    {
                        const int len = (int) rate;   // 1 s
                        std::vector<float> inL, inR, oL, oR;
                        makeSig (kind, rate, len, inL, inR);
                        HitrProcessor p;
                        p.setPlayConfigDetails (2, 2, rate, block);
                        setP (p, "mode", 42.f); setP (p, "dose", 0.f); setP (p, "grain", 0.f);   // CBD dose 0 : le master seul
                        setP (p, "output", outDb);
                        if (path == 2) setP (p, "noLatency", 1.f); else setP (p, "os", path == 0 ? 0.f : 3.f);
                        p.prepareToPlay (rate, block);
                        juce::AudioBuffer<float> buf (2, block);
                        juce::MidiBuffer midi;
                        for (int pos = 0; pos < len; pos += block)
                        {
                            const int m = juce::jmin (block, len - pos);
                            buf.setSize (2, m, false, false, true);
                            for (int i = 0; i < m; ++i) { buf.setSample (0, i, inL[(size_t) (pos + i)]); buf.setSample (1, i, inR[(size_t) (pos + i)]); }
                            p.processBlock (buf, midi);
                            for (int i = 0; i < m; ++i) { oL.push_back (buf.getSample (0, i)); oR.push_back (buf.getSample (1, i)); }
                        }
                        const size_t from = (size_t) (rate * 0.05);
                        const double tpv = db (juce::jmax (truePeak (oL, from), truePeak (oR, from)));
                        const double spv = db (juce::jmax (samplePeak (oL, from), samplePeak (oR, from)));
                        if (rate == 48000.0 && outDb == 12.f)
                            std::printf ("TRUE PEAK   48.0 kHz %-10s %-20s OUTPUT +12 : True Peak %+6.2f dBTP, crête échantillon %+6.2f dBFS\n",
                                         pathName[path], sigName[kind], tpv, spv);
                        if (tpv > worstTp) { worstTp = tpv; worstWhat = juce::String (sigName[kind]) + " OUTPUT +" + juce::String ((int) outDb); }
                        worstSp = juce::jmax (worstSp, spv);
                    }
                const bool ok = path == 2 ? worstSp <= ceilDb + 1e-4 : worstTp <= ceilDb + 0.01;
                if (! ok) ++failures;
                std::printf ("TRUE PEAK %5.1f kHz %-10s pire True Peak %+6.2f dBTP (%s), pire crête échantillon %+6.2f dBFS  %s%s\n",
                             rate / 1000.0, pathName[path], worstTp, worstWhat.toRawUTF8(), worstSp, ok ? "OK" : "PROBLEME",
                             path == 2 ? "  (NO LATENCY : crête échantillon seulement)" : "");
            }

        // les 50 substances à fond (dose 100 %, OUTPUT +6 dB), mode par défaut (x2), 48 kHz
        {
            double worst = -200; int worstM = 0;
            for (int m = 0; m < hitr::numModes; ++m)
            {
                HitrProcessor p;
                p.setPlayConfigDetails (2, 2, sr, block);
                setP (p, "mode", (float) m); setP (p, "dose", 1.f); setP (p, "output", 6.f);
                p.prepareToPlay (sr, block);
                juce::AudioBuffer<float> buf (2, block);
                juce::MidiBuffer midi;
                std::vector<float> oL, oR;
                double ph = 0.0, phB = 0.0;
                for (int pos = 0; pos < (int) sr * 3; pos += block)
                {
                    fillMelody (buf, pos, ph, phB);
                    p.processBlock (buf, midi);
                    for (int i = 0; i < block; ++i) { oL.push_back (buf.getSample (0, i)); oR.push_back (buf.getSample (1, i)); }
                }
                const double tpv = db (juce::jmax (truePeak (oL, 2400), truePeak (oR, 2400)));
                if (tpv > worst) { worst = tpv; worstM = m; }
            }
            const bool ok = worst <= ceilDb + 0.01;
            if (! ok) ++failures;
            std::printf ("TRUE PEAK   50 substances, dose 100 %%, OUTPUT +6 dB (x2) : pire %+6.2f dBTP (substance %d)  %s\n",
                         worst, worstM + 1, ok ? "OK" : "PROBLEME");
        }

        // distorsion ajoutée par la protection : sinus 997 Hz poussé de 6 dB au-dessus du plafond (régime établi)
        for (int path : { 1, 2 })
        {
            const double rate = 48000.0;
            const int len = (int) rate;
            std::vector<float> inL, inR, o;
            makeSig (1, rate, len, inL, inR);
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, rate, block);
            setP (p, "mode", 42.f); setP (p, "dose", 0.f); setP (p, "grain", 0.f);
            setP (p, "output", 6.f);
            if (path == 2) setP (p, "noLatency", 1.f); else setP (p, "os", 3.f);
            p.prepareToPlay (rate, block);
            juce::AudioBuffer<float> buf (2, block);
            juce::MidiBuffer midi;
            for (int pos = 0; pos < len; pos += block)
            {
                for (int i = 0; i < block; ++i) { const float v = pos + i < len ? inL[(size_t) (pos + i)] : 0.f; buf.setSample (0, i, v); buf.setSample (1, i, v); }
                p.processBlock (buf, midi);
                for (int i = 0; i < block; ++i) o.push_back (buf.getSample (0, i));
            }
            // ajustement d'un sinus 997 Hz (+ continu) sur 0,5..0,9 s, reste = distorsion + bruit
            double sxx = 0, sxy = 0, syy = 0, sx = 0, sy = 0, cxx = 0, cyy = 0, cxy = 0, n = 0, e = 0, pw = 0;
            juce::ignoreUnused (sxx, sxy, syy, sx, sy, cxx, cyy, cxy);
            const int a = (int) (rate * 0.5), b = (int) (rate * 0.9);
            double S = 0, C = 0, SS = 0, CC = 0, SC = 0;
            for (int i = a; i < b; ++i)
            {
                const double w = juce::MathConstants<double>::twoPi * 997.0 * i / rate;
                const double si = std::sin (w), co = std::cos (w);
                S += o[(size_t) i] * si; C += o[(size_t) i] * co; SS += si * si; CC += co * co; SC += si * co; n += 1;
            }
            const double det = SS * CC - SC * SC;
            const double ka = (S * CC - C * SC) / det, kb = (C * SS - S * SC) / det;
            for (int i = a; i < b; ++i)
            {
                const double w = juce::MathConstants<double>::twoPi * 997.0 * i / rate;
                const double fit = ka * std::sin (w) + kb * std::cos (w);
                e += (o[(size_t) i] - fit) * (o[(size_t) i] - fit); pw += fit * fit;
            }
            std::printf ("TRUE PEAK   distorsion de la protection (%s, sinus 997 Hz, 6 dB au-dessus du plafond) : THD+N %.1f dB, niveau %+5.2f dBFS crête\n",
                         path == 2 ? "NO LATENCY" : "x8", 10.0 * std::log10 (e / pw + 1e-30), db (std::sqrt (2.0 * pw / n)));
        }
    }

#ifndef HITR_OLD
    // 2.0 (P0.3) : slots A/B/C/D sauvés dans le projet (enfant "AB"), comme ravenn 2.8.2.
    {
        std::printf ("\n");
        auto snap = [] (HitrProcessor& p) { std::vector<float> v; for (auto* prm : p.getParameters()) v.push_back (prm->getValue()); return v; };
        auto same = [] (const std::vector<float>& a, const std::vector<float>& b)
        { if (a.size() != b.size()) return false; for (size_t i = 0; i < a.size(); ++i) if (std::abs (a[i] - b[i]) > 1.0e-6f) return false; return true; };
        auto hasAB = [] (const juce::ValueTree& t) { return t.getChildWithName ("AB").isValid(); };
        struct Set { const char* id; float v; };
        const std::vector<Set> sets[4] = {
            { { "mode", 3.f },  { "dose", 0.2f }, { "heat", 0.5f }, { "thermType", 2.f } },
            { { "mode", 10.f }, { "mix", 0.4f },  { "clip", 3.f },  { "mode2", 7.f }, { "blend2", 0.6f } },
            { { "mode", 27.f }, { "overdose", 1.f }, { "os", 3.f }, { "fatten", 0.3f } },
            { { "mode", 44.f }, { "noLatency", 1.f }, { "width", 1.7f }, { "output", -4.f } } };
        std::vector<float> expect[4];
        juce::MemoryBlock saved;
        {
            // sauvegarde : on règle les 4 slots, on finit sur C (2), puis on ferme le plugin
            HitrProcessor p;
            p.setPlayConfigDetails (2, 2, sr, block);
            p.prepareToPlay (sr, block);
            for (int k : { 0, 1, 3, 2 })
            {
                p.selectSlot (k);
                for (auto& st : sets[k]) setP (p, st.id, st.v);
                expect[k] = snap (p);
            }
            p.getStateInformation (saved);
        }
        // réouverture dans une nouvelle instance
        HitrProcessor q;
        q.setPlayConfigDetails (2, 2, sr, block);
        q.setStateInformation (saved.getData(), (int) saved.getSize());
        q.prepareToPlay (sr, block);
        bool okOpen = q.getABSlot() == 2 && same (snap (q), expect[2]) && ! hasAB (q.apvts.state);
        for (int k = 0; k < 4; ++k) okOpen = okOpen && q.slotHasState (k);
        // la sauvegarde d'un projet rechargé est identique à l'originale
        juce::MemoryBlock again;
        q.getStateInformation (again);
        const bool okRound = again == saved;
        // comparaison des quatre slots, et le son tourne après chaque changement
        bool okSlots = true, okAudio = true;
        juce::AudioBuffer<float> buf (2, block);
        juce::MidiBuffer midi;
        for (int k : { 0, 1, 3, 2, 0 })
        {
            q.selectSlot (k);
            const bool m = same (snap (q), expect[k]) && ! hasAB (q.apvts.state);
            if (! m) std::printf ("   slot %c : réglages différents après rechargement\n", 'A' + k);
            okSlots = okSlots && m;
            for (int b = 0; b < 30; ++b)
            {
                for (int i = 0; i < block; ++i) { const float v = 0.3f * std::sin ((float) (b * block + i) * 0.03f); buf.setSample (0, i, v); buf.setSample (1, i, v); }
                q.processBlock (buf, midi);
                for (int i = 0; i < block; ++i) if (! std::isfinite (buf.getSample (0, i))) okAudio = false;
            }
        }
        // ancien projet (format 1.2.3 : pas d'enfant "AB") dans une instance neuve : réglages relus,
        // slot A actif, B / C / D vides (comme avant)
        bool okOld;
        {
            auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
            if (auto* abx = xml->getChildByName ("AB")) xml->removeChildElement (abx, true);
            juce::MemoryBlock old;
            juce::AudioProcessor::copyXmlToBinary (*xml, old);
            HitrProcessor r;
            r.setPlayConfigDetails (2, 2, sr, block);
            r.setStateInformation (old.getData(), (int) old.getSize());
            r.prepareToPlay (sr, block);
            okOld = r.getABSlot() == 0 && same (snap (r), expect[2]);
            for (int k = 1; k < 4; ++k) okOld = okOld && ! r.slotHasState (k);
        }
        // état abîmé : slot actif hors limites, index de slot faux, contenu d'un autre type -> ignorés, sans plantage
        bool okBad = false;
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize()); xml != nullptr && xml->getChildByName ("AB") != nullptr)
        {
            auto* abx = xml->getChildByName ("AB");
            abx->setAttribute ("cur", 9);
            auto* s1 = abx->createNewChildElement ("slot"); s1->setAttribute ("i", 7); s1->createNewChildElement ("HITR");
            auto* s2 = abx->createNewChildElement ("slot"); s2->setAttribute ("i", 1); s2->createNewChildElement ("AUTRE");
            juce::MemoryBlock bad;
            juce::AudioProcessor::copyXmlToBinary (*xml, bad);
            HitrProcessor r;
            r.setPlayConfigDetails (2, 2, sr, block);
            r.setStateInformation (bad.getData(), (int) bad.getSize());
            r.prepareToPlay (sr, block);
            okBad = r.getABSlot() == 3 && same (snap (r), expect[2]) && ! hasAB (r.apvts.state);
            r.selectSlot (0);
            okBad = okBad && same (snap (r), expect[0]);
        }
        // un projet sans slots remplis : seul le slot actif est écrit
        bool okEmpty;
        {
            HitrProcessor r;
            r.setPlayConfigDetails (2, 2, sr, block);
            r.prepareToPlay (sr, block);
            juce::MemoryBlock mb;
            r.getStateInformation (mb);
            auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
            auto* abx = xml->getChildByName ("AB");
            okEmpty = abx != nullptr && abx->getNumChildElements() == 0 && abx->getIntAttribute ("cur", -1) == 0;
        }
        const bool all = okOpen && okRound && okSlots && okAudio && okOld && okBad && okEmpty;
        if (! all) ++failures;
        std::printf ("SLOTS A/B/C/D  réouverture (slot C actif, réglages) %s, sauvegarde identique après rechargement %s,\n"
                     "               4 slots identiques %s, son après chaque slot %s, projet 1.2.3 sans slots %s, état abîmé %s, slots vides %s  %s\n",
                     okOpen ? "OK" : "NON", okRound ? "OK" : "NON", okSlots ? "OK" : "NON", okAudio ? "OK" : "NON",
                     okOld ? "OK" : "NON", okBad ? "OK" : "NON", okEmpty ? "OK" : "NON", all ? "OK" : "PROBLEME");
    }
#endif

#ifndef HITR_OLD
    // 2.0 (P0.2) : latence fixe. x1 / x2 / x4 / x8 annoncent la même latence (x8 + garde-fou),
    // seul NO LATENCY l'annule ; latence mesurée = latence annoncée ; modes alignés à l'échantillon ;
    // changements de mode pendant la lecture sans clic ni échantillon perdu ; aucune annonce depuis l'audio.
    {
        std::printf ("\n");
        const char* pathName[5] = { "x1", "x2", "x4", "x8", "NO LATENCY" };
        auto setPath = [] (HitrProcessor& p, int path)
        {
            if (path == 4) setP (p, "noLatency", 1.f);
            else { setP (p, "noLatency", 0.f); setP (p, "os", (float) path); }
        };
        auto neutral = [] (HitrProcessor& p)   // CBD à dose 0 : on n'entend que le master
        { setP (p, "mode", 42.f); setP (p, "dose", 0.f); setP (p, "grain", 0.f); setP (p, "autoGain", 0.f); };   // AUTO GAIN : gain lent, hors sujet ici

        for (const double rate : { 44100.0, 48000.0, 96000.0 })
        {
            // bruit blanc -18 dBFS, 1,5 s, identique pour tous les modes
            const int len = (int) (rate * 1.5);
            std::vector<float> noise ((size_t) len);
            juce::Random rnd (7);
            for (auto& v : noise) v = (rnd.nextFloat() * 2.f - 1.f) * 0.125f;
            std::vector<float> outs[5];
            int fixedLat = 0, bestNoLat = 0;
            for (const int path : { 4, 0, 1, 2, 3 })   // NO LATENCY d'abord : sert de référence
            {
                HitrProcessor p;
                p.setPlayConfigDetails (2, 2, rate, block);
                neutral (p); setPath (p, path);
                p.prepareToPlay (rate, block);
                p.latencyTick();
                fixedLat = p.getFixedLatency();
                const int reported = p.getLatencySamples();
                const int expected = path == 4 ? 0 : fixedLat;
                juce::AudioBuffer<float> buf (2, block);
                juce::MidiBuffer midi;
                auto& out = outs[path];
                for (int pos = 0; pos < len; pos += block)
                {
                    const int m = juce::jmin (block, len - pos);
                    buf.setSize (2, m, false, false, true);
                    for (int i = 0; i < m; ++i) { buf.setSample (0, i, noise[(size_t) (pos + i)]); buf.setSample (1, i, noise[(size_t) (pos + i)]); }
                    p.processBlock (buf, midi);
                    for (int i = 0; i < m; ++i) out.push_back (buf.getSample (0, i));
                }
                // latence mesurée : pic d'intercorrélation entrée / sortie (lag 0..2000)
                int best = 0; double bestC = -1;
                const int from = (int) (rate * 0.3), to = len - 2100;
                for (int lag = 0; lag <= 2000; ++lag)
                {
                    double c = 0;
                    for (int i = from; i < to; i += 2) c += (double) noise[(size_t) i] * out[(size_t) (i + lag)];
                    if (c > bestC) { bestC = c; best = lag; }
                }
                // le chemin des substances a son propre petit retard de groupe (filtres), identique dans tous
                // les modes : on mesure donc la latence ajoutée par rapport à NO LATENCY
                if (path == 4) bestNoLat = best;
                const bool ok = reported == expected && best - bestNoLat == expected && bestNoLat <= 1;
                if (! ok) ++failures;
                std::printf ("LATENCE %5.1f kHz  %-10s annoncée %4d éch. (%.2f ms), mesurée %4d éch. (pic brut %d)  %s\n",
                             rate / 1000.0, pathName[path], reported, reported * 1000.0 / rate, best - bestNoLat, best, ok ? "OK" : "PROBLEME");
            }
            // x1 et NO LATENCY passent par la même chaîne : x1 doit être NO LATENCY retardé, à l'échantillon près
            {
                double e = 0, r = 0;
                for (size_t i = (size_t) (rate * 0.3); i < outs[0].size(); ++i)
                { const double d = outs[0][i] - outs[4][i - (size_t) fixedLat]; e += d * d; r += (double) outs[4][i] * outs[4][i]; }
                const double db = 10.0 * std::log10 (e / r + 1e-30);
                const bool ok = db < -60.0;
                if (! ok) ++failures;
                std::printf ("ALIGNEMENT %5.1f kHz  x1 = NO LATENCY retardé de %d éch. : différence %.1f dB sous le signal  %s\n",
                             rate / 1000.0, fixedLat, db, ok ? "OK" : "PROBLEME");
            }
            // alignement : réponse de chaque mode (sinus purs), comparée au x8 : écart de gain et de phase
            {
                const double freqs[] = { 50, 100, 1000, 5000, 10000, 15000, 19000 };
                std::complex<double> H[5][7];
                for (int path = 0; path < 5; ++path)
                    for (int f = 0; f < 7; ++f)
                    {
                        HitrProcessor p;
                        p.setPlayConfigDetails (2, 2, rate, block);
                        neutral (p); setPath (p, path);
                        p.prepareToPlay (rate, block);
                        juce::AudioBuffer<float> buf (2, block);
                        juce::MidiBuffer midi;
                        const int n = (int) (rate * 0.6);
                        std::complex<double> acc { 0, 0 }, ref { 0, 0 };
                        for (int pos = 0; pos < n; pos += block)
                        {
                            for (int i = 0; i < block; ++i)
                            { const float v = 0.125f * (float) std::sin (juce::MathConstants<double>::twoPi * freqs[f] * (pos + i) / rate);
                              buf.setSample (0, i, v); buf.setSample (1, i, v); }
                            p.processBlock (buf, midi);
                            for (int i = 0; i < block; ++i)
                                if (pos + i > (int) (rate * 0.3))
                                {
                                    const double w = juce::MathConstants<double>::twoPi * freqs[f] * (pos + i) / rate;
                                    const std::complex<double> e (std::cos (w), -std::sin (w));
                                    acc += (double) buf.getSample (0, i) * e;
                                    // référence = entrée retardée de la latence annoncée du mode (fenêtre identique)
                                    const double wd = w - juce::MathConstants<double>::twoPi * freqs[f] * (path == 4 ? 0 : fixedLat) / rate;
                                    ref += 0.125 * std::sin (wd) * e;
                                }
                        }
                        H[path][f] = acc / ref;
                    }
                // (a) chaque mode comparé au x8 ; (b) chaque mode comparé au x1, qui est exactement NO LATENCY
                // retardé de la latence annoncée (vérifié ci-dessus) = comme le signal sec de SOBRIÉTÉ / du futur MIX. Critère : alignement exact à
                // l'échantillon (phase < 1° jusqu'à 1 kHz) et gain identique (< 0,1 dB jusqu'à 15 kHz). La phase
                // dans l'aigu est affichée : le retard fractionnaire de juce::dsp::Oversampling (Thiran) n'est
                // exact qu'en basses fréquences.
                for (int pass = 0; pass < 2; ++pass)
                    for (int path = 0; path < 4; ++path)
                    {
                        if ((pass == 0 && path == 3) || (pass == 1 && path == 0)) continue;
                        double worstDb = 0, lfDeg = 0, hf10 = 0, hf15 = 0;
                        for (int f = 0; f < 7; ++f)
                        {
                            const auto r = pass == 0 ? H[path][f] / H[3][f] : H[path][f] / H[0][f];
                            const double db = 20.0 * std::log10 (std::abs (r)), deg = std::abs (std::arg (r)) * 180.0 / juce::MathConstants<double>::pi;
                            if (freqs[f] <= 15000) worstDb = juce::jmax (worstDb, std::abs (db));
                            if (freqs[f] <= 1000) lfDeg = juce::jmax (lfDeg, deg);
                            if (freqs[f] == 10000) hf10 = deg;
                            if (freqs[f] == 15000) hf15 = deg;
                        }
                        const bool ok = worstDb < 0.1 && lfDeg < 1.0;
                        if (! ok) ++failures;
                        std::printf ("ALIGNEMENT %5.1f kHz  %-3s / %-10s gain %.2f dB, phase <=1 kHz %.2f°, 10 kHz %.1f°, 15 kHz %.1f°  %s\n",
                                     rate / 1000.0, pathName[path], pass == 0 ? "x8" : "x1 (sec)", worstDb, lfDeg, hf10, hf15, ok ? "OK" : "PROBLEME");
                    }
                // NO LATENCY : phase à 50 Hz / 1 kHz -> retard de groupe propre du chemin des substances
                const double gd = -(std::arg (H[4][2]) - std::arg (H[4][1])) / (juce::MathConstants<double>::twoPi * 900.0) * rate;
                std::printf ("            NO LATENCY : retard de groupe 100 Hz-1 kHz %.2f éch. (chemin des substances, hors suréchantillonnage)\n", gd);
            }
        }

        // transitions pendant la lecture : x1 -> x2 -> x4 -> x8 -> x4 -> x2 -> x1, puis NO LATENCY oui / non.
        // Mesures : (1) écart avec le rendu x8 fixe (même retard, doit rester infime : rien de perdu ni décalé),
        // (2) "clic" = pire dérivée seconde, comparée au signal stable, (3) l'annonce ne change que par latencyTick.
        for (const double rate : { 44100.0, 48000.0, 96000.0 })
            for (const int blk : { 64, 512, 4096 })
            {
                const int len = (int) (rate * 5.0);
                auto sig = [rate] (int i) {   // 220 Hz + 3,1 kHz, -12 dBFS
                    const double t = i / rate;
                    return (float) (0.18 * std::sin (juce::MathConstants<double>::twoPi * 220.0 * t)
                                  + 0.07 * std::sin (juce::MathConstants<double>::twoPi * 3100.0 * t)); };
                auto render = [&] (bool switching, bool sobriety, std::vector<float>& out, bool& announceOk)
                {
                    HitrProcessor p;
                    p.setPlayConfigDetails (2, 2, rate, blk);
                    neutral (p); setPath (p, 3);
                    if (sobriety) setP (p, "sobriety", 1.f);
                    p.prepareToPlay (rate, blk);
                    juce::AudioBuffer<float> buf (2, blk);
                    juce::MidiBuffer midi;
                    const int seq[7] = { 0, 1, 2, 3, 2, 1, 0 };
                    announceOk = true;
                    for (int pos = 0; pos < len; pos += blk)
                    {
                        if (switching)
                        {
                            const double t = pos / rate;
                            const int idx = (int) (t / 0.45);
                            if (idx < 7) setPath (p, seq[idx]);
                            else if (t < 3.8) setPath (p, 0);
                            else if (t < 4.4) setPath (p, 4);   // NO LATENCY
                            else setPath (p, 0);
                        }
                        const int before = p.getLatencySamples();
                        const int m = juce::jmin (blk, len - pos);
                        buf.setSize (2, m, false, false, true);
                        for (int i = 0; i < m; ++i) { const float v = sig (pos + i); buf.setSample (0, i, v); buf.setSample (1, i, v); }
                        p.processBlock (buf, midi);
                        if (p.getLatencySamples() != before) announceOk = false;   // jamais depuis processBlock
                        for (int i = 0; i < m; ++i) out.push_back (buf.getSample (0, i));
                        if ((pos / blk) % 4 == 0) p.latencyTick();   // le minuteur (fil des messages)
                    }
                };
                for (const bool sob : { false, true })
                {
                    std::vector<float> ref, sw;
                    bool a1 = true, a2 = true;
                    render (false, sob, ref, a1);
                    render (true, sob, sw, a2);
                    // (1) écart avec la référence, sur la partie x1..x8 (avant NO LATENCY)
                    const size_t start = (size_t) (rate * 0.2), endFixed = (size_t) (rate * 3.75);
                    double maxErr = 0;
                    for (size_t i = start; i < endFixed; ++i) maxErr = juce::jmax (maxErr, (double) std::abs (sw[i] - ref[i]));
                    // (2) clics : dérivée seconde, pire valeur sur tout le rendu / pire valeur de la référence
                    auto d2max = [&] (const std::vector<float>& v)
                    { double m = 0; for (size_t i = start; i + 1 < v.size(); ++i) m = juce::jmax (m, (double) std::abs (v[i + 1] - 2.f * v[i] + v[i - 1])); return m; };
                    const double clickDb = juce::Decibels::gainToDecibels (d2max (sw) / d2max (ref));
                    // (3) après le retour de NO LATENCY, le signal doit coller de nouveau à la référence
                    double tailErr = 0;
                    for (size_t i = (size_t) (rate * 4.7); i < sw.size(); ++i) tailErr = juce::jmax (tailErr, (double) std::abs (sw[i] - ref[i]));
                    const double errDb = juce::Decibels::gainToDecibels (maxErr, -200.0), tailDb = juce::Decibels::gainToDecibels (tailErr, -200.0);
                    const bool ok = errDb < -50.0 && tailDb < -50.0 && clickDb < 1.0 && a2;
                    if (! ok) ++failures;
                    std::printf ("TRANSITIONS %5.1f kHz bloc %4d%s : x1..x8 écart %.1f dBFS, après NO LATENCY %.1f dBFS, clic %+.1f dB, annonce hors audio %s  %s\n",
                                 rate / 1000.0, blk, sob ? " SOBRIÉTÉ" : "         ", errDb, tailDb, clickDb, a2 ? "oui" : "NON", ok ? "OK" : "PROBLEME");
                }
            }
    }
#endif
    std::printf (failures == 0 ? "\nTous les tests OK\n" : "\n%d test(s) a revoir\n", failures);
    return failures;
}
