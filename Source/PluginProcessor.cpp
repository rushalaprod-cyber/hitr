#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace hitr;

HitrProcessor::HitrProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "HITR", createLayout())
{
    cur = live = neutralValues();
    step.fill (0.0f);
    linkIn = apvts.getRawParameterValue ("in")->load();
    linkClip = apvts.getRawParameterValue ("clip")->load();
    startTimerHz (30);
}

// LINK (repris de ravenn) : IN et CLIPPER bougent en sens inverse quand LINK est actif
void HitrProcessor::timerCallback() { linkTick(); latencyTick(); }

// 2.0 (P0.2) : la latence annoncée ne change jamais depuis le fil audio. Le fil audio publie la
// latence voulue (x8 + garde-fou, ou 0 en NO LATENCY) ; on l'annonce ici, sur le fil des messages.
void HitrProcessor::latencyTick()
{
    const int want = latWanted.load();
    if (getLatencySamples() != want)
    {
        setLatencySamples (want);
        latencyShown.store (want);
    }
}

void HitrProcessor::linkTick()
{
    const bool on = apvts.getRawParameterValue ("link")->load() > 0.5f;
    const float in = apvts.getRawParameterValue ("in")->load(), clip = apvts.getRawParameterValue ("clip")->load();
    if (on && linkWasOn)
    {
        const float dIn = in - linkIn, dClip = clip - linkClip;
        const bool inMoved = std::abs (dIn) > 1e-4f, clipMoved = std::abs (dClip) > 1e-4f;
        if (inMoved && ! clipMoved)
            setParamValueQuiet ("clip", juce::jlimit (-15.f, 15.f, clip - dIn));
        else if (clipMoved && ! inMoved)
            setParamValueQuiet ("in", juce::jlimit (-15.f, 15.f, in - dClip));
    }
    linkWasOn = on;
    linkIn = apvts.getRawParameterValue ("in")->load();
    linkClip = apvts.getRawParameterValue ("clip")->load();
}

void HitrProcessor::setParamValueQuiet (const juce::String& id, float value)
{
    if (auto* rp = apvts.getParameter (id))
        rp->setValueNotifyingHost (rp->convertTo0to1 (value));
}

void HitrProcessor::resetPage (int page)
{
    static const juce::StringArray ids[4] = {
        { "grain", "gsize", "gdens", "freeze", "sync", "division", "delayms", "transpose" },
        { "heat", "thermType", "thermMove", "thermRate", "thermTone", "thermMix" },
        { "ott", "ottTime", "ottLow", "ottMid", "ottHigh", "fatten", "fatColor", "tone", "toneLow", "toneAir" },
        { "in", "link", "clip", "clipShape", "clipBand", "clipKnee", "clipMS", "clipXLo", "clipXHi", "body" } };
    if (page < 0 || page > 3) return;
    undo.beginNewTransaction ("Reset onglet");
    for (auto& id : ids[page])
        if (auto* rp = apvts.getParameter (id))
        {
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->getDefaultValue());
            rp->endChangeGesture();
        }
    undo.beginNewTransaction();
}

// RESET : tout par défaut, en une seule étape d'undo (SOBRIÉTÉ, latence et suréchantillonnage gardés)
void HitrProcessor::resetAll()
{
    undo.beginNewTransaction ("Reset");
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
        {
            const auto id = rp->getParameterID();
            if (id == "sobriety" || id == "noLatency" || id == "os") continue;
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->getDefaultValue());
            rp->endChangeGesture();
        }
    undo.beginNewTransaction();
    presets.setCurrentName (juce::String::fromUTF8 (u8"Défaut"));
}

const juce::StringArray& HitrProcessor::divisionNames()
{
    static const juce::StringArray names { "AUTO", "1/32", "1/16T", "1/16", "1/16.", "1/8T", "1/8", "1/8.",
                                           "1/4T", "1/4", "1/4.", "1/2", "1/1" };
    return names;
}

float HitrProcessor::divisionBeats (int index)
{
    static const float beats[] = { 0.0f, 0.125f, 1.0f / 6.0f, 0.25f, 0.375f, 1.0f / 3.0f, 0.5f, 0.75f,
                                   2.0f / 3.0f, 1.0f, 1.5f, 2.0f, 4.0f };
    return beats[juce::jlimit (0, 12, index)];
}

const juce::StringArray& HitrProcessor::thermalTypeNames()
{
    static const juce::StringArray n { "TUBE", "FUZZ", "FOLD", "RECTIFY", "BITS", "MELT" };
    return n;
}

const juce::StringArray& HitrProcessor::thermalRateNames()
{
    static const juce::StringArray n { "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS" };
    return n;
}

juce::AudioProcessorValueTreeState::ParameterLayout HitrProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; });
    auto mult = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return "x" + String (v, 2); });
    auto db = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return (v > 0.04f ? "+" : "") + String (v, 1) + " dB"; });
    auto hz = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v >= 1000.f ? String (v / 1000.f, 1) + " kHz" : String (roundToInt (v)) + " Hz"; });
    auto fl = [&] (const char* id, const char* name, float lo, float hi, float def, AudioParameterFloatAttributes a, float centre = 0.f)
    {
        NormalisableRange<float> r (lo, hi);
        if (centre > 0.f) r.setSkewForCentre (centre);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, a));
    };
    auto tg = [&] (const char* id, const char* name, bool def) { p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto ch = [&] (const char* id, const char* name, const StringArray& c, int def) { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def)); };

    // substances + mélange
    ch ("mode",  "Mode",    modeNames(), 1);
    ch ("mode2", "Layer 2", layerNames(), 0);
    fl ("blend2", "Layer 2 Dose", 0.f, 1.f, 0.5f, pct);
    ch ("mode3", "Layer 3", layerNames(), 0);
    fl ("blend3", "Layer 3 Dose", 0.f, 1.f, 0.5f, pct);

    fl ("dose",   "Dose",   0.f, 1.f, 0.7f, pct);
    fl ("mix",    "Mix",    0.f, 1.f, 1.f, pct);
    fl ("trip",   "Trip",   0.25f, 4.f, 1.f, mult, 1.f);
    fl ("output", "Output", -24.f, 12.f, 0.f, db);
    fl ("width",  "Width",  0.f, 2.f, 1.f, pct);
    fl ("widthFreq", "Width Freq", 20.f, 500.f, 140.f, hz, 120.f);
    tg ("overdose", "Overdose", false);
    tg ("sobriety", "Sobriete", false);

    // granulizer + temps
    fl ("grain", "Grain", 0.f, 1.f, 0.5f, pct);
    fl ("gsize", "Grain Size", 0.25f, 4.f, 1.f, mult, 1.f);
    fl ("gdens", "Grain Density", 0.25f, 4.f, 1.f, mult, 1.f);
    tg ("freeze", "Freeze", false);
    tg ("sync", "Tempo Sync", true);
    ch ("division", "Delay Division", divisionNames(), 0);
    {
        NormalisableRange<float> msRange (0.0f, 2000.0f);
        msRange.setSkewForCentre (300.0f);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "delayms", 1 }, "Delay Time", msRange, 0.0f,
                         AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return v < 1.0f ? String ("AUTO") : String (roundToInt (v)) + " ms"; })));
    }
    tg ("transpose", "Free Key", false);

    // THERMAL
    fl ("heat", "Heat", 0.f, 1.f, 0.f, pct);
    ch ("thermType", "Thermal Type", thermalTypeNames(), 0);
    fl ("thermMove", "Thermal Move", 0.f, 1.f, 0.3f, pct);
    ch ("thermRate", "Thermal Rate", thermalRateNames(), 2);
    fl ("thermTone", "Thermal Tone", 0.f, 1.f, 0.5f, pct);
    fl ("thermMix", "Thermal Mix", 0.f, 1.f, 1.f, pct);

    // OTT, FATTENER, TONE
    fl ("ott", "OTT Depth", 0.f, 1.f, 0.f, pct);
    fl ("ottTime", "OTT Time", 0.f, 1.f, 0.5f, pct);
    fl ("ottLow", "OTT Low", 0.f, 1.f, 1.f, pct);
    fl ("ottMid", "OTT Mid", 0.f, 1.f, 1.f, pct);
    fl ("ottHigh", "OTT High", 0.f, 1.f, 1.f, pct);
    fl ("fatten", "Fatten", 0.f, 1.f, 0.f, pct);
    fl ("fatColor", "Fatten Color", 0.f, 1.f, 0.5f, pct);
    fl ("tone", "Tone", -6.f, 6.f, 0.f, db);
    fl ("toneLow", "Tone Low", -6.f, 6.f, 0.f, db);
    fl ("toneAir", "Tone Air", -6.f, 6.f, 0.f, db);

    // IN + CLIPPER (ravenn), LINK : on monte l'un, l'autre descend d'autant
    fl ("in", "In", -15.f, 15.f, 0.f, db);
    tg ("link", "Link", false);
    fl ("clip", "Clipper", -15.f, 15.f, 0.f, db);
    ch ("clipShape", "Clip Shape", { "HARD", "SOFT", "TUBE" }, 0);
    ch ("clipBand", "Clip Band", { "FULL", "LOW", "MID", "HIGH" }, 0);
    fl ("clipKnee", "Clip Knee", 0.f, 1.f, 0.44f, pct);
    tg ("clipMS", "Clip M/S", false);
    fl ("clipXLo", "Clip Low|Mid", 50.f, 1000.f, 200.f, hz, 200.f);
    fl ("clipXHi", "Clip Mid|High", 1000.f, 12000.f, 4000.f, hz, 4000.f);
    tg ("body", "Body", false);

    tg ("autoGain", "Auto Gain", false);
    tg ("noLatency", "No Latency", false);
    ch ("os", "Oversampling", { "x1", "x2", "x4", "x8" }, 1);
    return { p.begin(), p.end() };
}

bool HitrProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    auto in  = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

void HitrProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    maxBlock = juce::jmax (32, juce::jmin (samplesPerBlock, 2048));
    for (int c = 0; c < 2; ++c)
    {
        pitch[c].prepare (sr);
        shimmerShift[c].prepare (sr);
        wowDl[c].prepare ((int) (sr * 0.05));
        chorusDl[c].prepare ((int) (sr * 0.05));
        flangeDl[c].prepare ((int) (sr * 0.02));
        echoDl[c].prepare ((int) (sr * 8.5));
    }

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
    lowpass.prepare (spec);   lowpass.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    highpass.prepare (spec);  highpass.setType (juce::dsp::StateVariableTPTFilterType::highpass);
    sideSplit.prepare (spec); sideSplit.setType (juce::dsp::StateVariableTPTFilterType::lowpass);
    lowpass.setResonance (0.85f);
    highpass.setResonance (0.707f);
    sideSplit.setResonance (0.707f);
    bassShelf.prepare (sr, 160.0, 0.7, true);
    airShelf.prepare (sr, 7000.0, 0.7, false);

    reverb.prepare (sr);
    granular.prepare (sr);
    stutter.prepare (sr);
    dropout.prepare (sr);
    for (auto& e : toneEq) e.reset();
    ott.prepare (sr, 0.5);

    for (int k = 0; k < 4; ++k) prepareChain (k);
    // latence fixe : celle du x8, plus la place du garde-fou True Peak (1 ms + 16 éch., comme ravenn)
    guardLat = gdsp::Limiter::guardLatency (sr);   // = 1 ms + 16 éch. (P0.2 l'avait réservé)
    {
        ceilGuard.prepare (sr);
        gdsp::Limiter::Settings gs;   // mêmes réglages que la garde de plafond de ravenn 2.8.1+
        gs.ceilDb = outCeilDb;
        gs.lookMs = gdsp::Limiter::guardLookMs; gs.attackMs = gdsp::Limiter::guardLookMs; gs.releaseMs = 40.0;
        gs.linkT = gs.linkR = 1.0;
        gs.style = gdsp::Limiter::Transparent;
        gs.truePeak = true;
        ceilGuard.configure (gs);
        spCeil = std::pow (10.0, outCeilDb / 20.0);
        spRel = 1.0 / (0.08 * sr);
    }
    latTotal = chains[3].lat + guardLat;
    for (auto& ch : chains)
    {
        int size = 1;
        while (size < latTotal + maxBlock + 1) size <<= 1;
        for (auto& r : ch.ring) r.assign ((size_t) size, 0.0f);
        ch.ringMask = size - 1;
    }
    wNext.assign ((size_t) maxBlock, 0.0f);
    splitL.assign ((size_t) maxBlock, 0.0f);
    splitR.assign ((size_t) maxBlock, 0.0f);

    for (auto* s : { &mixSmooth, &widthSmooth, &grainSmooth, &outSmooth, &inSmooth })
        s->reset (sr, 0.05);
    inSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("in")->load()));
    bypassMix.reset (sr, 0.03);
    bypassMix.setCurrentAndTargetValue (apvts.getRawParameterValue ("sobriety")->load() > 0.5f ? 1.0f : 0.0f);

    dryBuf.setSize (2, maxBlock);
    {
        int size = 1;
        while (size < latTotal + maxBlock + 1) size <<= 1;
        latL.assign ((size_t) size, 0.0f);
        latR.assign ((size_t) size, 0.0f);
    }
    latW = 0;

    const bool noLat = apvts.getRawParameterValue ("noLatency")->load() > 0.5f;
    pathCur = noLat ? 4 : juce::jlimit (0, 3, (int) apvts.getRawParameterValue ("os")->load());
    pathNext = -1;
    resetDsp();
    latWanted.store (delayOf (pathCur));
    latencyShown.store (delayOf (pathCur));
    setLatencySamples (delayOf (pathCur));   // prepareToPlay : l'hôte s'attend à ce qu'on l'annonce ici
}

void HitrProcessor::prepareChain (int k)
{
    auto& ch = chains[(size_t) k];
    ch.os = std::make_unique<juce::dsp::Oversampling<float>> (
        2, (size_t) k, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
    ch.os->initProcessing ((size_t) maxBlock);
    ch.lat = (int) std::lround (ch.os->getLatencyInSamples());
    ch.rate = sr * (double) (1 << k);
    ch.thermal.prepare (ch.rate);
    ch.fattener.prepare (ch.rate);
    for (int c = 0; c < 2; ++c)
    {
        ch.bodyPeak[c].reset(); ch.bodyPeak[c].peak (ch.rate, 60.0, 0.6, 3.6);
        ch.clipF[c].reset(); ch.clipF[c].lastFs = -1;
        ch.dc1[c].reset(); ch.dc1[c].set (ch.rate, 8.0);
        ch.dc2[c].reset(); ch.dc2[c].set (ch.rate, 8.0);
    }
    ch.buf.setSize (2, maxBlock);
}

// remet une chaîne à zéro (sans allocation). copySlowFrom >= 0 : reprend les enveloppes lentes
// (rattrapage de niveau, détecteurs) d'une autre chaîne, pour que la nouvelle soit au bon niveau
// dès le fondu au lieu de remonter en ~200 ms.
void HitrProcessor::resetChain (int k, int copySlowFrom)
{
    auto& ch = chains[(size_t) k];
    ch.os->reset();
    ch.thermal.reset();
    ch.fattener.reset();
    for (int c = 0; c < 2; ++c)
    {
        ch.bodyPeak[c].reset(); ch.clipF[c].hp.reset(); ch.clipF[c].lp.reset();
        ch.dc1[c].reset(); ch.dc2[c].reset();
    }
    ch.rClip = ch.rBody = ch.rHeat = ch.rFat = gdsp::Ramp {};
    for (auto& r : ch.ring) std::fill (r.begin(), r.end(), 0.0f);
    ch.ringW = 0;
    ch.gr = ch.mod = 0.0f;
    if (copySlowFrom >= 0 && copySlowFrom != k)
    {
        const auto& o = chains[(size_t) copySlowFrom];
        ch.thermal.match = o.thermal.match;
        ch.thermal.e2 = o.thermal.e2;
        ch.thermal.dryPk = o.thermal.dryPk;
        ch.thermal.limG = o.thermal.limG;
        ch.fattener.match = o.fattener.match;
        ch.fattener.env = o.fattener.env;
    }
}

void HitrProcessor::startTransition (int target)
{
    const int cn = chainOf (target), cc = chainOf (pathCur);
    // pré-chauffe : le temps que la nouvelle chaîne (filtres de suréchantillonnage, retard, filtres
    // anti-continu) sorte un signal complet. Même chaîne (x1 <-> NO LATENCY) : fondu direct.
    const bool fresh = (pathNext < 0 || chainOf (pathNext) != cn) && cn != cc;
    if (fresh) resetChain (cn, cc);
    if (cn != cc) preroll = latTotal + chains[(size_t) cn].lat * 2 + (int) std::lround (0.05 * sr);
    else preroll = 0;
    // 2.0 (P0.4) : en sortant de NO LATENCY, le garde-fou repart de zéro : il lui faut sa propre
    // anticipation remplie (et un peu de marge) avant qu'on l'entende
    if (pathCur == 4 && target != 4) preroll = std::max (preroll, guardLat + (int) std::lround (0.01 * sr));
    pathNext = target;
    xfPos = 0;
    xfLen = juce::jmax (1, (int) std::lround ((target == 4 || pathCur == 4 ? 0.03 : 0.02) * sr));
}

void HitrProcessor::resetDsp()
{
    for (int c = 0; c < 2; ++c)
    {
        pitch[c].clear(); shimmerShift[c].clear();
        wowDl[c].clear(); chorusDl[c].clear(); flangeDl[c].clear(); echoDl[c].clear();
        phaser[c].clear(); drive[c].reset();
        echoLp[c] = lastVerb[c] = crushHold[c] = dcX[c] = dcY[c] = 0.0f;
    }
    lowpass.reset(); highpass.reset(); sideSplit.reset();
    bassShelf.reset(); airShelf.reset();
    reverb.clear();
    granular.clear();
    ott.reset();
    for (int k = 0; k < 4; ++k)
        if (chains[(size_t) k].os != nullptr) resetChain (k, -1);
    pathNext = -1; preroll = 0; xfPos = 0;
    std::fill (latL.begin(), latL.end(), 0.0f);
    std::fill (latR.begin(), latR.end(), 0.0f);
    compEnv = 0.0f;
    ceilGuard.reset(); guardActive = false; spActive = false; spGain = 1.0;
    agcIn = agcWet = 0.0f; agcGain = 1.0f;
    agIn = agOut = 0; autoG = 1.0;
    echoDelaySmooth = 0.0f;
    firstBlock = true;
}

static inline float lfo (float phase) { return std::sin (twoPi * phase); }
static inline void advance (float& ph, float hz, float sr) { ph += hz / sr; ph -= std::floor (ph); }

// une modulation de délai ne doit jamais désaccorder de plus de ~7 cents
static inline float capDepthMs (float depthMs, float rateHz, float maxDev = 0.004f)
{
    return juce::jmin (depthMs, maxDev / (twoPi * juce::jmax (0.01f, rateHz)) * 1000.0f);
}

// NO LATENCY : plafond -0,3 dBFS en crête ÉCHANTILLON seulement (pas d'anticipation possible sans
// latence : les crêtes entre les échantillons ne sont pas garanties). Attaque instantanée, retour 80 ms.
void HitrProcessor::protectSamplePeak (double* x) noexcept
{
    const double pk = std::max (std::abs (x[0]), std::abs (x[1]));
    const double need = pk > spCeil ? spCeil / pk : 1.0;
    spGain = std::min (need, spGain + (1.0 - spGain) * spRel);   // jamais au-dessus du plafond
    x[0] *= spGain; x[1] *= spGain;
}

struct HitrProcessor::StageParams
{
    double heatP = 0, tMove = 0, tMix = 1, thermTone = 0.5, fatAmt = 0, fatColor = 0.5, clipGain = 1, softK = 1, body = 0;
    double cLo[4] {}, cHi[4] {};
    int thType = 0, clipShape = 0, clipBand = 0;
    bool clipMS = false;
};

// une chaîne suréchantillonnée : copie l'entrée, la traite, écrit le résultat dans son retard
void HitrProcessor::runChain (int k, const float* L, const float* R, int n, const StageParams& sp, double phase0, double thermHz)
{
    auto& ch = chains[(size_t) k];
    float* bl = ch.buf.getWritePointer (0);
    float* br = ch.buf.getWritePointer (1);
    std::copy (L, L + n, bl);
    std::copy (R, R + n, br);
    float* chans[2] = { bl, br };
    juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
    auto up = ch.os->processSamplesUp (block);
    const int un = (int) up.getNumSamples();
    float* uL = up.getChannelPointer (0);
    float* uR = up.getChannelPointer (1);

    ch.thermal.setTone (sp.thermTone);
    ch.fattener.set (sp.fatAmt, sp.fatColor);
    for (auto& f : ch.clipF) f.set (ch.rate, sp.cLo[sp.clipBand], sp.cHi[sp.clipBand]);
    ch.rClip.set (sp.clipGain, un); ch.rBody.set (sp.body, un);
    ch.rHeat.set (sp.heatP, un); ch.rFat.set (sp.fatAmt, un);
    const int clipShape = sp.clipShape, clipBand = sp.clipBand, thType = sp.thType;
    const bool clipMS = sp.clipMS;
    const double softK = sp.softK, tMove = sp.tMove, tMix = sp.tMix;

    auto clipFn = [&] (double v)
    {
        switch (clipShape)
        {
            case 1:  return gdsp::shape::soft (v, softK);
            case 2:  return gdsp::shape::analog (v);
            default: return gdsp::shape::hard (v);
        }
    };

    const double tInc = thermHz / ch.rate;
    double ph = phase0;
    double grPre = 0, grPost = 0;
    double modShow = 0;
    for (int i = 0; i < un; ++i)
    {
        double x[2] = { uL[i], uR[i] };
        const double h = ch.rHeat.next(), fa = ch.rFat.next(), cg = ch.rClip.next(), bo = ch.rBody.next();

        {
            // toujours traités (même à 0) : leur rattrapage de niveau est prêt avant qu'on les monte
            const double lf = std::sin (twoPi * ph);
            ch.thermal.process (x, 2, h, thType, tMove, lf, tMix);
            if (h > 0.0005) modShow = lf * tMove;
        }
        ph += tInc; ph -= std::floor (ph);

        ch.fattener.process (x, 2, fa);

        if (bo > 0.0005)
        {
            for (int c = 0; c < 2; ++c) x[c] += bo * (ch.bodyPeak[c].process (x[c]) - x[c]);
            const double M = 0.5 * (x[0] + x[1]), S = 0.5 * (x[0] - x[1]) * (1.0 + 0.122 * bo);
            x[0] = M + S; x[1] = M - S;
        }

        if (clipMS && clipBand == 0)
        {
            const double l = ch.dc1[0].process (x[0]) * cg, r = ch.dc1[1].process (x[1]) * cg;
            grPre = std::max (grPre, std::max (std::abs (l), std::abs (r)));
            const double M = clipFn (0.5 * (l + r)), S = clipFn (0.5 * (l - r));
            x[0] = M + S; x[1] = M - S;
            for (int c = 0; c < 2; ++c)
            {
                if (clipShape == 2) x[c] = ch.dc2[c].process (x[c]);
                grPost = std::max (grPost, std::abs (x[c]));
            }
        }
        else
        {
            for (int c = 0; c < 2; ++c)
            {
                double v = ch.dc1[c].process (x[c]);
                if (clipBand == 0)
                {
                    v *= cg;
                    grPre = std::max (grPre, std::abs (v));
                    v = clipFn (v);
                    grPost = std::max (grPost, std::abs (v));
                }
                else
                {
                    const double b = ch.clipF[c].process (v);
                    const double bd = b * cg, cb = clipFn (bd);
                    grPre = std::max (grPre, std::abs (bd));
                    grPost = std::max (grPost, std::abs (cb));
                    v += cb / cg - b;
                }
                if (clipShape == 2) v = ch.dc2[c].process (v);
                x[c] = v;
            }
        }
        uL[i] = (float) x[0]; uR[i] = (float) x[1];
    }
    ch.rHeat.finish(); ch.rFat.finish(); ch.rClip.finish(); ch.rBody.finish();
    ch.os->processSamplesDown (block);

    for (int s = 0; s < n; ++s)
    {
        const int w = (ch.ringW + s) & ch.ringMask;
        ch.ring[0][(size_t) w] = bl[s];
        ch.ring[1][(size_t) w] = br[s];
    }
    const float gr = grPre > 1.0e-6 ? (float) juce::Decibels::gainToDecibels (grPost / grPre) : 0.0f;
    ch.gr = juce::jmin (0.0f, gr);
    ch.mod = (float) modShow;
}

void HitrProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int total = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    if (numOut == 0 || total == 0) return;
    if (numIn == 1 && numOut > 1)
        buffer.copyFrom (1, 0, buffer, 0, 0, total);
    for (int c = 2; c < numOut; ++c) buffer.clear (c, 0, total);

    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
            playing = pos->getIsPlaying();
        }
    bpm = juce::jlimit (30.0, 300.0, bpm);
    hostBpm.store ((float) bpm);

    float* L = buffer.getWritePointer (0);
    float* R = numOut > 1 ? buffer.getWritePointer (1) : nullptr;
    float tmpR[2048];
    for (int pos = 0; pos < total;)
    {
        const int n = juce::jmin (maxBlock, total - pos);
        float* r = R != nullptr ? R + pos : tmpR;
        if (R == nullptr) std::copy (L + pos, L + pos + n, tmpR);
        processChunk (L + pos, r, n, bpm, ppq, playing);
        ppq += (double) n / sr * bpm / 60.0;
        pos += n;
    }
}

void HitrProcessor::processChunk (float* L, float* R, int n, double bpm, double ppq, bool playing)
{
    auto P = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    const int   modeIdx   = juce::jlimit (0, numModes - 1, (int) P ("mode"));
    const int   layer[2]  = { (int) P ("mode2") - 1, (int) P ("mode3") - 1 };
    const float blend[2]  = { P ("blend2"), P ("blend3") };
    const bool  overdose  = P ("overdose") > 0.5f;
    const float dose      = P ("dose");
    const float trip      = P ("trip") * (overdose ? 1.35f : 1.0f);
    const bool  sync      = P ("sync") > 0.5f;
    const bool  transpose = P ("transpose") > 0.5f;
    const bool  freeze    = P ("freeze") > 0.5f;
    const float gSizeMul  = P ("gsize");
    const float gDensMul  = P ("gdens");
    const int   division  = (int) P ("division");
    const float delayMsP  = P ("delayms");
    const float widthFreq = P ("widthFreq");
    mixSmooth.setTargetValue (P ("mix"));
    outSmooth.setTargetValue (juce::Decibels::decibelsToGain (P ("output")));
    widthSmooth.setTargetValue (P ("width"));
    grainSmooth.setTargetValue (P ("grain") * (overdose ? 1.5f : 1.0f));
    bypassMix.setTargetValue (P ("sobriety") > 0.5f ? 1.0f : 0.0f);

    const float fs = (float) sr;
    const float beatSamples = (float) (60.0 / bpm) * fs;

    // signal sec gardé pour SOBRIÉTÉ et l'AUTO GAIN (avant IN : SOBRIÉTÉ = vraiment le son d'origine)
    for (int i = 0; i < n; ++i) { dryBuf.setSample (0, i, L[i]); dryBuf.setSample (1, i, R[i]); }

    // IN (comme ravenn) : gain d'entrée, tout le reste réagit à ce qu'on envoie
    inSmooth.setTargetValue (juce::Decibels::decibelsToGain (P ("in")));
    for (int i = 0; i < n; ++i) { const float g = inSmooth.getNextValue(); L[i] *= g; R[i] *= g; }

    auto quantise = [&] (float hz, float& beatsOut)
    {
        static const float divs[] = { 0.125f, 0.25f, 0.375f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f,
                                      6.0f, 8.0f, 12.0f, 16.0f, 24.0f, 32.0f, 48.0f, 64.0f };
        const float beats = (float) (bpm / 60.0) / juce::jmax (0.001f, hz);
        float best = divs[0], bestErr = 1.0e9f;
        for (float d : divs)
        {
            const float e = std::abs (std::log (beats / d));
            if (e < bestErr) { bestErr = e; best = d; }
        }
        beatsOut = best;
        return (float) (bpm / 60.0) / best;
    };

    // ---- substances fusionnées, dosées (OVERDOSE pousse au-delà), lissées ----
    int layers[2]; float weights[2];
    for (int k = 0; k < 2; ++k)
    {
        layers[k] = (layer[k] >= 0 && layer[k] < numModes && layer[k] != modeIdx) ? layer[k] : -1;
        weights[k] = blend[k];
    }
    const Values merged = mergeModes (modeIdx, layers, weights, 2);
    const auto neutral = neutralValues();
    const float doseEff = dose * (overdose ? 1.7f : 1.0f);
    const float k = firstBlock ? 1.0f : 1.0f - std::exp (-(float) n / (0.3f * fs));
    for (int i = 0; i < NUM_P; ++i)
    {
        float target = isDoseScaled (i) ? neutral[(size_t) i] + (merged[(size_t) i] - neutral[(size_t) i]) * doseEff
                                        : merged[(size_t) i];
        if (overdose)
        {
            if (i == CHAOS)   target += 0.35f;
            if (i == STUTTER) target += 0.15f;
            if (i == SHIMMER) target += 0.15f;
        }
        target = clampValue (i, target);
        cur[(size_t) i] += (target - cur[(size_t) i]) * k;
        if (firstBlock) live[(size_t) i] = cur[(size_t) i];
        step[(size_t) i] = (cur[(size_t) i] - live[(size_t) i]) / (float) n;
    }
    firstBlock = false;
    auto V = [this] (int i) { return live[(size_t) i]; };

    reverb.setParams (cur[VERB_SIZE], cur[VERB_DAMP]);
    highpass.setCutoffFrequency (juce::jmin (20.0f * std::pow (50.0f, cur[HP]), fs * 0.45f));
    sideSplit.setCutoffFrequency (juce::jlimit (20.0f, 1000.0f, widthFreq));

    float tremBeats = 0, panBeats = 0, filtBeats = 0;
    const float tremHz = sync ? quantise (cur[TREM_RATE] * trip, tremBeats) : cur[TREM_RATE] * trip;
    const float panHz  = sync ? quantise (cur[PAN_RATE]  * trip, panBeats)  : cur[PAN_RATE]  * trip;
    const float filtHz = sync ? quantise (cur[FLFO_RATE] * trip, filtBeats) : cur[FLFO_RATE] * trip;
    static const float thermBeats[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f };
    const float thermB = thermBeats[juce::jlimit (0, 5, (int) P ("thermRate"))];
    const float thermHz = (float) (bpm / 60.0) / thermB;
    if (playing)
    {
        auto lock = [ppq] (float& ph, float beats) { if (beats > 0) { const double x = ppq / beats; ph = (float) (x - std::floor (x)); } };
        if (sync) { lock (tremPh, tremBeats); lock (panPh, panBeats); lock (filtPh, filtBeats); }
        lock (thermPh, thermB);
    }

    float delayMs;
    if (sync)
    {
        float beats = divisionBeats (division);
        if (division == 0)
        {
            float best = 0.5f, bestErr = 1.0e9f;
            const float want = cur[DLY_MS] / 1000.0f * (float) (bpm / 60.0);
            for (int d = 1; d <= 12; ++d)
            {
                const float e = std::abs (std::log (want / divisionBeats (d)));
                if (e < bestErr) { bestErr = e; best = divisionBeats (d); }
            }
            beats = best;
        }
        delayMs = beats * (float) (60000.0 / bpm);
    }
    else
        delayMs = delayMsP >= 1.0f ? delayMsP : cur[DLY_MS];
    delayMs = juce::jlimit (5.0f, 8000.0f, delayMs);
    delayMsShown.store (delayMs);
    const float delayTarget = delayMs * fs / 1000.0f;
    if (echoDelaySmooth <= 0.0f) echoDelaySmooth = delayTarget;

    Granulizer::Settings gs;
    gs.sizeMs = juce::jlimit (10.0f, 1000.0f, cur[G_SIZE] * gSizeMul);
    float gHz = juce::jmax (0.5f, cur[G_DENS] * gDensMul);
    if (sync) { float b; gHz = quantise (gHz, b); }
    gs.intervalSamples = fs / gHz;
    gs.sprayMs = cur[G_SPRAY];
    gs.reverse = cur[G_REV];
    gs.feedback = juce::jlimit (0.0f, 0.85f, cur[G_FB]);
    gs.spread = cur[G_SPREAD];
    gs.pitchSet = juce::jlimit (0, 5, (int) std::round (merged[G_PITCH]));
    gs.transpose = transpose ? cur[PITCH] : 0.0f;
    gs.freeze = freeze;

    //==========================================================================
    // 1) MOTEUR DES SUBSTANCES (échantillon par échantillon)
    for (int s = 0; s < n; ++s)
    {
        for (size_t i = 0; i < (size_t) NUM_P; ++i) live[i] += step[i];

        const float inL = L[s], inR = R[s];
        float x[2] = { inL, inR };
        const float chaos = V (CHAOS);

        const float w0 = wander[0].next (0.7f * trip, fs);
        const float w1 = wander[1].next (1.3f * trip, fs);
        const float w2 = wander[2].next (2.1f * trip, fs);
        const float w3 = wander[3].next (0.4f * trip, fs);
        const float rateMod = juce::jmax (0.05f, 1.0f + chaos * 0.6f * w0);

        if ((s & 15) == 0)
        {
            const float baseLp = 20000.0f * std::pow (0.01f, V (LP));
            const float mod = std::pow (2.0f, (V (FLFO) * 2.5f) * (lfo (filtPh) + chaos * 0.5f * w3) - V (FLFO) * 1.25f);
            lowpass.setCutoffFrequency (juce::jlimit (60.0f, fs * 0.45f, baseLp * mod));
            const float pf = 250.0f * std::pow (2.0f, 3.5f * (0.5f + 0.5f * lfo (phaserPh)));
            const float t = std::tan (pi * juce::jmin (pf, fs * 0.45f) / fs);
            phaserCoef = (1.0f - t) / (1.0f + t);
            // shelfs grave / aigu de la substance (P0.1 : plus d'allocation, gain suivi en douceur)
            bassShelf.setGainDb (V (BASS));
            airShelf.setGainDb (V (AIR));
        }

        const float semis = transpose ? V (PITCH) + chaos * 0.5f * w1 : 0.0f;
        const float pitchBlend = juce::jlimit (0.0f, 1.0f, std::abs (semis) / 0.2f);
        const float ratio = std::pow (2.0f, semis / 12.0f);

        const float wowRate = V (WOW_RATE) * trip * rateMod;
        const float wowDepth = capDepthMs (V (WOW) * 0.35f, wowRate) * fs / 1000.0f;
        const float chRate = 0.45f * trip * rateMod;
        const float chDepth = capDepthMs (2.5f, chRate, 0.0035f) * fs / 1000.0f;
        const float flRate = V (FLANGE_RATE) * trip * rateMod;
        const float flDepth = capDepthMs (3.5f, flRate, 0.006f) * fs / 1000.0f;
        const float crush = V (CRUSH);

        for (int c = 0; c < 2; ++c)
        {
            float v = x[c];
            if (pitchBlend > 0.0f)
            {
                const float ps = pitch[c].process (v, ratio);
                v += (ps - v) * pitchBlend;
            }
            wowDl[c].push (v);
            if (wowDepth > 0.05f)
                v = wowDl[c].read (1.0f + wowDepth * (0.5f + 0.5f * lfo (wowPh + 0.08f * (float) c)));

            chorusDl[c].push (v);
            if (V (CHORUS) > 0.001f)
            {
                const float base = 9.0f * fs / 1000.0f;
                const float a = chorusDl[c].read (base + chDepth * (0.5f + 0.5f * lfo (chorusPh + 0.25f * (float) c)));
                const float b = chorusDl[c].read (base * 1.6f + chDepth * (0.5f + 0.5f * lfo (chorusPh + 0.5f + 0.25f * (float) c)));
                v = v * (1.0f - 0.35f * V (CHORUS)) + (a + b) * 0.4f * V (CHORUS);
            }
            {
                const float d = 0.6f * fs / 1000.0f + flDepth * (0.5f + 0.5f * lfo (flangePh + 0.15f * (float) c));
                const float fl = flangeDl[c].read (d);
                flangeDl[c].push (v + fl * 0.7f * V (FLANGE));
                if (V (FLANGE) > 0.001f)
                    v = v * (1.0f - 0.35f * V (FLANGE)) + fl * 0.65f * V (FLANGE);
            }
            if (V (PHASER) > 0.001f)
            {
                const float ph = phaser[c].process (v, phaserCoef);
                v = v * (1.0f - 0.5f * V (PHASER)) + ph * 0.5f * V (PHASER);
            }
            if (V (RING) > 0.001f)
                v = v * (1.0f - V (RING)) + v * std::sin (twoPi * ringPh) * V (RING) * 1.4f;
            if (V (DRIVE) > 0.001f)
            {
                const float kd = 1.0f + V (DRIVE) * 7.0f;
                v = drive[c].process (v * kd) / kd * (1.0f + V (DRIVE) * 2.0f);
            }
            else drive[c].x1 = 0.0f;
            if (crush > 0.001f)
            {
                const float bits = 16.0f - crush * 12.0f;
                const float stp = std::pow (2.0f, -(bits - 1.0f));
                if (c == 0) crushCount += 1.0f;
                const float factor = 1.0f + crush * 14.0f;
                if (crushCount >= factor)
                {
                    crushHold[c] = std::round (v / stp) * stp;
                    if (c == 1) crushCount -= factor;
                }
                v = v * (1.0f - crush) + crushHold[c] * crush;
            }
            v = highpass.processSample (c, v);
            v = lowpass.processSample (c, v);
            v = (float) bassShelf.process (c, v);
            v = (float) airShelf.process (c, v);
            x[c] = v;
        }

        {
            const float gm = juce::jlimit (0.0f, 1.0f, V (G_MIX) * grainSmooth.getNextValue() * 2.0f);
            float gl = 0.0f, gr = 0.0f;
            granular.process (x[0], x[1], gl, gr, gs);
            if (gm > 0.0005f)
            {
                const float dryKeep = freeze ? 1.0f - gm : 1.0f - 0.5f * gm;
                x[0] = x[0] * dryKeep + gl * gm;
                x[1] = x[1] * dryKeep + gr * gm;
            }
        }

        if (V (COMP) > 0.001f)
        {
            const float lev = juce::jmax (std::abs (x[0]), std::abs (x[1]));
            const float coef = lev > compEnv ? 1.0f - std::exp (-1.0f / (0.003f * fs)) : 1.0f - std::exp (-1.0f / (0.12f * fs));
            compEnv += (lev - compEnv) * coef;
            const float levDb = juce::Decibels::gainToDecibels (compEnv + 1.0e-6f);
            const float thr = -6.0f - 30.0f * V (COMP);
            const float ratioC = 1.0f + V (COMP) * 11.0f;
            const float over = levDb - thr;
            const float knee = 6.0f;
            float gr = 0.0f;
            if (over > knee * 0.5f) gr = over * (1.0f - 1.0f / ratioC);
            else if (over > -knee * 0.5f) { const float o = over + knee * 0.5f; gr = (1.0f - 1.0f / ratioC) * o * o / (2.0f * knee); }
            const float g = juce::Decibels::decibelsToGain (V (COMP) * 8.0f - gr);
            x[0] *= g; x[1] *= g;
        }

        stutter.process (x[0], x[1], V (STUTTER), chaos, sync ? beatSamples : 0.0f);

        {
            echoDelaySmooth += (delayTarget - echoDelaySmooth) * (1.0f / (0.08f * fs));
            const float d = juce::jlimit (2.0f, (float) echoDl[0].size() - 8.0f, echoDelaySmooth);
            const float eL = echoDl[0].read (d), eR = echoDl[1].read (d);
            echoLp[0] += (eR - echoLp[0]) * 0.35f;
            echoLp[1] += (eL - echoLp[1]) * 0.35f;
            const float fb = juce::jlimit (0.0f, 0.9f, V (DLY_FB));
            echoDl[0].push (x[0] + echoLp[0] * fb);
            echoDl[1].push (x[1] + echoLp[1] * fb);
            x[0] += eL * V (DLY);
            x[1] += eR * V (DLY);
        }

        {
            float vl = x[0], vr = x[1];
            if (V (SHIMMER) > 0.001f)
            {
                vl += std::tanh (shimmerShift[0].process (lastVerb[0], 2.0f)) * V (SHIMMER) * 0.55f;
                vr += std::tanh (shimmerShift[1].process (lastVerb[1], 2.0f)) * V (SHIMMER) * 0.55f;
            }
            float ol, orr;
            reverb.process (vl, vr, ol, orr);
            lastVerb[0] = ol; lastVerb[1] = orr;
            const float wet = juce::jmax (V (VERB), V (SHIMMER) * 0.6f);
            x[0] = x[0] * (1.0f - 0.45f * wet) + ol * wet;
            x[1] = x[1] * (1.0f - 0.45f * wet) + orr * wet;
        }

        if (V (TREM) > 0.001f)
        {
            const float g = 1.0f - V (TREM) * (0.5f + 0.5f * lfo (tremPh));
            x[0] *= g; x[1] *= g;
        }
        if (V (PAN) > 0.001f)
        {
            const float pn = juce::jlimit (-1.0f, 1.0f, V (PAN) * (lfo (panPh) * (1.0f - chaos) + w2 * chaos));
            const float a = (pn + 1.0f) * pi * 0.25f;
            x[0] *= std::cos (a) * juce::MathConstants<float>::sqrt2;
            x[1] *= std::sin (a) * juce::MathConstants<float>::sqrt2;
        }
        {
            const float g = dropout.next (V (DROPOUT));
            x[0] *= g; x[1] *= g;
        }

        // WIDTH : largeur du mode x WIDTH ; sous WIDTH FREQ les basses ne sont jamais élargies
        {
            const float wv = juce::jlimit (0.0f, 3.0f, V (WIDTH) * widthSmooth.getNextValue());
            const float m = 0.5f * (x[0] + x[1]);
            const float side = 0.5f * (x[0] - x[1]);
            const float sideLow = sideSplit.processSample (0, side);
            const float sd = (side - sideLow) * wv + sideLow * juce::jmin (1.0f, wv);
            x[0] = m + sd; x[1] = m - sd;
        }

        // niveau des substances (largeur comprise) : même volume perçu d'un mode ou d'un mélange à l'autre
        {
            const float a = 1.0f / (0.4f * fs);
            agcIn  += (0.5f * (inL * inL + inR * inR) - agcIn) * a;
            agcWet += (0.5f * (x[0] * x[0] + x[1] * x[1]) - agcWet) * a;
            if (agcIn > 1.0e-6f && agcWet > 1.0e-9f)
            {
                const float want = juce::jlimit (0.1f, 8.0f, std::sqrt (agcIn / agcWet));
                agcGain += (want - agcGain) * (1.0f / (0.15f * fs));
            }
            x[0] *= agcGain; x[1] *= agcGain;
        }

        const float mx = mixSmooth.getNextValue();
        const float dryG = std::cos (mx * pi * 0.5f), wetG = std::sin (mx * pi * 0.5f);
        float o[2] = { inL * dryG + x[0] * wetG, inR * dryG + x[1] * wetG };
        if (! std::isfinite (o[0]) || ! std::isfinite (o[1])) { o[0] = o[1] = 0.0f; resetDsp(); }
        for (int c = 0; c < 2; ++c)
        {
            const float y = o[c] - dcX[c] + 0.9997f * dcY[c];
            dcX[c] = o[c]; dcY[c] = y; o[c] = y;
        }
        L[s] = o[0]; R[s] = o[1];

        advance (wowPh,    wowRate, fs);
        advance (chorusPh, chRate, fs);
        advance (flangePh, flRate, fs);
        advance (phaserPh, V (PHASER_RATE) * trip * rateMod, fs);
        advance (ringPh,   V (RING_HZ) * (1.0f + chaos * 0.3f * w1), fs);
        advance (tremPh,   sync ? tremHz : tremHz * rateMod, fs);
        advance (panPh,    sync ? panHz : panHz * rateMod, fs);
        advance (filtPh,   sync ? filtHz : filtHz * rateMod, fs);
    }

    //==========================================================================
    // 2) TONE + OTT (fréquence d'origine)
    {
        const double tTilt = P ("tone"), tLow = P ("toneLow"), tAir = P ("toneAir");
        const bool toneOn = std::abs (tTilt) > 0.01 || std::abs (tLow) > 0.01 || std::abs (tAir) > 0.01;
        for (auto& e : toneEq) e.set (sr, tTilt, tLow, tAir);
        rOtt.set (P ("ott"), n);
        ott.setTime (sr, P ("ottTime"));
        const double bandAmt[3] = { P ("ottLow"), P ("ottMid"), P ("ottHigh") };
        for (int s = 0; s < n; ++s)
        {
            double x[2] = { L[s], R[s] };
            if (toneOn) { x[0] = toneEq[0].process (x[0]); x[1] = toneEq[1].process (x[1]); }
            const double depth = rOtt.next();
            if (depth > 0.0005) ott.process (x, 2, depth, bandAmt);
            L[s] = (float) x[0]; R[s] = (float) x[1];
        }
        rOtt.finish();
    }

    //==========================================================================
    // 3) THERMAL -> FATTENER -> BODY -> CLIPPER, suréchantillonnés (2.0 : latence fixe, voir OsChain)
    int dA = 0, dB = 0;
    bool switchDone = false, split = false, curNL = false, nextNL = false;
    {
        StageParams sp;
        sp.heatP = juce::jlimit (0.0f, 1.0f, P ("heat") + (overdose ? 0.35f : 0.0f));
        sp.thType = juce::jlimit (0, 5, (int) P ("thermType"));
        sp.tMove = P ("thermMove"); sp.tMix = P ("thermMix"); sp.thermTone = P ("thermTone");
        sp.fatAmt = P ("fatten"); sp.fatColor = P ("fatColor");
        sp.clipGain = juce::Decibels::decibelsToGain ((double) P ("clip"));
        sp.clipShape = (int) P ("clipShape"); sp.clipBand = (int) P ("clipBand");
        sp.clipMS = P ("clipMS") > 0.5f;
        sp.softK = 1.0 - 0.9 * P ("clipKnee");
        const double xl = P ("clipXLo"), xh = juce::jmax ((double) P ("clipXHi"), xl * 1.5);
        sp.cLo[0] = 0.0; sp.cLo[1] = 0.0; sp.cLo[2] = xl;  sp.cLo[3] = xh;
        sp.cHi[0] = 0.0; sp.cHi[1] = xl;  sp.cHi[2] = xh;  sp.cHi[3] = 0.0;
        sp.body = P ("body") > 0.5f ? 1.0 : 0.0;

        // chemin voulu ; une transition en cours va au bout de son fondu avant d'en lancer une autre
        const bool noLat = P ("noLatency") > 0.5f;
        const int target = noLat ? 4 : juce::jlimit (0, 3, (int) P ("os"));
        if (pathNext < 0) { if (target != pathCur) startTransition (target); }
        else if (preroll > 0 && target != pathNext)
        {
            if (target == pathCur) pathNext = -1;   // retour avant le fondu : rien n'a été entendu
            else startTransition (target);
        }
        latWanted.store (delayOf (target));   // annoncée à l'hôte par le minuteur, jamais d'ici

        const int cA = chainOf (pathCur);
        const int cB = pathNext >= 0 ? chainOf (pathNext) : -1;
        const double ph0 = thermPh;
        runChain (cA, L, R, n, sp, ph0, thermHz);
        if (cB >= 0 && cB != cA) runChain (cB, L, R, n, sp, ph0, thermHz);

        auto& A = chains[(size_t) cA];
        const int padA = padOf (pathCur);
        const int padB = pathNext >= 0 ? padOf (pathNext) : padA;
        dA = delayOf (pathCur);
        dB = pathNext >= 0 ? delayOf (pathNext) : dA;
        curNL = pathCur == 4;
        nextNL = pathNext == 4;
        // 2.0 (P0.4) : entre NO LATENCY et x1..x8, les deux chemins n'ont pas la même protection de
        // sortie : on les garde séparés (L/R = chemin actuel, split = chemin entrant) jusqu'à l'étape 4
        split = pathNext >= 0 && curNL != nextNL;
        float wt = 0.0f;
        for (int s = 0; s < n; ++s)
        {
            const int ia = (A.ringW + s - padA) & A.ringMask;
            float o0 = A.ring[0][(size_t) ia], o1 = A.ring[1][(size_t) ia];
            wt = 0.0f;
            if (pathNext >= 0)
            {
                if (preroll > 0) --preroll;
                else { if (xfPos < xfLen) ++xfPos; wt = (float) xfPos / (float) xfLen; }
            }
            wNext[(size_t) s] = wt;
            if (split || wt > 0.0f)
            {
                const auto& B = chains[(size_t) cB];
                const int ib = (B.ringW + s - padB) & B.ringMask;
                const float b0 = B.ring[0][(size_t) ib], b1 = B.ring[1][(size_t) ib];
                if (split) { splitL[(size_t) s] = b0; splitR[(size_t) s] = b1; }
                else { o0 += wt * (b0 - o0); o1 += wt * (b1 - o1); }
            }
            L[s] = o0; R[s] = o1;
        }
        A.ringW = (A.ringW + n) & A.ringMask;
        if (cB >= 0 && cB != cA) { auto& B = chains[(size_t) cB]; B.ringW = (B.ringW + n) & B.ringMask; }
        switchDone = pathNext >= 0 && preroll == 0 && xfPos >= xfLen;

        const auto& M = (cB >= 0 && wt >= 0.5f) ? chains[(size_t) cB] : A;
        clipGrDb.store (M.gr);
        thermalMod.store (M.mod);
        const double ph = (double) thermPh + (double) n * (double) thermHz / sr;
        thermPh = (float) (ph - std::floor (ph));
    }

    //==========================================================================
    // 4) SORTIE : gain, AUTO GAIN, garde-fou, SOBRIÉTÉ (fondu, latence compensée)
    {
        const bool autoGain = P ("autoGain") > 0.5f;
        const double ag = 1.0 - std::exp (-1.0 / (1.2 * sr));
        const int latSize = (int) latL.size(), latMask = latSize - 1;
        // le garde-fou tourne dès qu'un chemin x1..x8 est en jeu ; repart de zéro s'il était arrêté
        // (en NO LATENCY), pendant la pré-chauffe du changement de mode
        const bool needGuard = ! curNL || (pathNext >= 0 && ! nextNL);
        const bool needSP = curNL || split;
        if (needGuard && ! guardActive) ceilGuard.reset();
        if (needSP && ! spActive) spGain = 1.0;
        guardActive = needGuard; spActive = needSP;
        double sumSq = 0.0;
        for (int s = 0; s < n; ++s)
        {
            const float dL = dryBuf.getSample (0, s), dR = dryBuf.getSample (1, s);
            const float og = outSmooth.getNextValue();
            const float wn = wNext[(size_t) s];
            double a[2] = { L[s] * og, R[s] * og };
            double bb[2] = { 0.0, 0.0 };
            if (split) { bb[0] = splitL[(size_t) s] * og; bb[1] = splitR[(size_t) s] * og; }
            const double m0 = split ? a[0] + wn * (bb[0] - a[0]) : a[0];
            const double m1 = split ? a[1] + wn * (bb[1] - a[1]) : a[1];

            agIn  += ag * (0.5 * (dL * dL + dR * dR) - agIn);
            agOut += ag * (0.5 * (m0 * m0 + m1 * m1) - agOut);
            if (autoGain && agIn > 1e-9 && agOut > 1e-9)
                autoG += (1.0 / (0.3 * sr)) * (juce::jlimit (0.0625, 16.0, std::sqrt (agIn / agOut)) - autoG);
            else if (! autoGain)
                autoG += (1.0 / (0.05 * sr)) * (1.0 - autoG);
            for (int c = 0; c < 2; ++c) { a[c] *= autoG; bb[c] *= autoG; }

            // 2.0 (P0.4) : protection de sortie, avant SOBRIÉTÉ (le bypass reste le signal d'origine)
            if (needGuard) ceilGuard.process (curNL ? bb : a, 2);
            if (needSP) protectSamplePeak (curNL ? a : bb);
            float o[2] = { (float) (split ? a[0] + wn * (bb[0] - a[0]) : a[0]),
                           (float) (split ? a[1] + wn * (bb[1] - a[1]) : a[1]) };

            // signal sec retardé de la latence annoncée (pendant un changement de mode : même fondu que le traité)
            latL[(size_t) latW] = dL; latR[(size_t) latW] = dR;
            const int ra = (latW - dA + latSize) & latMask, rb = (latW - dB + latSize) & latMask;
            latW = (latW + 1) & latMask;
            const float sL = latL[(size_t) ra] + wn * (latL[(size_t) rb] - latL[(size_t) ra]);
            const float sR = latR[(size_t) ra] + wn * (latR[(size_t) rb] - latR[(size_t) ra]);
            const float b = bypassMix.getNextValue();
            o[0] = o[0] * (1.0f - b) + sL * b;
            o[1] = o[1] * (1.0f - b) + sR * b;

            L[s] = juce::jlimit (-1.0f, 1.0f, o[0]);
            R[s] = juce::jlimit (-1.0f, 1.0f, o[1]);
            sumSq += 0.5 * (L[s] * L[s] + R[s] * R[s]);
        }
        autoGainDb.store ((float) juce::Decibels::gainToDecibels (autoG));
        const float rms = (float) std::sqrt (sumSq / (double) n);
        outputLevel.store (juce::jmax (rms, outputLevel.load() * 0.85f));
    }
    if (switchDone) { pathCur = pathNext; pathNext = -1; }
}

//==============================================================================
void HitrProcessor::setParam (const juce::String& id, float value)
{
    if (auto* rp = apvts.getParameter (id))
    {
        rp->beginChangeGesture();
        rp->setValueNotifyingHost (rp->convertTo0to1 (value));
        rp->endChangeGesture();
    }
}

void HitrProcessor::toggleLayer (int m)
{
    const int primary = (int) apvts.getRawParameterValue ("mode")->load();
    if (m == primary) return;
    const int l2 = (int) apvts.getRawParameterValue ("mode2")->load() - 1;
    const int l3 = (int) apvts.getRawParameterValue ("mode3")->load() - 1;
    undo.beginNewTransaction ("Layer");
    if (l2 == m) { setParam ("mode2", 0.f); return; }
    if (l3 == m) { setParam ("mode3", 0.f); return; }
    if (l2 < 0) setParam ("mode2", (float) (m + 1));
    else if (l3 < 0) setParam ("mode3", (float) (m + 1));
    else setParam ("mode3", (float) (m + 1));   // les deux couches sont prises : la 3e est remplacée
}

void HitrProcessor::randomize()
{
    juce::Random r;
    undo.beginNewTransaction ("Randomize");
    auto pick = [&] (float lo, float hi) { return lo + (hi - lo) * r.nextFloat(); };
    const int primary = r.nextInt (numModes);
    setParam ("mode", (float) primary);
    setParam ("mode2", r.nextFloat() < 0.55f ? (float) (r.nextInt (numModes) + 1) : 0.f);
    setParam ("blend2", pick (0.2f, 0.8f));
    setParam ("mode3", r.nextFloat() < 0.25f ? (float) (r.nextInt (numModes) + 1) : 0.f);
    setParam ("blend3", pick (0.2f, 0.7f));
    setParam ("dose", pick (0.45f, 1.0f));
    setParam ("grain", pick (0.2f, 0.85f));
    setParam ("gsize", std::pow (2.0f, pick (-1.2f, 1.2f)));
    setParam ("gdens", std::pow (2.0f, pick (-1.0f, 1.0f)));
    setParam ("width", pick (0.7f, 1.6f));
    setParam ("heat", r.nextFloat() < 0.5f ? 0.f : pick (0.1f, 0.6f));
    setParam ("thermType", (float) r.nextInt (6));
    setParam ("thermMove", pick (0.f, 0.8f));
    setParam ("thermTone", pick (0.25f, 0.75f));
    setParam ("fatten", r.nextFloat() < 0.6f ? 0.f : pick (0.05f, 0.4f));
    setParam ("ott", r.nextFloat() < 0.6f ? 0.f : pick (0.1f, 0.45f));
    setParam ("tone", pick (-3.f, 3.f));
    undo.beginNewTransaction();
    presets.setCurrentName (juce::String::fromUTF8 (u8"Aléatoire"));
}

//==============================================================================
void HitrProcessor::copySlotTo (int dest)
{
    const juce::ScopedLock sl (abLock);
    if (dest < 0 || dest > 3 || dest == abSlot) return;
    abState[(size_t) dest] = apvts.copyState();
}

bool HitrProcessor::slotHasState (int slot) const
{
    const juce::ScopedLock sl (abLock);
    return slot == abSlot || (slot >= 0 && slot < 4 && abState[(size_t) slot].isValid());
}

void HitrProcessor::selectSlot (int slot)
{
    juce::ValueTree next;
    {
        const juce::ScopedLock sl (abLock);
        if (slot < 0 || slot > 3 || slot == abSlot) return;
        abState[(size_t) abSlot] = apvts.copyState();
        abSlot = slot;
        if (abState[(size_t) abSlot].isValid()) next = abState[(size_t) abSlot].createCopy();
    }
    // hors du verrou : replaceState prévient l'hôte et l'interface
    if (next.isValid()) apvts.replaceState (next);
}

juce::AudioProcessorEditor* HitrProcessor::createEditor() { return new HitrEditor (*this); }

void HitrProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto st = apvts.copyState();
    st.setProperty ("presetName", presets.getCurrent(), nullptr);
    // 2.0 (P0.3, comme ravenn 2.8.2) : slots A/B/C/D enregistrés dans le projet. Le slot actif est
    // l'état lui-même ; les autres vont dans un enfant "AB" (ignoré par les versions précédentes).
    juce::ValueTree ab ("AB");
    {
        const juce::ScopedLock sl (abLock);
        ab.setProperty ("cur", abSlot, nullptr);
        for (int k = 0; k < 4; ++k)
            if (k != abSlot && abState[(size_t) k].isValid())
            {
                juce::ValueTree slot ("slot");
                slot.setProperty ("i", k, nullptr);
                slot.appendChild (abState[(size_t) k].createCopy(), nullptr);
                ab.appendChild (slot, nullptr);
            }
    }
    st.appendChild (ab, nullptr);
    if (auto xml = st.createXml())
        copyXmlToBinary (*xml, dest);
}

void HitrProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto st = juce::ValueTree::fromXml (*xml);
            // 2.0 (P0.3) : slots A/B/C/D. Un projet d'avant 2.0 n'a pas d'enfant "AB" : les slots
            // restent comme avant (comportement inchangé).
            const auto ab = st.getChildWithName ("AB");
            if (ab.isValid())
            {
                st.removeChild (ab, nullptr);   // ne doit pas entrer dans l'état des paramètres
                const juce::ScopedLock sl (abLock);
                for (auto& s : abState) s = {};
                abSlot = juce::jlimit (0, 3, (int) ab.getProperty ("cur", 0));
                for (auto slot : ab)
                {
                    const int k = (int) slot.getProperty ("i", -1);
                    if (k < 0 || k > 3 || k == abSlot || slot.getNumChildren() == 0) continue;
                    auto s = slot.getChild (0).createCopy();
                    if (! s.hasType (apvts.state.getType())) continue;
                    for (int c = s.getNumChildren(); --c >= 0;)   // jamais d'"AB" imbriqué
                        if (s.getChild (c).hasType ("AB")) s.removeChild (c, nullptr);
                    abState[(size_t) k] = s;
                }
            }
            if (st.hasProperty ("presetName")) presets.setCurrentName (st["presetName"].toString());
            apvts.replaceState (st);
            undo.clearUndoHistory();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new HitrProcessor(); }
