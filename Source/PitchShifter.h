#pragma once

#include <juce_dsp/juce_dsp.h>
#include <juce_audio_basics/juce_audio_basics.h>

/*
    Time-domain granular pitch shifter.

    Two overlapping read pointers traverse a circular delay buffer. Each pointer
    advances at `ratio` samples per output sample (ratio = 2^(semitones/12)).
    A Hann window is applied to each voice; two voices offset by half a grain
    sum to unity, so the periodic "wrap" discontinuity is masked by a gain null.

    Reading the recent past at a different rate than it was written stretches
    (or compresses) the waveform, shifting pitch without changing duration.
*/
class PitchShifter
{
public:
    static constexpr int kGrainSize = 2048;   // power of two
    static constexpr int kGrainMask = kGrainSize - 1;
    static constexpr int kNumVoices = 2;
    static constexpr int kLatencySamples = kGrainSize / 2;

    void prepare(double sampleRate, int numChannels, int /*maxBlockSize*/)
    {
        sr = sampleRate;
        const int ch = juce::jmax(1, numChannels);
        ringBuffer.resize((size_t) ch, std::vector<float>((size_t) kGrainSize, 0.0f));
        writePos.assign((size_t) ch, 0);
        readPos.resize((size_t) ch);
        for (auto& v : readPos)
        {
            v[0] = 0.0f;
            v[1] = (float) (kGrainSize / kNumVoices); // 180 degree window offset
        }
        ratioSmoother.reset(sampleRate, 0.02); // 20ms ramp avoids clicks on retune
        ratioSmoother.setCurrentAndTargetValue(ratio);
        ratioSmoother.setTargetValue(ratio);
    }

    void reset()
    {
        for (auto& buf : ringBuffer)
            std::fill(buf.begin(), buf.end(), 0.0f);
        for (auto& v : readPos)
        {
            v[0] = 0.0f;
            v[1] = (float) (kGrainSize / kNumVoices);
        }
        std::fill(writePos.begin(), writePos.end(), 0);
    }

    void setSemitones(float semitones)
    {
        const float newRatio = std::pow(2.0f, semitones / 12.0f);
        ratioSmoother.setTargetValue(newRatio);
    }

    // Processes every channel of `buffer` in place.
    void process(juce::AudioBuffer<float>& buffer)
    {
        const int numChannels = juce::jmin(buffer.getNumChannels(), (int) ringBuffer.size());
        const int numSamples = buffer.getNumSamples();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = buffer.getWritePointer(ch);
            auto& ring = ringBuffer[(size_t) ch];
            int wp = writePos[(size_t) ch];
            auto& rp = readPos[(size_t) ch];

            for (int i = 0; i < numSamples; ++i)
            {
                ring[(size_t) wp] = data[i];

                ratio = ratioSmoother.getNextValue();

                float out = 0.0f;
                for (size_t v = 0; v < (size_t) kNumVoices; ++v)
                {
                    const float pos = rp[v];
                    const float phase = pos * kInvGrain;
                    const float gain = 0.5f * (1.0f - std::cos(kTwoPi * phase));
                    out += readCubic(ring, pos) * gain;
                }

                data[i] = out;

                wp = (wp + 1) & kGrainMask;
                for (size_t v = 0; v < (size_t) kNumVoices; ++v)
                {
                    rp[v] += ratio;
                    while (rp[v] >= (float) kGrainSize) rp[v] -= (float) kGrainSize;
                    while (rp[v] < 0.0f)                rp[v] += (float) kGrainSize;
                }
            }

            writePos[(size_t) ch] = wp;
        }
    }

    static int getLatencySamples() noexcept { return kLatencySamples; }

private:
    static inline float readCubic(const std::vector<float>& ring, float pos)
    {
        const int i1 = (int) std::floor(pos);
        const float frac = pos - (float) i1;
        const int i0 = (i1 - 1) & kGrainMask;
        const int i2 = (i1 + 1) & kGrainMask;
        const int i3 = (i1 + 2) & kGrainMask;

        const float y0 = ring[(size_t) i0];
        const float y1 = ring[(size_t) i1];
        const float y2 = ring[(size_t) i2];
        const float y3 = ring[(size_t) i3];

        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return (((c3 * frac + c2) * frac + c1) * frac + c0);
    }

    double sr = 44100.0;
    std::vector<std::vector<float>> ringBuffer;
    std::vector<int> writePos;
    std::vector<std::array<float, kNumVoices>> readPos;

    float ratio = 1.0f;
    juce::SmoothedValue<float> ratioSmoother;

    static constexpr float kTwoPi = 6.28318530718f;
    static constexpr float kInvGrain = 1.0f / (float) kGrainSize;
};
