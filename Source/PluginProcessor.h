#pragma once
#include <JuceHeader.h>
#include "Modes.h"
#include "DSP.h"
#include "Mastering.h"
#include "PresetManager.h"

class HitrProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    HitrProcessor();
    ~HitrProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "h.i.t.r"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }
    juce::AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter ("sobriety"); }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::UndoManager undo { 400000, 100 };
    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts };
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    static const juce::StringArray& divisionNames();
    static float divisionBeats (int index);
    static const juce::StringArray& thermalTypeNames();
    static const juce::StringArray& thermalRateNames();

    // A / B / C / D (comme ravenn)
    void selectSlot (int slot);
    void copySlotTo (int dest);
    bool slotHasState (int slot) const;
    int getABSlot() const { return abSlot; }

    // tire tout au sort, sauf le temps (sync, division, écho, trip) et la sortie
    void randomize();
    // couche de mélange : ajoute / retire une substance (clic droit / Maj+clic)
    void toggleLayer (int modeIndex);
    void setParam (const juce::String& id, float value);
    // RESET : tous les réglages par défaut (une étape d'undo)
    void resetAll();
    // RESET d'un onglet : 0 TRIP, 1 THERMAL, 2 DYNAMICS, 3 CLIPPER
    void resetPage (int page);
    // LINK IN <-> CLIPPER (appelé par le minuteur, ou directement par le test)
    void linkTick();
    // 2.0 (P0.2) : annonce la latence à l'hôte, hors du fil audio (minuteur ou test)
    void latencyTick();
    // latence fixe des modes x1..x8 (x8 + garde-fou), et latence du suréchantillonnage x8 seul
    int getFixedLatency() const noexcept { return latTotal; }
    int getGuardLatency() const noexcept { return guardLat; }
    // test : chemin audio actif (0..3 = x1..x8, 4 = NO LATENCY) et transition en cours
    int getActivePath() const noexcept { return pathCur; }
    bool isSwitching() const noexcept { return pathNext >= 0; }

    // pour l'interface
    std::atomic<float> outputLevel { 0.0f }, hostBpm { 120.0f }, delayMsShown { 0.0f };
    std::atomic<float> clipGrDb { 0.0f }, thermalMod { 0.0f }, autoGainDb { 0.0f };
    std::atomic<int> latencyShown { 0 };

private:
    void timerCallback() override;   // LINK IN <-> CLIPPER (comme ravenn)
    void setParamValueQuiet (const juce::String& id, float value);
    float linkIn = 0.f, linkClip = 0.f;
    bool linkWasOn = false;
    juce::SmoothedValue<float> inSmooth;
    void resetDsp();
    void processChunk (float* L, float* R, int n, double bpm, double ppq, bool playing);

    double sr = 44100.0;
    int maxBlock = 512;
    hitr::Values cur {}, live {}, step {};

    // moteur des substances
    hitr::PitchShifter pitch[2], shimmerShift[2];
    hitr::DelayLine wowDl[2], chorusDl[2], flangeDl[2], echoDl[2];
    hitr::AllpassPhaser phaser[2];
    hitr::AdaaTanh drive[2];
    juce::dsp::StateVariableTPTFilter<float> lowpass, highpass, sideSplit;
    gdsp::Shelf bassShelf, airShelf;   // 2.0 (P0.1) : sans allocation, coefficients lissés
    hitr::FdnReverb reverb;
    hitr::Granulizer granular;
    hitr::Stutter stutter;
    hitr::Dropout dropout;
    hitr::Wander wander[4];
    float wowPh = 0, chorusPh = 0, flangePh = 0, phaserPh = 0, ringPh = 0, tremPh = 0, panPh = 0, filtPh = 0, thermPh = 0;
    float compEnv = 0.0f, echoLp[2] {}, lastVerb[2] {};
    float crushHold[2] {}, crushCount = 0.0f, phaserCoef = 0.0f, echoDelaySmooth = 0.0f;
    float dcX[2] {}, dcY[2] {};
    float agcIn = 0.0f, agcWet = 0.0f, agcGain = 1.0f;
    juce::SmoothedValue<float> mixSmooth, widthSmooth, grainSmooth;
    bool firstBlock = true;

    // section master
    gdsp::ColorEQ toneEq[2];
    gdsp::OTT ott;
    gdsp::Ramp rOtt;

    // 2.0 (P0.2) : une chaîne THERMAL -> FATTENER -> BODY -> CLIPPER par facteur (x1, x2, x4, x8),
    // toutes préparées dans prepareToPlay. Chaque chaîne est suivie d'un retard qui l'aligne sur la
    // latence fixe (x8 + garde-fou). Changer de mode = pré-chauffe de la nouvelle chaîne puis fondu,
    // sans allocation ni changement de latence sur le fil audio.
    struct OsChain
    {
        std::unique_ptr<juce::dsp::Oversampling<float>> os;
        gdsp::Thermal thermal;
        gdsp::Fattener fattener;
        gdsp::Biquad bodyPeak[2];
        gdsp::BandFilter clipF[2];
        gdsp::DCBlock dc1[2], dc2[2];
        gdsp::Ramp rClip, rBody, rHeat, rFat;
        double rate = 48000.0;
        int lat = 0;                       // latence du suréchantillonnage, en échantillons
        juce::AudioBuffer<float> buf;      // sortie de la chaîne pour le bloc en cours
        std::vector<float> ring[2];        // retard de compensation après la chaîne
        int ringW = 0, ringMask = 0;
        float gr = 0.0f, mod = 0.0f;       // pour l'affichage
    };
    struct StageParams;
    void prepareChain (int k);
    void resetChain (int k, int copySlowFrom);
    void runChain (int k, const float* L, const float* R, int n, const StageParams& sp, double phase0, double thermHz);
    static int chainOf (int path) noexcept { return path == 4 ? 0 : path; }
    int delayOf (int path) const noexcept { return path == 4 ? 0 : latTotal; }
    // retard après la chaîne : x1..x8 = latence fixe - suréchantillonnage - garde-fou (qui retarde lui-même)
    int padOf (int path) const noexcept { return path == 4 ? 0 : latTotal - guardLat - chains[(size_t) chainOf (path)].lat; }
    void startTransition (int target);
    std::array<OsChain, 4> chains;
    // chemins : 0..3 = x1..x8 (latence fixe), 4 = NO LATENCY (chaîne x1, sans retard)
    int pathCur = 0, pathNext = -1, preroll = 0, xfPos = 0, xfLen = 1;
    int latTotal = 0, guardLat = 0;
    std::atomic<int> latWanted { 0 };
    std::vector<float> wNext;              // poids du chemin entrant, par échantillon

    // sortie
    juce::SmoothedValue<float> outSmooth, bypassMix;
    // 2.0 (P0.4) : protection de sortie. Modes x1..x8 : garde-fou True Peak de ravenn (-0,3 dBTP,
    // 1 ms d'anticipation, comprise dans la latence fixe). NO LATENCY : crête échantillon seulement.
    static constexpr double outCeilDb = -0.3;
    gdsp::Limiter ceilGuard;
    bool guardActive = false, spActive = false;
    double spGain = 1.0, spCeil = 1.0, spRel = 0.0;
    std::vector<float> splitL, splitR;     // chemin entrant quand on passe entre NO LATENCY et x1..x8
    void protectSamplePeak (double* x) noexcept;
    double agIn = 0, agOut = 0, autoG = 1.0;
    juce::AudioBuffer<float> dryBuf;
    std::vector<float> latL, latR;   // retard du signal sec (SOBRIÉTÉ sans saut de phase)
    int latW = 0;

    std::array<juce::ValueTree, 4> abState;   // 2.0 (P0.3) : sauvés dans l'enfant "AB" de l'état
    int abSlot = 0;
    juce::CriticalSection abLock;             // l'hôte peut demander l'état depuis un autre fil (jamais l'audio)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (HitrProcessor)
};
