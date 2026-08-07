#include <cstdio>
#include <cmath>
#include <vector>

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

#include "../Source/PitchShifter.h"

int main()
{
    const int SR = 44100;
    const int N = SR * 3;
    std::vector<float> in(N);
    const float freq = 220.0f;
    for (int i = 0; i < N; ++i)
        in[i] = 0.5f * std::sin(2.0f * 3.14159265f * freq * i / SR);

    PitchShifter ps;
    ps.prepare(SR, 1, 512);
    ps.setSemitones(-7.0f);   // down a fifth -> ratio ~0.667 -> ~146.8 Hz

    std::vector<float> out(N);
    const int block = 512;
    for (int off = 0; off < N; off += block)
    {
        int n = std::min(block, N - off);
        juce::AudioBuffer<float> b(1, n);
        for (int i = 0; i < n; ++i) b.setSample(0, i, in[off + i]);
        ps.process(b);
        for (int i = 0; i < n; ++i) out[off + i] = b.getSample(0, i);
    }

    // autocorrelation pitch estimate on steady-state portion
    int start = (int)(0.6 * SR);
    int len = N - start;
    double best = -1; int bestLag = 0;
    for (int lag = SR/400; lag < SR/50; ++lag)
    {
        double c = 0;
        for (int i = 0; i < len - lag; ++i)
            c += (double)out[start+i] * out[start+i+lag];
        if (c > best) { best = c; bestLag = lag; }
    }
    double est = (double)SR / bestLag;
    double expected = freq * std::pow(2.0, -7.0/12.0);
    printf("input %.1f Hz, shift -7, expected %.2f Hz, autocorr %.2f Hz\n", freq, expected, est);
    return (std::abs(est - expected) < 3.0) ? 0 : 1;
}
