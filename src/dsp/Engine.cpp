#include "dsp/Engine.h"

#include <algorithm>
#include <cmath>

namespace eko
{

using namespace fjaru::dsp;

namespace
{
constexpr double kPi = 3.14159265358979323846;
// The smear's allpasses (ms): prime-ish, so the wash has no pitch.
constexpr double kApMs[4] = { 4.7, 8.9, 14.3, 21.1 };

double smoothstep (double e0, double e1, double x)
{
    const double t = std::fmin (1.0, std::fmax (0.0, (x - e0) / (e1 - e0)));
    return t * t * (3.0 - 2.0 * t);
}

double wrapPi (double a)
{
    a = std::fmod (a + kPi, 2.0 * kPi);
    if (a < 0.0)
        a += 2.0 * kPi;
    return a - kPi;
}
} // namespace

float Engine::falloffAt (const EngineParams& p, double distance) noexcept
{
    const double pos = std::clamp (distance, 0.0, 1.0) * double (EngineParams::kFalloffPoints - 1);
    const int i = std::min (EngineParams::kFalloffPoints - 2, int (pos));
    const double f = pos - double (i);
    const double c = p.falloffCurve[size_t (i)] + f * (p.falloffCurve[size_t (i + 1)] - p.falloffCurve[size_t (i)]);
    return float (1.0 - std::clamp (p.falloff, 0.0, 1.0) * (1.0 - std::clamp (c, 0.0, 1.0)));
}

void Engine::prepare (double sampleRate, int block)
{
    fs = sampleRate;
    maxBlock = std::max (1, block);
    fadeLen = std::max (1, int (0.010 * fs));
    xfLen = std::max (1, int (0.025 * fs));
    const int want = int (std::ceil (kMaxSeconds * fs)) + 8;
    input.prepare (want);
    maxDelay = input.maxDelay() - 4.0;
    for (int i = 0; i < kSlots; ++i)
    {
        auto& s = slots[size_t (i)];
        s.line.prepare (want);
        for (int k = 0; k < 4; ++k)
        {
            s.ap[size_t (k)].prepare (int (std::ceil (0.030 * fs)));
            s.ap[size_t (k)].setDelay (int (std::round (kApMs[k] * 0.001 * fs)));
        }
        s.head.prepare (fs);
        mono[i].assign (size_t (maxBlock), 0.0f);
        s.fresh = true;
    }
    hl.assign (size_t (maxBlock), 0.0f);
    hr.assign (size_t (maxBlock), 0.0f);
    reset();
}

void Engine::reset() noexcept
{
    input.reset();
    for (auto& s : slots)
    {
        s.line.reset();
        s.lp = 0.0f;
        for (auto& a : s.ap)
            a.reset();
        s.head.reset();
        s.fresh = true;
        s.ricFresh = true;
        s.xfLeft = 0;
    }
    fadeLeft = 0;
}

void Engine::setDots (const DotSet& set) noexcept
{
    std::array<bool, kSlots> seen {};
    const int count = std::min (set.count, kMaxDots);
    for (int k = 0; k < count; ++k)
    {
        const auto& d = set.dots[size_t (k)];
        int at = -1;
        for (int i = 0; i < kSlots && at < 0; ++i)
            if (slots[size_t (i)].active && slots[size_t (i)].dot.id == d.id && ! seen[size_t (i)])
                at = i;
        if (at < 0) // a new dot: a silent slot, else one still fading out
            for (int pass = 0; pass < 2 && at < 0; ++pass)
                for (int i = 0; i < kSlots && at < 0; ++i)
                {
                    const auto& s = slots[size_t (i)];
                    if (! s.active && ! seen[size_t (i)] && (pass == 1 || ! s.live))
                        at = i;
                }
        if (at < 0)
            continue;
        auto& s = slots[size_t (at)];
        if (! s.active)
        {
            s.active = true;
            s.live = true;
            s.fresh = true;
        }
        s.dot = d;
        seen[size_t (at)] = true;
    }
    for (int i = 0; i < kSlots; ++i)
        if (! seen[size_t (i)])
            slots[size_t (i)].active = false; // fades out, then goes silent
}

void Engine::process (float* L, float* R, int n, const EngineParams& p) noexcept
{
    n = std::min (n, maxBlock);
    if (n <= 0)
        return;
    const float fb = float (0.98 * std::clamp (p.feedback, 0.0, 1.0));
    const double rot = p.rotateDeg * kPi / 180.0;
    const double spd = std::max (1.0e-4, p.secondsPerDistance) * fs; // samples per distance 1
    lastSpd = spd;
    const double glideMs = 20.0;
    const bool xfMode = true;

    // ---- per dot, once a block ------------------------------------------------------------------
    for (auto& s : slots)
    {
        if (! s.live)
        {
            s.peak = 0.0f;
            continue;
        }
        const auto& d = s.dot;
        const double qx = d.x * std::cos (rot) + d.y * std::sin (rot);
        const double qy = -d.x * std::sin (rot) + d.y * std::cos (rot);
        const double r = std::hypot (double (d.x), double (d.y));
        s.beamAngle = std::atan2 (qx, qy);
        const double az = std::atan2 (qx * std::clamp (p.width, 0.0, 2.0), qy);
        s.target = std::clamp (r * spd, 0.001 * fs, maxDelay);

        const double level = s.active ? double (d.level) * double (falloffAt (p, r)) : 0.0;
        const double fcAir = 20000.0 * std::pow (2500.0 / 20000.0, std::clamp (p.air, 0.0, 1.0) * std::min (1.0, r / 1.2));
        const double back = std::clamp (p.behind, 0.0, 1.0) * std::max (0.0, -std::cos (s.beamAngle));
        const double fcBack = 20000.0 * std::pow (1200.0 / 20000.0, back);
        const double coef = OnePole::coef (std::min ({ fcAir, fcBack, 0.45 * fs }), fs);
        const double smear = double (d.material) * std::clamp (p.diffuse, 0.0, 1.0);
        const double apG = 0.45 + 0.25 * double (d.material);

        s.headParams.azimuthDeg = az * 180.0 / kPi;
        s.headParams.elevationDeg = 0.0;
        s.headParams.distance = 0.2; // placement only: fjaru-eko-ko does distance itself
        s.headParams.widthDeg = 0.0;
        s.headParams.hyper = 0.35;
        s.headParams.air = 0.0;
        s.headParams.doppler = 0.0;
        const double pos = 0.5 * (std::sin (az) + 1.0);
        s.panLPrev = s.panL;
        s.panRPrev = s.panR;
        s.panL = float (std::cos (pos * kPi * 0.5));
        s.panR = float (std::sin (pos * kPi * 0.5));

        s.glide.prepare (fs, glideMs);
        if (s.fresh)
        {
            s.line.reset();
            s.lp = 0.0f;
            for (auto& a : s.ap)
                a.reset();
            s.head.reset();
            s.head.snapTo (s.headParams);
            s.glide.reset (s.target);
            s.xA = s.xB = s.cur = s.target;
            s.xfLeft = 0;
            s.gain.snap (0.0);
            s.lpCoef.snap (coef);
            s.smear.snap (smear);
            s.apGain.snap (apG);
            s.headMix.snap (p.head);
            s.panLPrev = s.panL;
            s.panRPrev = s.panR;
            s.fresh = false;
            s.ricFresh = true;
        }
        if (xfMode != s.xfMode) // switching how it moves: carry on from where it is
        {
            if (xfMode)
            {
                s.xA = s.xB = s.glide.next();
                s.xfLeft = 0;
            }
            else
                s.glide.reset (s.xB);
            s.xfMode = xfMode;
        }
        s.glide.setTarget (s.target);
        s.gain.set (level, n);
        s.lpCoef.set (coef, n);
        s.smear.set (smear, n);
        s.apGain.set (apG, n);
        s.headMix.set (std::clamp (p.head, 0.0, 1.0), n);
    }

    // ---- RICOCHET: who bounces to whom, how far ---------------------------------------------------
    if (p.ricochet)
    {
        const double ricMs = 300.0;
        for (int i = 0; i < kSlots; ++i)
        {
            auto& s = slots[size_t (i)];
            s.w.fill (0.0f);
            if (! s.active)
                continue;
            double sum = 0.0;
            for (int j = 0; j < kSlots; ++j)
            {
                const auto& o = slots[size_t (j)];
                if (j == i || ! o.active)
                    continue;
                const double dist = std::hypot (double (s.dot.x - o.dot.x), double (s.dot.y - o.dot.y));
                const double D = std::clamp (dist * spd, 0.0005 * fs, maxDelay);
                auto& sm = s.ric[size_t (j)];
                sm.prepare (fs, ricMs);
                if (s.ricFresh || o.ricFresh)
                    sm.reset (D);
                sm.setTarget (D);
                const double w = std::max (0.05, double (o.dot.level)) / (D / fs + 0.05);
                s.w[size_t (j)] = float (w);
                sum += w;
            }
            if (sum > 0.0)
                for (auto& w : s.w)
                    w = float (w / sum);
        }
        for (auto& s : slots)
            s.ricFresh = false;
    }

    // ---- TURNS: each dot's place in ORDER ---------------------------------------------------------
    {
        std::array<double, kSlots> ang {}, dist {};
        std::array<int, kSlots> ids {}, which {}, rk {};
        turnCount = 0;
        for (int i = 0; i < kSlots; ++i)
        {
            auto& s = slots[size_t (i)];
            s.rank = -1;
            if (! s.active || ! s.live)
                continue;
            const auto k = size_t (turnCount++);
            which[k] = i;
            ang[k] = s.beamAngle < 0.0 ? s.beamAngle + 2.0 * kPi : s.beamAngle;
            dist[k] = std::hypot (double (s.dot.x), double (s.dot.y));
            ids[k] = s.dot.id;
        }
        turns::rank (turnCount, ang.data(), dist.data(), ids.data(), p.order, rk.data());
        for (int k = 0; k < turnCount; ++k)
            slots[size_t (which[size_t (k)])].rank = rk[size_t (k)];
    }

    // ---- the sound, sample by sample (the dots feed each other) -----------------------------------
    const double turnsAmt = std::clamp (p.turns, 0.0, 1.0);
    const bool turnsOn = turnsAmt > 0.001 && turnCount > 1;
    const double stepInc = 1.0 / (std::max (0.01, p.stepSeconds) * fs);
    const double edgeSteps = std::min (0.1, 0.003 * fs * stepInc); // 3 ms between turns
    const float inK = float (1.0 - std::exp (-1.0 / (0.005 * fs)));
    const float quietLevel = 3.16e-4f; // -70 dB
    const int quietNeed = int (0.1 * fs);
    for (int t = 0; t < n; ++t)
    {
        const float raw = R != nullptr ? 0.5f * (L[t] + R[t]) : L[t];
        if (! inputOpen)
        {
            quietFor = std::abs (raw) < quietLevel ? quietFor + 1 : 0;
            if (quietFor > quietNeed)
                inputOpen = true;
        }
        inGain += ((inputOpen ? 1.0f : 0.0f) - inGain) * inK;
        input.push (raw * inGain);

        for (int i = 0; i < kSlots; ++i)
        {
            auto& s = slots[size_t (i)];
            if (! s.live)
                continue;
            float hit, self;
            double d;
            if (s.xfMode)
            {
                if (s.xfLeft == 0 && std::abs (s.target - s.xB) > 0.5)
                {
                    s.xA = s.xB;
                    s.xB = s.target;
                    s.xfLeft = xfLen;
                }
                const float a = s.xfLeft > 0 ? float (s.xfLeft) / float (xfLen) : 0.0f;
                hit = (1.0f - a) * input.readCubic (s.xB) + (a > 0.0f ? a * input.readCubic (s.xA) : 0.0f);
                self = (1.0f - a) * s.line.readCubic (std::max (0.0, s.xB - 1.0)) + (a > 0.0f ? a * s.line.readCubic (std::max (0.0, s.xA - 1.0)) : 0.0f);
                if (s.xfLeft > 0)
                    --s.xfLeft;
                d = s.xB;
            }
            else
            {
                d = s.glide.next();
                hit = input.readCubic (d);
                self = s.line.readCubic (std::max (0.0, d - 1.0));
            }
            if (turnsOn && s.active) // was it this dot's turn when this sound left the centre?
            {
                const double pos = p.stepPos + (double (t) - d) * stepInc;
                const double fl = std::floor (pos);
                const auto k = (long long) fl;
                double g = turns::whoAt (k, turnCount, p.order) == s.rank ? 1.0 : 0.0;
                if (const double fr = pos - fl; fr < edgeSteps)
                {
                    const double was = turns::whoAt (k - 1, turnCount, p.order) == s.rank ? 1.0 : 0.0;
                    g = was + (g - was) * (fr / edgeSteps);
                }
                hit *= float (1.0 - turnsAmt * (1.0 - g));
            }
            float back = self;
            if (p.ricochet && s.active)
            {
                back = 0.0f;
                bool any = false;
                for (int j = 0; j < kSlots; ++j)
                {
                    const float w = s.w[size_t (j)];
                    if (w <= 0.0f)
                        continue;
                    const double D = s.ric[size_t (j)].next();
                    back += w * slots[size_t (j)].line.readLinear (std::max (0.0, D - 1.0));
                    any = true;
                }
                if (! any)
                    back = self; // alone: it repeats itself
            }
            s.cur = d;
            const float e = hit + fb * back;
            s.lp += float (s.lpCoef.next()) * (e - s.lp);
            next[size_t (i)] = s.lp;
            mono[i][size_t (t)] = s.lp;
        }
        for (int i = 0; i < kSlots; ++i)
            if (slots[size_t (i)].live)
                slots[size_t (i)].line.push (next[size_t (i)]);
    }

    // ---- out: level, smear, placed round the head -----------------------------------------------
    const bool fading = fadeLeft > 0;
    for (int i = 0; i < kSlots; ++i)
    {
        auto& s = slots[size_t (i)];
        if (! s.live)
            continue;
        auto& m = mono[i];
        for (int t = 0; t < n; ++t)
        {
            float y = m[size_t (t)] * float (s.gain.next());
            const float g = float (s.apGain.next());
            float w = y;
            for (auto& a : s.ap)
                w = a.process (w, g);
            const float sm = float (s.smear.next());
            y += sm * (w - y);
            m[size_t (t)] = y;
            hl[size_t (t)] = y;
            hr[size_t (t)] = y;
        }
        s.head.process (hl.data(), hr.data(), n, s.headParams);
        float peak = 0.0f;
        for (int t = 0; t < n; ++t)
        {
            const float hm = float (s.headMix.next());
            const float a = float (t + 1) / float (n);
            const float pl = s.panLPrev + a * (s.panL - s.panLPrev), pr = s.panRPrev + a * (s.panR - s.panRPrev);
            float l = hm * hl[size_t (t)] + (1.0f - hm) * pl * m[size_t (t)];
            float r = hm * hr[size_t (t)] + (1.0f - hm) * pr * m[size_t (t)];
            peak = std::max ({ peak, std::abs (l), std::abs (r) });
            if (fading)
            {
                const float f = float (std::max (0, fadeLeft - t)) / float (fadeLen);
                l *= f;
                r *= f;
            }
            if (R != nullptr)
            {
                L[t] += l;
                R[t] += r;
            }
            else
                L[t] += 0.5f * (l + r);
        }
        s.peak = peak;
        if (! s.active && s.gain.v < 1.0e-6 && s.gain.target <= 0.0)
            s.live = false; // faded out: silent until a new dot takes it
    }

    if (fading)
    {
        fadeLeft -= n;
        if (fadeLeft <= 0)
            reset(); // the echoes are gone: clear every line
    }
}

} // namespace eko
