#pragma once

#include <vector>

namespace fjaru::dsp
{

/** Schroeder allpass with an integer delay, settable up to the prepared maximum
    (w[n] = x[n] + g w[n-M], y[n] = -g w[n] + w[n-M]). */
class Allpass
{
public:
    void prepare (int maxDelay)
    {
        buf.assign (static_cast<size_t> (maxDelay) + 1, 0.0f);
        pos = 0;
        len = maxDelay;
    }
    void reset() noexcept { std::fill (buf.begin(), buf.end(), 0.0f); }
    void setDelay (int m) noexcept { len = m < 1 ? 1 : m > static_cast<int> (buf.size()) - 1 ? static_cast<int> (buf.size()) - 1 : m; }

    float process (float x, float g) noexcept
    {
        const int size = static_cast<int> (buf.size());
        int r = pos - len;
        if (r < 0)
            r += size;
        const float d = buf[static_cast<size_t> (r)];
        const float w = x + g * d;
        buf[static_cast<size_t> (pos)] = w;
        if (++pos == size)
            pos = 0;
        return d - g * w;
    }

private:
    std::vector<float> buf { 0.0f, 0.0f };
    int pos = 0, len = 1;
};

} // namespace fjaru::dsp
