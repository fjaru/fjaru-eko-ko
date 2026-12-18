#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

/** TURNS (DESIGN.md): the dots take turns. Time is cut into steps (STEP, locked to the song); in
    each step only one dot echoes what leaves the centre, picked by ORDER. The engine and the map
    share this, so what you see is what plays. */
namespace turns
{
enum Order { Around, Out, In, Bounce, Dice };

/** A dot's direction, 0 = front, clockwise, 0..2 pi (after ROTATE, as the engine places it). */
inline double angleOf (double x, double y, double rotateDeg)
{
    const double rot = rotateDeg * 3.14159265358979323846 / 180.0;
    const double qx = x * std::cos (rot) + y * std::sin (rot), qy = -x * std::sin (rot) + y * std::cos (rot);
    const double a = std::atan2 (qx, qy);
    return a < 0.0 ? a + 2.0 * 3.14159265358979323846 : a;
}

/** Each dot's place in ORDER (0 = first). n <= 32. */
inline void rank (int n, const double* angle, const double* distance, const int* id, int order, int* out)
{
    std::array<int, 32> idx {};
    n = std::min (n, 32);
    for (int i = 0; i < n; ++i)
        idx[size_t (i)] = i;
    std::sort (idx.begin(), idx.begin() + n, [&] (int a, int b) {
        const double ka = order == Around ? angle[a] : order == In ? -distance[a] : distance[a];
        const double kb = order == Around ? angle[b] : order == In ? -distance[b] : distance[b];
        if (std::abs (ka - kb) > 1.0e-6)
            return ka < kb;
        return id[a] < id[b];
    });
    for (int k = 0; k < n; ++k)
        out[idx[size_t (k)]] = k;
}

inline std::uint64_t mix (std::uint64_t z)
{
    z += 0x9e3779b97f4a7c15ull;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

/** Whose turn step k is (a place in ORDER), of n dots. */
inline int whoAt (long long k, int n, int order)
{
    if (n <= 1)
        return 0;
    if (order == Bounce)
    {
        const long long p = 2 * n - 2;
        const long long m = ((k % p) + p) % p;
        return int (m < n ? m : p - m);
    }
    if (order == Dice) // a random dot each step, never the same twice in a row
    {
        const int prev = int (mix (std::uint64_t (k - 1)) % std::uint64_t (n));
        const int skip = 1 + int (mix (std::uint64_t (k) ^ 0x5bd1e995ull) % std::uint64_t (n - 1));
        return (prev + skip) % n;
    }
    return int (((k % n) + n) % n);
}
} // namespace turns
