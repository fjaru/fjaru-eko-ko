#include "dsp/Head.h"

#include <cmath>

namespace fjaru::dsp
{

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;
constexpr double kHeadA = 0.0875, kSoundC = 343.0;
constexpr int kCoefEvery = 16;

// Brown-Duda pinna model: reflection coefficients and delay shape (samples at 44.1 kHz).
constexpr double kRho[5] = { 0.5, -1.0, 0.5, -0.25, 0.25 };
constexpr double kA[5] = { 1.0, 5.0, 5.0, 5.0, 5.0 };
constexpr double kB[5] = { 2.0, 4.0, 7.0, 11.0, 13.0 };
constexpr double kD[5] = { 1.0, 0.5, 0.5, 0.5, 0.5 };

double smoothstep (double e0, double e1, double x)
{
    const double t = std::fmin (1.0, std::fmax (0.0, (x - e0) / (e1 - e0)));
    return t * t * (3.0 - 2.0 * t);
}

double wrapDeg (double a)
{
    a = std::fmod (a + 180.0, 360.0);
    if (a < 0.0)
        a += 360.0;
    return a - 180.0;
}
} // namespace

void Head::prepare (double sampleRate)
{
    fs = sampleRate;
    const int maxDelay = static_cast<int> (std::ceil ((kMaxDopplerMs + 6.0) * 0.001 * fs)) + 64;
    for (auto& s : src)
    {
        s.line.prepare (maxDelay);
        for (auto& e : s.ear)
            e.offset.prepare (fs, 40.0);
    }
    shadeCoef = OnePole::coef (2500.0, fs);
    reset();
    snapTo ({});
}

void Head::reset() noexcept
{
    for (auto& s : src)
    {
        s.line.reset();
        for (auto& e : s.ear)
        {
            e.x1 = e.y1 = 0.0f;
            e.shade.reset();
        }
    }
    for (auto& a : airLp)
        a.reset();
}

Head::EarTargets Head::targetsFor (int source, int ear, const HeadParams& p) const noexcept
{
    EarTargets t;
    // Sources: 0 = mid at the dot, 1 = side at -width/2, 2 = side (inverted) at +width/2.
    const double az = (p.azimuthDeg + (source == 1 ? -0.5 : source == 2 ? 0.5 : 0.0) * p.widthDeg) * kDeg;
    const double el = std::fmax (-90.0, std::fmin (90.0, p.elevationDeg)) * kDeg;
    const double x = std::sin (az) * std::cos (el);
    const double z = std::cos (az) * std::cos (el);
    const double lambda = smoothstep (0.0, 0.15, p.distance); // 0 = inside the head
    const double h = std::fmax (0.0, std::fmin (1.0, p.hyper));
    const double fsScale = fs / 44100.0;

    // ITD (Woodworth), exaggerated by HYPER, signed: + = right ear leads.
    const double lat = std::asin (std::fmax (-1.0, std::fmin (1.0, x)));
    const double itd = (kHeadA / kSoundC) * (lat + std::sin (lat)) * (1.0 + 2.0 * h) * fs * lambda;
    const double doppler = p.distance * p.doppler * kMaxDopplerMs * 0.001 * fs;
    t.offset = doppler + (ear == 0 ? std::fmax (0.0, itd) : std::fmax (0.0, -itd));

    // Head shadow: angle between the source and this ear's axis.
    const double cosInc = ear == 0 ? -x : x;
    const double inc = std::acos (std::fmax (-1.0, std::fmin (1.0, cosInc))) / kDeg;
    const double aMin = 0.1 * (1.0 - 0.8 * h);
    const double alpha = (1.0 + aMin * 0.5) + (1.0 - aMin * 0.5) * std::cos (inc / 150.0 * kPi);
    t.alpha = 1.0 + lambda * (alpha - 1.0);

    // Level: distance, a broadband ILD (HYPER), and the input's own stereo inside the head.
    const bool far = ear == 0 ? x > 0.0 : x < 0.0;
    const double ild = far ? 1.0 - (0.15 + 0.5 * h) * std::fabs (x) * lambda : 1.0;
    const double dist = dbToGain (-9.0 * std::fmax (0.0, std::fmin (1.0, (p.distance - 0.2) / 0.8)));
    // Inside the head the sources rebuild the input: L = M + S, R = M - S.
    const double keep = source == 0 ? 1.0 : (source == 1) == (ear == 0) ? 1.0 : 0.0;
    const double sign = source == 2 ? -1.0 : 1.0;
    t.gain = sign * (keep + lambda * (1.0 - keep)) * dist * ild;

    // Pinna: five reflections whose delays move with elevation and azimuth (mirrored per ear).
    const double theta = wrapDeg ((ear == 1 ? 1.0 : -1.0) * (az / kDeg)) * kDeg;
    const double phi = el / kDeg;
    for (int n = 0; n < kPinnaTaps; ++n)
        t.tau[static_cast<size_t> (n)] = (kA[n] * std::cos (theta * 0.5) * std::sin (kD[n] * (90.0 - phi) * kDeg) + kB[n]) * fsScale;
    t.pinnaW = (0.4 + 0.6 * h) * lambda;

    // Shoulder: one reflection, longer and stronger for sources above.
    const double up = 0.5 + 0.5 * std::sin (el);
    t.shoulderTau = (0.4 + 1.2 * up) * 0.001 * fs;
    t.shoulderG = 0.22 * up * (0.6 + 0.8 * h) * lambda;

    // Behind and below: an HF shade (stronger than nature, so front/back and down read clearly).
    const double below = std::sin (el) < 0.0 ? -std::sin (el) : 0.0;
    t.behind = std::fmin (1.0, (z < 0.0 ? -z : 0.0) * (0.5 + 0.4 * h) + below * (0.3 + 0.3 * h)) * lambda;
    return t;
}

double Head::airCoefFor (const HeadParams& p) const noexcept
{
    // AIR: darker with distance, 20 kHz (open: coefficient 1) down to 2.5 kHz at the edge.
    const double amount = std::fmax (0.0, std::fmin (1.0, p.distance * p.air));
    if (amount < 1e-4)
        return 1.0;
    return OnePole::coef (std::fmin (0.45 * fs, 20000.0 * std::pow (2500.0 / 20000.0, amount)), fs);
}

void Head::setShadow (Ear& e, double alpha) const noexcept
{
    // H(s) = (1 + alpha tau s) / (1 + tau s), tau = a / 2c (Brown-Duda), bilinear.
    const double tauK = kHeadA / (2.0 * kSoundC) * 2.0 * fs;
    const double norm = 1.0 / (1.0 + tauK);
    e.b0 = static_cast<float> ((1.0 + alpha * tauK) * norm);
    e.b1 = static_cast<float> ((1.0 - alpha * tauK) * norm);
    e.a1 = static_cast<float> ((1.0 - tauK) * norm);
}

void Head::snapTo (const HeadParams& p) noexcept
{
    for (int s = 0; s < kSources; ++s)
        for (int e = 0; e < 2; ++e)
        {
            const auto t = targetsFor (s, e, p);
            auto& ear = src[static_cast<size_t> (s)].ear[static_cast<size_t> (e)];
            ear.offset.reset (t.offset);
            ear.gain.snap (t.gain);
            ear.alpha.snap (t.alpha);
            ear.pinnaW.snap (t.pinnaW);
            ear.shoulderG.snap (t.shoulderG);
            ear.shoulderTau.snap (t.shoulderTau);
            ear.behind.snap (t.behind);
            for (size_t n = 0; n < ear.tau.size(); ++n)
                ear.tau[n].snap (t.tau[n]);
            setShadow (ear, t.alpha);
        }
    airCoef.snap (airCoefFor (p));
    lastOffset = src[0].ear[0].offset.getTarget();
}

void Head::process (float* l, float* r, int n, const HeadParams& p) noexcept
{
    if (n <= 0)
        return;
    for (int s = 0; s < kSources; ++s)
        for (int e = 0; e < 2; ++e)
        {
            const auto t = targetsFor (s, e, p);
            auto& ear = src[static_cast<size_t> (s)].ear[static_cast<size_t> (e)];
            ear.offset.setTarget (t.offset);
            ear.gain.set (t.gain, n);
            ear.alpha.set (t.alpha, n);
            ear.pinnaW.set (t.pinnaW, n);
            ear.shoulderG.set (t.shoulderG, n);
            ear.shoulderTau.set (t.shoulderTau, n);
            ear.behind.set (t.behind, n);
            for (size_t k = 0; k < ear.tau.size(); ++k)
                ear.tau[k].set (t.tau[k], n);
        }
    airCoef.set (airCoefFor (p), n);

    // Mono material has no side: then the two side sources only process silence. Skip them
    // until side arrives (their lines keep filling), and start them settled when it does.
    float sidePeak = 0.0f;
    for (int i = 0; i < n; ++i)
        sidePeak = std::max (sidePeak, std::fabs (l[i] - r[i]));
    const bool wasSide = sideHold > 0;
    sideHold = sidePeak > 1.0e-7f ? static_cast<int> (0.06 * fs) : std::max (0, sideHold - n);
    const bool sideOn = sideHold > 0;
    if (sideOn && ! wasSide)
        for (int s = 1; s < kSources; ++s)
            for (int e = 0; e < 2; ++e)
            {
                const auto t = targetsFor (s, e, p);
                auto& ear = src[static_cast<size_t> (s)].ear[static_cast<size_t> (e)];
                ear.offset.reset (t.offset);
                ear.gain.snap (t.gain);
                ear.alpha.snap (t.alpha);
                ear.pinnaW.snap (t.pinnaW);
                ear.shoulderG.snap (t.shoulderG);
                ear.shoulderTau.snap (t.shoulderTau);
                ear.behind.snap (t.behind);
                for (size_t k = 0; k < ear.tau.size(); ++k)
                    ear.tau[k].snap (t.tau[k]);
                setShadow (ear, t.alpha);
                ear.x1 = ear.y1 = 0.0f;
                ear.shade.reset();
            }
    const int sources = sideOn ? kSources : 1;

    for (int i = 0; i < n; ++i)
    {
        const float mid = 0.5f * (l[i] + r[i]), side = 0.5f * (l[i] - r[i]);
        src[0].line.push (mid);
        src[1].line.push (side);
        src[2].line.push (side);
        float out[2] = { 0.0f, 0.0f };
        const bool coefs = (i % kCoefEvery) == 0;
        for (int si = 0; si < sources; ++si)
            for (int e = 0; e < 2; ++e)
            {
                auto& s = src[static_cast<size_t> (si)];
                auto& ear = s.ear[static_cast<size_t> (e)];
                const double off = ear.offset.next();
                float acc = s.line.readCubic (off);
                const float pw = static_cast<float> (ear.pinnaW.next());
                for (size_t k = 0; k < ear.tau.size(); ++k)
                {
                    const double tau = ear.tau[k].next();
                    if (pw > 0.0f)
                        acc += static_cast<float> (kRho[k]) * pw * s.line.readLinear (off + tau);
                }
                const float sg = static_cast<float> (ear.shoulderG.next());
                const double st = ear.shoulderTau.next();
                if (sg > 0.0f)
                    acc += sg * s.line.readLinear (off + st);

                const double alpha = ear.alpha.next();
                if (coefs)
                    setShadow (ear, alpha);
                const float y = ear.b0 * acc + ear.b1 * ear.x1 - ear.a1 * ear.y1;
                ear.x1 = acc;
                ear.y1 = y;

                const float b = static_cast<float> (ear.behind.next());
                const float shaded = ear.shade.process (y, shadeCoef);
                out[e] += static_cast<float> (ear.gain.next()) * (y + b * (shaded - y));
            }
        const float ac = static_cast<float> (airCoef.next());
        l[i] = airLp[0].process (out[0], ac);
        r[i] = airLp[1].process (out[1], ac);
    }

    // Readouts.
    const double az = p.azimuthDeg * kDeg, el = p.elevationDeg * kDeg;
    laterality = static_cast<float> (std::fabs (std::sin (az) * std::cos (el)) * smoothstep (0.0, 0.15, p.distance));
    const double off = src[0].ear[0].offset.getTarget();
    dopplerRate = static_cast<float> (std::fabs (off - lastOffset) / n);
    lastOffset = off;
}

} // namespace fjaru::dsp
