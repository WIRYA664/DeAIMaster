#pragma once
#include <cmath>
#include <algorithm>

namespace dsputil
{
constexpr double kPi = 3.14159265358979323846;

inline double dbToLin (double db) { return std::pow (10.0, db / 20.0); }
inline double linToDb (double lin) { return 20.0 * std::log10 (lin + 1e-12); }
inline double onePoleCoef (double sr, double ms) { return std::exp (-1.0 / (sr * ms * 0.001)); }

// Penjejak envelope: attack/release sebagai koefisien one-pole
inline double follow (double env, double x, double atk, double rel) noexcept
{
    return x > env ? atk * env + (1.0 - atk) * x : rel * env + (1.0 - rel) * x;
}

// Biquad (RBJ cookbook), transposed direct form II, 2 channel, state double
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2] { 0, 0 }, z2[2] { 0, 0 };

    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }

    inline double process (int ch, double x) noexcept
    {
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return y;
    }

    void setRaw (double nb0, double nb1, double nb2, double na0, double na1, double na2)
    {
        b0 = nb0 / na0; b1 = nb1 / na0; b2 = nb2 / na0;
        a1 = na1 / na0; a2 = na2 / na0;
    }

    static void trig (double sr, double f, double& cw, double& sw)
    {
        f = std::max (5.0, std::min (f, sr * 0.45));
        const double w = 2.0 * kPi * f / sr;
        cw = std::cos (w);
        sw = std::sin (w);
    }

    void setLowpass (double sr, double f, double q)
    {
        double cw, sw; trig (sr, f, cw, sw);
        const double al = sw / (2.0 * q);
        setRaw ((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + al, -2 * cw, 1 - al);
    }

    void setHighpass (double sr, double f, double q)
    {
        double cw, sw; trig (sr, f, cw, sw);
        const double al = sw / (2.0 * q);
        setRaw ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + al, -2 * cw, 1 - al);
    }

    void setBandpass (double sr, double f, double q)
    {
        double cw, sw; trig (sr, f, cw, sw);
        const double al = sw / (2.0 * q);
        setRaw (al, 0, -al, 1 + al, -2 * cw, 1 - al);
    }

    void setPeak (double sr, double f, double q, double gainDb)
    {
        double cw, sw; trig (sr, f, cw, sw);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double al = sw / (2.0 * q);
        setRaw (1 + al * A, -2 * cw, 1 - al * A, 1 + al / A, -2 * cw, 1 - al / A);
    }

    void setLowShelf (double sr, double f, double gainDb, double q = 0.707)
    {
        double cw, sw; trig (sr, f, cw, sw);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double t = 2.0 * std::sqrt (A) * (sw / (2.0 * q));
        setRaw (A * ((A + 1) - (A - 1) * cw + t),
                2 * A * ((A - 1) - (A + 1) * cw),
                A * ((A + 1) - (A - 1) * cw - t),
                (A + 1) + (A - 1) * cw + t,
                -2 * ((A - 1) + (A + 1) * cw),
                (A + 1) + (A - 1) * cw - t);
    }

    void setHighShelf (double sr, double f, double gainDb, double q = 0.707)
    {
        double cw, sw; trig (sr, f, cw, sw);
        const double A = std::pow (10.0, gainDb / 40.0);
        const double t = 2.0 * std::sqrt (A) * (sw / (2.0 * q));
        setRaw (A * ((A + 1) + (A - 1) * cw + t),
                -2 * A * ((A - 1) + (A + 1) * cw),
                A * ((A + 1) + (A - 1) * cw - t),
                (A + 1) - (A - 1) * cw + t,
                2 * ((A - 1) - (A + 1) * cw),
                (A + 1) - (A - 1) * cw - t);
    }
};
} // namespace dsputil
