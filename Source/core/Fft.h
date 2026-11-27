#pragma once

#include <cmath>
#include <vector>

namespace bl
{

/** A small in-place radix-2 complex FFT. The analysis here only needs a 1024
    point transform every few milliseconds, so there is no reason to pull in a
    full FFT library for it. */
class Fft
{
public:
    void prepare (int order)
    {
        n = 1 << order;
        re.assign ((size_t) n, 0.0f);
        im.assign ((size_t) n, 0.0f);
        rev.assign ((size_t) n, 0);

        cosTable.resize ((size_t) n / 2);
        sinTable.resize ((size_t) n / 2);

        for (int i = 0; i < n / 2; ++i)
        {
            const double angle = -2.0 * 3.14159265358979323846 * (double) i / (double) n;
            cosTable[(size_t) i] = (float) std::cos (angle);
            sinTable[(size_t) i] = (float) std::sin (angle);
        }

        int bits = 0;
        while ((1 << bits) < n)
            ++bits;

        for (int i = 0; i < n; ++i)
        {
            int x = i, r = 0;

            for (int b = 0; b < bits; ++b)
            {
                r = (r << 1) | (x & 1);
                x >>= 1;
            }

            rev[(size_t) i] = r;
        }
    }

    int size() const noexcept { return n; }

    /** Fills real/imag with the transform of `input` (which must hold n samples). */
    void forward (const float* input)
    {
        for (int i = 0; i < n; ++i)
        {
            re[(size_t) i] = input[(size_t) i];
            im[(size_t) i] = 0.0f;
        }

        for (int i = 0; i < n; ++i)
        {
            const int j = rev[(size_t) i];

            if (j > i)
            {
                std::swap (re[(size_t) i], re[(size_t) j]);
                std::swap (im[(size_t) i], im[(size_t) j]);
            }
        }

        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1;
            const int step = n / len;

            for (int i = 0; i < n; i += len)
            {
                for (int j = 0; j < half; ++j)
                {
                    const int k = j * step;
                    const float wr = cosTable[(size_t) k];
                    const float wi = sinTable[(size_t) k];

                    const int a = i + j;
                    const int b = a + half;

                    const float tr = re[(size_t) b] * wr - im[(size_t) b] * wi;
                    const float ti = re[(size_t) b] * wi + im[(size_t) b] * wr;

                    re[(size_t) b] = re[(size_t) a] - tr;
                    im[(size_t) b] = im[(size_t) a] - ti;
                    re[(size_t) a] += tr;
                    im[(size_t) a] += ti;
                }
            }
        }
    }

    /** Power at bin k. */
    float power (int k) const noexcept
    {
        return re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k];
    }

private:
    int n = 0;
    std::vector<float> re, im;
    std::vector<float> cosTable, sinTable;
    std::vector<int> rev;
};

} // namespace bl
