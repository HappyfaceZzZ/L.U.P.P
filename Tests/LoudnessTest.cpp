// Sanity checks for the loudness meter against EBU Tech 3341 / 3342 test cases.
// Build: cmake -B build -DLUPP_BUILD_TESTS=ON && cmake --build build --target LoudnessTest

#include "dsp/LoudnessMeter.h"
#include <cstdio>
#include <vector>
#include <cmath>

using lupp::LoudnessMeter;

struct Segment { double seconds; double dbfs; };

static void feed (LoudnessMeter& m, double fs, const std::vector<Segment>& segs, double freq = 1000.0)
{
    const double pi = 3.14159265358979323846;
    std::vector<float> l (512), r (512);
    double phase = 0.0;
    for (auto& s : segs)
    {
        const double amp = std::pow (10.0, s.dbfs / 20.0);
        long remaining = (long) std::lround (s.seconds * fs);
        while (remaining > 0)
        {
            const int n = (int) std::min<long> (remaining, 512);
            for (int i = 0; i < n; ++i)
            {
                l[(size_t) i] = r[(size_t) i] = (float) (amp * std::sin (phase));
                phase += 2.0 * pi * freq / fs;
            }
            const float* ch[] = { l.data(), r.data() };
            m.process (ch, 2, n);
            remaining -= n;
        }
    }
}

static int failures = 0;
static void expect (const char* name, double got, double want, double tol)
{
    const bool ok = std::abs (got - want) <= tol;
    std::printf ("%-44s got %8.2f  want %8.2f  %s\n", name, got, want, ok ? "OK" : "FAIL");
    if (! ok) ++failures;
}

int main()
{
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        std::printf ("--- %.0f Hz ---\n", fs);
        LoudnessMeter m;

        m.prepare (fs, 2); feed (m, fs, { { 20, -23 } });
        expect ("3341 #1  -23 dBFS sine: integrated", m.integrated(), -23, 0.1);
        expect ("3341 #1  -23 dBFS sine: momentary",  m.momentary(),  -23, 0.1);
        expect ("3341 #1  -23 dBFS sine: short-term", m.shortTerm(),  -23, 0.1);

        m.prepare (fs, 2); feed (m, fs, { { 20, -33 } });
        expect ("3341 #2  -33 dBFS sine: integrated", m.integrated(), -33, 0.1);

        m.prepare (fs, 2); feed (m, fs, { { 10, -36 }, { 60, -23 }, { 10, -36 } });
        expect ("3341 #3  relative gate", m.integrated(), -23, 0.1);

        m.prepare (fs, 2); feed (m, fs, { { 10, -72 }, { 10, -36 }, { 60, -23 }, { 10, -36 }, { 10, -72 } });
        expect ("3341 #4  absolute + relative gate", m.integrated(), -23, 0.1);

        m.prepare (fs, 2); feed (m, fs, { { 20, -20 }, { 20, -30 } });
        expect ("3342 #1  LRA 10 LU", m.loudnessRange(), 10, 1);

        m.prepare (fs, 2); feed (m, fs, { { 20, -20 }, { 20, -15 } });
        expect ("3342 #2  LRA 5 LU", m.loudnessRange(), 5, 1);

        m.prepare (fs, 2); feed (m, fs, { { 20, -40 }, { 20, -20 } });
        expect ("3342 #3  LRA 20 LU", m.loudnessRange(), 20, 1);

        m.prepare (fs, 2); feed (m, fs, { { 20, -6 } });
        expect ("sample peak -6 dBFS", m.samplePeakDb(), -6, 0.05);
    }

    std::printf (failures == 0 ? "\nAll tests passed\n" : "\n%d test(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
