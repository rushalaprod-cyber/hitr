#pragma once
// Section "master" de h.i.t.r : filtres, TONE, OTT, Sausage Fattener, THERMAL et
// le clipper de ravenn (mêmes formes HARD / SOFT / TUBE, genou, bande, M/S, BODY).
// Filtres, OTT, Fattener et formes de clip repris tels quels de ravenn.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace gdsp
{
constexpr double pi = 3.14159265358979323846;

//==============================================================================
// Biquad (formules RBJ), forme directe transposée II, en double.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double s1 = 0, s2 = 0;

    void reset() noexcept { s1 = s2 = 0; }
    inline double process (double x) noexcept
    {
        const double y = b0 * x + s1;
        s1 = b1 * x - a1 * y + s2;
        s2 = b2 * x - a2 * y;
        return y;
    }
    void set (double nb0, double nb1, double nb2, double na0, double na1, double na2) noexcept
    {
        const double inv = 1.0 / na0;
        b0 = nb0 * inv; b1 = nb1 * inv; b2 = nb2 * inv;
        a1 = na1 * inv; a2 = na2 * inv;
    }
    static double clampF (double fs, double f) noexcept { return std::clamp (f, 1.0, fs * 0.49); }

    void lowpass (double fs, double f, double q) noexcept
    {
        const double w = 2 * pi * clampF (fs, f) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void highpass (double fs, double f, double q) noexcept
    {
        const double w = 2 * pi * clampF (fs, f) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
    }
    void peak (double fs, double f, double q, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2 * pi * clampF (fs, f) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf (double fs, double f, double q, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2 * pi * clampF (fs, f) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        const double sq = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) - (A - 1) * c + sq), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq),
             (A + 1) + (A - 1) * c + sq, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq);
    }
    void highShelf (double fs, double f, double q, double gainDb) noexcept
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w = 2 * pi * clampF (fs, f) / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        const double sq = 2 * std::sqrt (A) * al;
        set (A * ((A + 1) + (A - 1) * c + sq), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq),
             (A + 1) - (A - 1) * c + sq, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq);
    }
};

//==============================================================================
// 2.0 (P0.1) : shelf grave / aigu des substances, SANS allocation (avant : objets
// juce::dsp::IIR::Coefficients créés à chaque bloc pendant les transitions).
// Mêmes formules que makeLowShelf / makeHighShelf de JUCE (RBJ), calculées en double.
// L'appelant passe le gain déjà lissé (valeur de substance interpolée à l'échantillon)
// toutes les 16 échantillons : les coefficients avancent par petits pas, sans saut.
struct Shelf
{
    Biquad ch[2];
    double fs = 48000.0, freq = 1000.0, q = 0.7, gainDb = 0.0;
    bool low = true;

    void prepare (double sampleRate, double f, double quality, bool isLow) noexcept
    {
        fs = sampleRate; freq = f; q = quality; low = isLow;
        gainDb = 1.0e9;   // force le calcul
        setGainDb (0.0);
        reset();
    }
    void reset() noexcept { ch[0].reset(); ch[1].reset(); }
    void setGainDb (double g) noexcept
    {
        if (std::abs (g - gainDb) < 1.0e-4) return;
        gainDb = g;
        if (low) ch[0].lowShelf (fs, freq, q, g);
        else     ch[0].highShelf (fs, freq, q, g);
        ch[1].b0 = ch[0].b0; ch[1].b1 = ch[0].b1; ch[1].b2 = ch[0].b2;
        ch[1].a1 = ch[0].a1; ch[1].a2 = ch[0].a2;
    }
    inline double process (int c, double x) noexcept { return ch[c].process (x); }
};

// Linkwitz-Riley 24 dB/oct
struct LR4
{
    Biquad a, b;
    void setLowpass (double fs, double f) noexcept  { a.lowpass (fs, f, 0.7071067811865476);  b.lowpass (fs, f, 0.7071067811865476); }
    void setHighpass (double fs, double f) noexcept { a.highpass (fs, f, 0.7071067811865476); b.highpass (fs, f, 0.7071067811865476); }
    inline double process (double x) noexcept { return b.process (a.process (x)); }
    void reset() noexcept { a.reset(); b.reset(); }
};

// Filtre de bande : passe-haut (si lowHz > 0) puis passe-bas (si highHz > 0).
struct BandFilter
{
    LR4 hp, lp;
    bool useHP = false, useLP = false;
    double lastLo = -1, lastHi = -1, lastFs = -1;
    void set (double fs, double lowHz, double highHz) noexcept
    {
        if (lowHz == lastLo && highHz == lastHi && fs == lastFs) return;
        lastLo = lowHz; lastHi = highHz; lastFs = fs;
        useHP = lowHz > 0; useLP = highHz > 0;
        if (useHP) hp.setHighpass (fs, lowHz);
        if (useLP) lp.setLowpass (fs, highHz);
    }
    inline double process (double x) noexcept
    {
        if (useHP) x = hp.process (x);
        if (useLP) x = lp.process (x);
        return x;
    }
    void reset() noexcept { hp.reset(); lp.reset(); }
};

// Rampe linéaire pour lisser les paramètres (pas de "zipper noise").
struct Ramp
{
    double cur = 0, tgt = 0, stp = 0;
    bool first = true;
    void set (double t, int n) noexcept
    {
        if (first) { cur = tgt = t; stp = 0; first = false; return; }
        tgt = t;
        stp = n > 0 ? (tgt - cur) / n : 0.0;
        if (stp == 0.0) cur = tgt;
    }
    inline double next() noexcept { cur += stp; return cur; }
    void finish() noexcept { cur = tgt; stp = 0; }
};

struct DCBlock
{
    double x1 = 0, y1 = 0, R = 0.9995;
    void set (double fs, double f) noexcept { R = 1.0 - 2.0 * pi * f / fs; }
    inline double process (double x) noexcept { const double y = x - x1 + R * y1; x1 = x; y1 = y; return y; }
    void reset() noexcept { x1 = y1 = 0; }
};

// TONE : tilt (pivot 1 kHz) + low shelf 100 Hz + air 12 kHz (ColorEQ de ravenn).
struct ColorEQ
{
    Biquad tLo, tHi, low, air;
    double lt = 1e9, ll = 1e9, la = 1e9;
    void set (double fs, double tiltDb, double lowDb, double airDb) noexcept
    {
        if (tiltDb == lt && lowDb == ll && airDb == la) return;
        lt = tiltDb; ll = lowDb; la = airDb;
        tLo.lowShelf (fs, 1000.0, 0.5, -tiltDb * 0.5);
        tHi.highShelf (fs, 1000.0, 0.5, tiltDb * 0.5);
        low.lowShelf (fs, 100.0, 0.707, lowDb);
        air.highShelf (fs, 12000.0, 0.707, airDb);
    }
    inline double process (double x) noexcept { return air.process (low.process (tHi.process (tLo.process (x)))); }
    void reset() noexcept { tLo.reset(); tHi.reset(); low.reset(); air.reset(); lt = ll = la = 1e9; }
};

//==============================================================================
// Formes de clip (ravenn)
namespace shape
{
    inline double hard (double x) noexcept { return std::clamp (x, -1.0, 1.0); }
    inline double soft (double x, double k) noexcept
    {
        const double a = std::abs (x);
        if (a <= k) return x;
        const double s = k + (1.0 - k) * std::tanh ((a - k) / (1.0 - k));
        return x < 0 ? -s : s;
    }
    inline double analog (double x) noexcept { return std::tanh (x + 0.12 * x * x / (1.0 + x * x)); }
    inline double asym (double x, double drive, double bias) noexcept
    {
        const double tb = std::tanh (bias);
        const double slope = 1.0 - tb * tb;
        return (std::tanh (drive * x + bias) - tb) / (drive * slope);
    }
}

//==============================================================================
// OTT (ravenn) : compression multibande haut + bas, 3 bandes 88 Hz / 2,5 kHz.
struct OTT
{
    static constexpr int nb = 3;
    std::array<std::array<LR4, 2>, 2> split;
    std::array<double, nb> env {}, gDb {};
    double att = 0, rel = 0, gS = 0, xLo = 0, xHi = 0, lastTime = -1;

    void prepare (double fs, double timeAmt) noexcept
    {
        xLo = xHi = 0;
        for (int c = 0; c < 2; ++c) { split[0][(size_t) c].setLowpass (fs, 88.0); split[1][(size_t) c].setLowpass (fs, 2500.0); }
        lastTime = -1;
        setTime (fs, timeAmt);
    }
    void setTime (double fs, double timeAmt) noexcept
    {
        if (timeAmt == lastTime) return;
        lastTime = timeAmt;
        const double tf = std::pow (10.0, (timeAmt - 0.5) * 1.4);
        auto c = [fs] (double ms) { return 1.0 - std::exp (-1.0 / (ms * 0.001 * fs)); };
        att = c (5.0 * tf); rel = c (90.0 * tf); gS = c (2.0);
    }
    void reset() noexcept
    {
        for (auto& s : split) for (auto& f : s) f.reset();
        env.fill (0); gDb.fill (0);
    }
    void process (double* x, int nch, double depth, const double* bandAmt) noexcept
    {
        double band[nb][2] {};
        for (int c = 0; c < nch; ++c)
        {
            const double lo = split[0][(size_t) c].process (x[c]);
            const double rest = x[c] - lo;
            const double mid = split[1][(size_t) c].process (rest);
            band[0][c] = lo; band[1][c] = mid; band[2][c] = rest - mid;
        }
        for (int b = 0; b < nb; ++b)
        {
            double p = 0;
            for (int c = 0; c < nch; ++c) p = std::max (p, band[b][c] * band[b][c]);
            env[(size_t) b] += (p > env[(size_t) b] ? att : rel) * (p - env[(size_t) b]);
            const double L = 10.0 * std::log10 (env[(size_t) b] + 1.0e-12);
            constexpr double thrDown = -18.0, thrUp = -36.0;
            double t = 0;
            if (L > thrDown) t = -(L - thrDown) * (1.0 - 1.0 / 4.0);
            else if (L < thrUp)
            {
                const double fade = std::clamp ((L + 75.0) / 10.0, 0.0, 1.0);
                t = std::min (18.0, (thrUp - L) * (1.0 - 1.0 / 3.0)) * fade;
            }
            gDb[(size_t) b] += gS * (t - gDb[(size_t) b]);
        }
        for (int c = 0; c < nch; ++c)
        {
            double y = 0;
            for (int b = 0; b < nb; ++b)
            {
                const double g = std::pow (10.0, (gDb[(size_t) b] + 6.0) / 20.0);
                y += band[b][c] * (1.0 + depth * bandAmt[b] * (g - 1.0));
            }
            x[c] = y;
        }
    }
};

//==============================================================================
// Rattrapage de niveau : ramène un signal traité au niveau du signal d'origine.
// Descend vite (aucun pic quand l'effet s'active), remonte lentement (pas de pompage).
struct LevelMatch
{
    double dE = 0, wE = 0, g = 1.0, det = 0, down = 0, up = 0;
    double lo = 0.05, hi = 1.5, bias = 1.0;
    void prepare (double fs, double detMs = 12.0, double downMs = 1.5, double upMs = 180.0)
    {
        auto c = [fs] (double ms) { return 1.0 - std::exp (-1.0 / (ms * 0.001 * fs)); };
        det = c (detMs); down = c (downMs); up = c (upMs);
        reset();
    }
    void reset() noexcept { dE = wE = 0; g = 1.0; }
    inline double process (double dryPow, double wetPow) noexcept
    {
        dE += det * (dryPow - dE);
        wE += det * (wetPow - wE);
        if (dE > 1.0e-10 && wE > 1.0e-12)
        {
            const double t = std::clamp (std::sqrt (dE / wE) * bias, lo, hi);
            g += (t < g ? down : up) * (t - g);
        }
        return g;
    }
};

//==============================================================================
// SAUSAGE FATTENER (ravenn) : compression écrasante + saturation, COLOR sombre -> mordant.
// 1.2.2 : le volume est rattrapé (gras et dense, mais plus de saut de niveau).
struct Fattener
{
    std::array<Biquad, 2> pre, post, low;
    double env = 0, aC = 0, rC = 0, fs = 0, lastAmt = -1, lastCol = -1;
    LevelMatch match;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        aC = 1.0 - std::exp (-1.0 / (0.0008 * fs));
        rC = 1.0 - std::exp (-1.0 / (0.06 * fs));
        lastAmt = lastCol = -1;
        match.prepare (fs, 10.0, 1.0, 200.0);
        match.bias = 1.12;   // un petit +1 dB de "gras" ressenti, pas plus
    }
    void reset() noexcept { for (auto* a : { &pre, &post, &low }) for (auto& f : *a) f.reset(); env = 0; match.reset(); }
    void set (double amt, double col) noexcept
    {
        if (std::abs (amt - lastAmt) < 1e-4 && std::abs (col - lastCol) < 1e-4) return;
        lastAmt = amt; lastCol = col;
        const double tilt = (col - 0.5) * 12.0;
        for (int c = 0; c < 2; ++c)
        {
            pre[(size_t) c].highShelf (fs, 1500, 0.5, tilt);
            post[(size_t) c].highShelf (fs, 1500, 0.5, -tilt * 0.8);
            low[(size_t) c].lowShelf (fs, 90, 0.7, 2.5 * amt);
        }
    }
    // appelé en continu (même à 0) pour que le rattrapage soit toujours prêt
    inline void process (double* x, int nch, double amt) noexcept
    {
        const double drive = std::pow (10.0, 18.0 * amt / 20.0);
        double det = 0;
        for (int c = 0; c < nch; ++c) det = std::max (det, std::abs (x[c]) * drive);
        env += (det > env ? aC : rC) * (det - env);
        constexpr double thr = 0.25, ratio = 8.0;
        const double gr = env > thr ? std::pow (env / thr, -(1.0 - 1.0 / ratio)) : 1.0;
        const double wetAmt = std::min (1.0, amt * 1.5);
        double v[2] {}, pd = 0, pw = 0;
        for (int c = 0; c < nch; ++c)
        {
            double y = pre[(size_t) c].process (x[c]) * drive * gr;
            y = std::tanh (y * 1.2) / 1.2;
            v[c] = low[(size_t) c].process (post[(size_t) c].process (y)) * 2.2;
            pd += x[c] * x[c]; pw += v[c] * v[c];
        }
        const double mk = match.process (pd, pw);
        if (wetAmt <= 0.0) return;
        for (int c = 0; c < nch; ++c)
            x[c] += wetAmt * (v[c] * mk - x[c]);
    }
};

//==============================================================================
// THERMAL : distorsion à 2 étages en mouvement (esprit Output Thermal).
// 1.2.2 : saturation "à niveau constant" (comme les saturations de ravenn) : le signal
// est normalisé par son enveloppe, saturé, puis remis à son niveau. Résultat : aucun pic
// quand on active FUZZ / RECTIFY, le volume reste stable, et HEAT monte progressivement.
struct Thermal
{
    enum Type { Tube, Fuzz, Fold, Rectify, Bits, Melt, numTypes };

    // HEAT -> drive : très doux au début (courbe), fort au bout
    static double driveFor (double heat) noexcept { return 1.0 + 13.0 * std::pow (std::clamp (heat, 0.0, 1.5), 2.2); }

    static double stage1 (int type, double x, double d) noexcept
    {
        switch (type)
        {
            case Fuzz:    { const double y = std::clamp (x * d * 1.3, -1.0, 1.0); return 0.7 * y + 0.3 * std::tanh (2.0 * y); }
            case Fold:    return std::sin (x * (0.9 + 0.55 * (d - 1.0))) * 0.95;
            case Rectify: { const double t = std::tanh (x * d); const double r = 0.2 + 0.2 * std::min (1.0, (d - 1.0) / 8.0);
                            return (1.0 - r) * t + r * (std::abs (t) - 0.5); }   // octave au-dessus, centrée
            case Bits:    { const double t = std::tanh (x * d * 0.8); const double q = 2.0 + 40.0 / d; return std::round (t * q) / q; }
            case Melt:    return std::tanh (x * d * 0.8);
            default:      // lampe : asymétrie légère (harmoniques paires), normalisée par sa valeur max (même niveau à tout HEAT)
            {
                constexpr double b = 0.1;
                const double tb = std::tanh (b);
                return (std::tanh (d * x + b) - tb) / (std::tanh (d + b) - tb);
            }
        }
    }

    // courbe de transfert complète (pour l'affichage), sur une entrée normalisée
    static double curve (int type, double x, double heat) noexcept
    {
        const double d = driveFor (heat);
        const double s1 = stage1 (type, x * 0.9, d);
        const double k = 1.0 + heat * 1.5;
        return std::tanh (s1 * k) / std::tanh (k);
    }

    std::array<Biquad, 2> preTilt, postTilt;
    std::array<double, 2> lp {}, slew {}, held {};
    std::array<DCBlock, 2> dc;
    LevelMatch match;
    int holdCount = 0;
    double e2 = 0, envA = 0, envR = 0, fs = 48000, lastTone = -1;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        envA = 1.0 - std::exp (-1.0 / (0.001 * fs));
        envR = 1.0 - std::exp (-1.0 / (0.08 * fs));
        for (auto& d : dc) d.set (fs, 8.0);
        match.prepare (fs, 15.0, 2.0, 200.0);
        match.lo = 0.4; match.hi = 1.6;
        pkRel = std::exp (-1.0 / (0.05 * fs));
        limRel = 1.0 - std::exp (-1.0 / (0.06 * fs));
        lastTone = -1;
        reset();
    }
    void reset() noexcept
    {
        for (auto* a : { &preTilt, &postTilt }) for (auto& f : *a) f.reset();
        lp.fill (0); slew.fill (0); held.fill (0); e2 = 0; holdCount = 0;
        for (auto& d : dc) d.reset();
        match.reset();
        dryPk = 0; limG = 1.0;
    }
    void setTone (double tone) noexcept
    {
        if (std::abs (tone - lastTone) < 1e-4) return;
        lastTone = tone;
        const double tilt = (tone - 0.5) * 12.0;
        for (int c = 0; c < 2; ++c)
        {
            preTilt[(size_t) c].highShelf (fs, 1200, 0.5, tilt);
            postTilt[(size_t) c].highShelf (fs, 1200, 0.5, -tilt * 0.6);
        }
    }

    // lfo dans [-1, 1] fourni par l'appelant (calé sur le tempo). Appelé en continu (même à HEAT 0).
    inline void process (double* x, int nch, double heat, int type, double move, double lfo, double mix) noexcept
    {
        double p = 0;
        for (int c = 0; c < nch; ++c) p = std::max (p, x[c] * x[c]);
        e2 += (p > e2 ? envA : envR) * (p - e2);
        const double env = std::sqrt (e2);
        constexpr double floorLvl = 1.0e-3;   // -60 dBFS : en dessous, on s'efface (pas de bruit remonté)
        const double ef = std::max (env, floorLvl);
        const double gate = std::min (1.0, env / floorLvl);

        const double mod = std::clamp (move * (0.65 * lfo + 0.5 * std::min (1.0, env * 4.0) - 0.2), -1.0, 1.0);
        const double h = std::clamp (heat * (1.0 + 0.5 * mod), 0.0, 1.5);
        const double d = driveFor (h);
        const double k = 1.0 + h * 1.5;
        const double cutoff = std::clamp (4500.0 * std::pow (2.0, 2.0 * mod + 1.5 * (lastTone - 0.5)), 500.0, fs * 0.45);
        const double a = std::exp (-2.0 * pi * cutoff / fs);
        const bool doHold = type == Bits && ++holdCount >= (int) (1.0 + h * 8.0);
        if (doHold) holdCount = 0;
        const double fMix = 0.25 + 0.6 * move;

        double wet[2] {}, pd = 0, pw = 0;
        for (int c = 0; c < nch; ++c)
        {
            const double v0 = preTilt[(size_t) c].process (x[c]);
            double v = stage1 (type, v0 / ef * 0.9, d);   // entrée normalisée par l'enveloppe de crête (~ +-0.9)
            if (type == Bits)
            {
                if (doHold) held[(size_t) c] = v;
                v = held[(size_t) c];
            }
            if (type == Melt)   // fonte : la pente est limitée, le son coule
            {
                const double maxStep = 0.03 + 0.6 * (1.0 - std::min (1.0, h));
                slew[(size_t) c] += std::clamp (v - slew[(size_t) c], -maxStep, maxStep);
                v = slew[(size_t) c];
            }
            v = std::tanh (v * k) / std::tanh (k);                      // 2e étage
            lp[(size_t) c] = v * (1.0 - a) + lp[(size_t) c] * a;          // filtre qui bouge avec MOVE
            v = lp[(size_t) c] * fMix + v * (1.0 - fMix);
            v = postTilt[(size_t) c].process (v) * ef * 1.05;           // retour au niveau d'origine (crête ~ identique)
            v = v * gate + v0 * (1.0 - gate);
            wet[c] = dc[(size_t) c].process (v);                        // RECTIFY : pas de décalage DC
            pd += x[c] * x[c]; pw += wet[c] * wet[c];
        }
        const double mk = match.process (pd, pw);

        // GARDE-CRÊTE : le son chauffé ne dépasse jamais la crête du son d'origine de plus de ~0,8 dB
        // (attaque instantanée, relâchement 60 ms) — vaut pour les 6 caractères
        double dryPeak = 0, wetPeak = 0;
        for (int c = 0; c < nch; ++c) { dryPeak = std::max (dryPeak, std::abs (x[c])); wetPeak = std::max (wetPeak, std::abs (wet[c] * mk)); }
        dryPk = std::max (dryPeak, dryPk * pkRel);
        const double ceiling = dryPk * 1.12 + 1.0e-9;
        const double need = wetPeak * limG > ceiling ? ceiling / wetPeak : 1.0;
        if (need < limG) limG = need;
        else limG += limRel * (1.0 - limG);

        const double amt = mix * std::min (1.0, heat * 3.0);
        if (amt <= 0.0) return;
        for (int c = 0; c < nch; ++c)
            x[c] += amt * (wet[c] * mk * limG - x[c]);
    }

    double dryPk = 0, limG = 1.0, pkRel = 0.999, limRel = 0.001;
};
//==============================================================================
// 2.0 (P0.4) : LIMITEUR de ravenn 2.8.2 (Source/Modules.h, branche claude/project-thread-czemkz),
// recopié tel quel (seul changement : shape::soft prend ici son genou 0,6 en argument).
// hitr ne s'en sert que comme garde-fou de sortie : style Transparent, 1 ms d'anticipation,
// détection True Peak 8x (32 points), plafond -0,3 dBTP.
// LIMITEUR brickwall a anticipation.
// Gain requis -> maintien du minimum sur la fenetre d'anticipation ->
// relachement (dependant du programme) -> moyenne glissante (rampe d'attaque).
// La moyenne de minimums couvrant le pic garantit qu'aucun echantillon ne
// depasse le plafond. Detection true peak par interpolation (sinus cardinal fenetre).
struct Limiter
{
    // Styles 8 a 11 : les 4 modes du Stealth Limiter (Tight, Balanced, Harmonics 1 lampe, Harmonics 2 transistor)
    enum Style { Transparent = 0, Punchy, Dynamic, Allround, Aggressive, Modern, Bus, Safe,
                 StealthTight, StealthBalanced, StealthHarm1, StealthHarm2, numStyles };

    struct Settings
    {
        double gainDb = 0, ceilDb = -0.3, lookMs = 2, attackMs = 1, releaseMs = 80;
        double linkT = 0.75, linkR = 0.5, soft = 0;
        int style = 0;
        bool truePeak = true;
    };

    double fs = 48000;
    int maxLen = 1, L = 0, A = 1;
    std::vector<double> dly[2];
    int dPos = 0;

    // min glissant (deque monotone) + moyenne glissante, par canal
    std::vector<double> minVal[2]; std::vector<int> minIdx[2];
    int mHead[2] {}, mTail[2] {};
    std::vector<double> avgBuf[2]; double avgSum[2] {}; int avgPos = 0;
    long long t = 0;

    // Detection true peak : interpolation 8x par sinus cardinal fenetre (32 points ; 2.8.1 : 7 points
    // entre deux echantillons au lieu de 3, le pic reel est mieux vu).
    // Elle a D echantillons de retard, compenses en allongeant le retard du signal.
    static constexpr int tpTaps = 32, tpD = 16, tpPhases = 7, tpC = tpD - 1;   // 2.8.1 : 32 points (avant 16)
    double hist[2][tpTaps] {};
    double tpCoef[tpPhases][tpTaps] {};
    int D = 0;
    double gRel[2] { 1, 1 }, gSlow[2] { 1, 1 };
    double relC = 0, relSlowC = 0, ceil = 1, gainLin = 1, preclip = 0, tpMargin = 1;
    int harm = 0;
    Settings cur;
    double lastGr = 1;

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        maxLen = (int) std::ceil (0.0052 * fs) + 4 + tpD;
        for (int ph = 0; ph < tpPhases; ++ph)
        {
            const double f = (double) (ph + 1) / (double) (tpPhases + 1);
            double sum = 0;
            for (int j = 0; j < tpTaps; ++j)
            {
                const double d = (double) (j - tpC) - f;
                const double sinc = std::abs (d) < 1e-9 ? 1.0 : std::sin (pi * d) / (pi * d);
                const double w = 0.5 + 0.5 * std::cos (pi * std::clamp (d / ((double) tpD + 0.5), -1.0, 1.0));
                tpCoef[ph][j] = sinc * w;
                sum += tpCoef[ph][j];
            }
            for (int j = 0; j < tpTaps; ++j) tpCoef[ph][j] /= sum;
        }
        for (int c = 0; c < 2; ++c)
        {
            dly[c].assign ((size_t) maxLen + 2, 0.0);
            minVal[c].assign ((size_t) maxLen + 4, 1.0);
            minIdx[c].assign ((size_t) maxLen + 4, 0);
            avgBuf[c].assign ((size_t) maxLen + 2, 1.0);
        }
        reset();
    }

    void reset() noexcept
    {
        for (int c = 0; c < 2; ++c)
        {
            std::fill (dly[c].begin(), dly[c].end(), 0.0);
            std::fill (avgBuf[c].begin(), avgBuf[c].end(), 1.0);
            avgSum[c] = (double) A;
            mHead[c] = mTail[c] = 0;
            gRel[c] = gSlow[c] = 1.0;
            for (auto& h : hist[c]) h = 0;
        }
        dPos = avgPos = 0; t = 0;
    }

    static int lookFor (double fs, double lookMs) { return (int) std::lround (std::clamp (lookMs, 0.0, 5.0) * 0.001 * fs); }
    // latence totale : anticipation + retard de la detection true peak (0 si pas d'anticipation)
    static int latencyFor (double fs, double lookMs) { const int l = lookFor (fs, lookMs); return l > 0 ? l + tpD : 0; }
    // 2.8.1 : garde de plafond en toute fin de chaine (apres OUT, MIX, Auto Gain) : 1 ms d anticipation
    static constexpr double guardLookMs = 1.0;
    static int guardLatency (double fs) { return latencyFor (fs, guardLookMs); }

    void configure (const Settings& s) noexcept
    {
        const int newL = std::clamp (lookFor (fs, s.lookMs), 0, maxLen - 2 - tpD);
        const int newD = newL > 0 ? tpD : 0;
        if (newD != D) { D = newD; L = -1; }
        double attack = std::min (s.attackMs, s.lookMs);
        static constexpr double relMul[numStyles]  = { 1.4, 0.8, 0.5, 1.0, 0.35, 0.7, 2.0, 3.0, 1.0, 1.7, 1.1, 1.1 };
        static constexpr double atkMul[numStyles]  = { 1.0, 0.45, 0.8, 1.0, 0.3, 0.7, 1.0, 1.0, 0.6, 1.0, 0.7, 0.7 };
        static constexpr double clipAmt[numStyles] = { 0.0, 0.15, 0.0, 0.05, 0.4, 0.25, 0.0, 0.0, 0.6, 0.35, 0.3, 0.3 };
        static constexpr int harmType[numStyles]   = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2 };
        harm = harmType[std::clamp (s.style, 0, numStyles - 1)];
        const int st = std::clamp (s.style, 0, numStyles - 1);
        attack *= atkMul[st];
        const int newA = std::clamp ((int) std::lround (attack * 0.001 * fs), 1, std::max (1, newL));
        if (newL != L || newA != A) { L = newL; A = newA; reset(); }

        const double rel = std::max (1.0, s.releaseMs * relMul[st]);
        relC = 1.0 - std::exp (-1.0 / (rel * 0.001 * fs));
        relSlowC = 1.0 - std::exp (-1.0 / (rel * 4.0 * 0.001 * fs));
        // marge : 3 points interpoles ne voient pas tout a fait le vrai pic (~0,15 dB)
        tpMargin = (st == Safe ? 0.97 : 1.0) * (s.truePeak ? 0.982 : 1.0);
        ceil = std::pow (10.0, s.ceilDb / 20.0) * tpMargin;
        gainLin = std::pow (10.0, s.gainDb / 20.0);
        preclip = std::clamp (clipAmt[st] + s.soft, 0.0, 1.0);
        cur = s;
    }

    // Pic autour de l'echantillon h[tpC] (= x(t-tpD)) : lui-meme + 7 points interpoles apres lui
    inline double interPeak (const double* h) const noexcept
    {
        double m = std::abs (h[tpC]);
        for (int ph = 0; ph < tpPhases; ++ph)
        {
            double y = 0;
            for (int j = 0; j < tpTaps; ++j) y += tpCoef[ph][j] * h[j];
            m = std::max (m, std::abs (y));
        }
        return m;
    }

    inline void pushMin (int c, double v) noexcept
    {
        const int cap = (int) minVal[c].size();
        while (mTail[c] != mHead[c])
        {
            const int last = (mTail[c] - 1 + cap) % cap;
            if (minVal[c][(size_t) last] >= v) mTail[c] = last; else break;
        }
        minVal[c][(size_t) mTail[c]] = v; minIdx[c][(size_t) mTail[c]] = (int) (t & 0x3fffffff);
        mTail[c] = (mTail[c] + 1) % cap;
        while (mHead[c] != mTail[c])
        {
            const int idx = minIdx[c][(size_t) mHead[c]];
            const int age = ((int) (t & 0x3fffffff) - idx) & 0x3fffffff;
            if (age > L) mHead[c] = (mHead[c] + 1) % cap; else break;
        }
    }

    // amount (2.8.1) : 1 = limitation normale ; 0 = simple retard (bypass, delta), entre les deux = fondu
    void process (double* x, int nch, double amount = 1.0) noexcept
    {
        const double softRef = ceil * 1.4;
        double req[2] { 1, 1 };
        for (int c = 0; c < nch; ++c)
        {
            double v = x[c] * gainLin;
            if (harm == 1)        // Harmonics 1 : couleur lampe (paires)
                v = ceil * (std::tanh (v / ceil * 0.9 + 0.12 * (v / ceil) * (v / ceil) / (1.0 + (v / ceil) * (v / ceil))) / 0.9);
            else if (harm == 2)   // Harmonics 2 : couleur transistor (impaires)
                v = ceil * std::atan (v / ceil * 1.1) / std::atan (1.1);
            if (preclip > 0)   // arrondit les pointes avant le limiteur
                v += preclip * (softRef * shape::soft (v / softRef, 0.6) - v);
            x[c] = v;

            double pk;
            if (D > 0)
            {
                auto* h = hist[c];
                for (int j = 0; j < tpTaps - 1; ++j) h[j] = h[j + 1];
                h[tpTaps - 1] = v;
                pk = cur.truePeak ? interPeak (h) : std::abs (h[tpC]);
            }
            else pk = std::abs (v);
            req[c] = pk > ceil ? ceil / pk : 1.0;
        }
        if (nch == 2)
        {
            const double lk = std::min (req[0], req[1]);
            for (int c = 0; c < 2; ++c) req[c] = cur.linkT * lk + (1.0 - cur.linkT) * req[c];
        }

        double g[2] { 1, 1 };
        for (int c = 0; c < nch; ++c)
        {
            pushMin (c, req[c]);
            const double held = minVal[c][(size_t) mHead[c]];
            // relachement dependant du programme : rapide sur un pic isole,
            // plus lent quand la limitation est dense (moins de pompage)
            gSlow[c] += (held < gSlow[c] ? relC * 0.25 : relSlowC) * (held - gSlow[c]);
            if (held < gRel[c]) gRel[c] = held;
            else
            {
                const double k = gSlow[c] < gRel[c] * 0.97 ? 0.5 * (relC + relSlowC) : relC;
                gRel[c] = std::min (held, gRel[c] + k * (held - gRel[c]));
            }
            g[c] = gRel[c];
        }
        if (nch == 2)
        {
            const double lk = std::min (g[0], g[1]);
            for (int c = 0; c < 2; ++c) g[c] = cur.linkR * lk + (1.0 - cur.linkR) * g[c];
        }

        double grMin = 1;
        const int rd = (dPos - L - D + (int) dly[0].size()) % (int) dly[0].size();
        for (int c = 0; c < nch; ++c)
        {
            // moyenne glissante sur A echantillons
            auto& ab = avgBuf[c];
            const int ap = avgPos % A;
            avgSum[c] += g[c] - ab[(size_t) ap];
            ab[(size_t) ap] = g[c];
            const double gs = std::min (1.0, avgSum[c] / (double) A);

            dly[c][(size_t) dPos] = x[c];
            const double y = dly[c][(size_t) rd] * (1.0 + amount * (gs - 1.0));
            x[c] = amount >= 1.0 ? std::clamp (y, -ceil, ceil) : y;
            grMin = std::min (grMin, gs);
        }
        avgPos = (avgPos + 1) % A;
        dPos = (dPos + 1) % (int) dly[0].size();
        ++t;
        lastGr = grMin;
    }
};

} // namespace gdsp
