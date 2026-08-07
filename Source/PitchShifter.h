#pragma once

#include <juce_dsp/juce_dsp.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <vector>

/*
    Phase-vocoder pitch shifter (frequency-domain, duration-preserving).

    Per hop H = N/4 we: take an N-point Hann-windowed analysis frame, forward
    FFT, unwrap per-bin phase advance to get each bin's true instantaneous
    frequency, scale the spectrum by `ratio` (new bin j inherits magnitude and
    true-freq from old bin j/ratio), advance each new bin's phase by its new
    true-freq × H, inverse FFT, Hann-window (synthesis), and overlap-add into a
    ring. After each frame the oldest H samples (now fully overlapped by all 4
    contributing frames) are released into an output FIFO; dividing each output
    sample by the running squared-window weight reconstructs unity gain and
    handles the startup/shutdown edges cleanly.

    Latency is one analysis frame (N samples). Pitch is exact — no granular
    warble / octave-reinforcement artifacts.
*/
class PitchShifter
{
public:
    static constexpr int kFFTOrder = 11;
    static constexpr int kFFTSize  = 1 << kFFTOrder;     // 2048
    static constexpr int kHop      = kFFTSize / 4;       // 512 (75% overlap)
    static constexpr int kBins      = kFFTSize / 2 + 1;  // 1025
    static constexpr int kLatencySamples = kFFTSize;    // one frame

    void prepare(double sampleRate, int numChannels, int maxBlockSize)
    {
        juce::ignoreUnused(sampleRate);
        fft = std::make_unique<juce::dsp::FFT>(kFFTOrder);

        window.assign((size_t) kFFTSize, 0.0f);
        for (int i = 0; i < kFFTSize; ++i)
            window[(size_t) i] = 0.5f * (1.0f - std::cos(kTwoPi * (float) i / (float) kFFTSize));

        omega.assign((size_t) kBins, 0.0f);
        for (int k = 0; k < kBins; ++k)
            omega[(size_t) k] = kTwoPi * (float) k / (float) kFFTSize;

        const int ch = juce::jmax(1, numChannels);
        channels.assign((size_t) ch, ChannelState{});
        for (auto& c : channels)
        {
            c.inputFIFO.clear();
            c.inputFIFO.reserve((size_t) (kFFTSize + juce::jmax(maxBlockSize, kHop) + kHop));
            c.outputRing.assign((size_t) kFFTSize, 0.0f);
            c.weightRing.assign((size_t) kFFTSize, 0.0f);
            c.writePos = 0;
            c.outFIFO.clear();
            c.outFIFO.reserve((size_t) (kFFTSize + maxBlockSize + kHop));
            c.prevPhi.assign((size_t) kBins, 0.0f);
            c.prevOutPhi.assign((size_t) kBins, 0.0f);
        }

        fftData.assign((size_t) (2 * kFFTSize), 0.0f);
        oldMag.assign((size_t) kBins, 0.0f);
        oldTF.assign((size_t) kBins, 0.0f);
        ratio = 1.0f;
        targetRatio = 1.0f;
    }

    void reset()
    {
        for (auto& c : channels)
        {
            c.inputFIFO.clear();
            std::fill(c.outputRing.begin(), c.outputRing.end(), 0.0f);
            std::fill(c.weightRing.begin(), c.weightRing.end(), 0.0f);
            c.writePos = 0;
            c.outFIFO.clear();
            std::fill(c.prevPhi.begin(), c.prevPhi.end(), 0.0f);
            std::fill(c.prevOutPhi.begin(), c.prevOutPhi.end(), 0.0f);
        }
        ratio = 1.0f;
        targetRatio = 1.0f;
    }

    void setSemitones(float semitones)
    {
        targetRatio = std::pow(2.0f, semitones / 12.0f);
    }

    void process(juce::AudioBuffer<float>& buffer)
    {
        const int numChannels = juce::jmin(buffer.getNumChannels(), (int) channels.size());
        const int numSamples  = buffer.getNumSamples();

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& c = channels[(size_t) ch];
            auto* data = buffer.getWritePointer(ch);

            // push input
            c.inputFIFO.insert(c.inputFIFO.end(), data, data + numSamples);

            // process frames
            while ((int) c.inputFIFO.size() >= kFFTSize)
            {
                ratio += (targetRatio - ratio) * 0.1f;   // ~per-frame smoothing
                processFrame(c);
                c.inputFIFO.erase(c.inputFIFO.begin(), c.inputFIFO.begin() + kHop);
            }

            // pull output from FIFO (silence if not enough yet — the latency)
            const int avail = (int) c.outFIFO.size();
            if (avail >= numSamples)
            {
                std::copy(c.outFIFO.begin(), c.outFIFO.begin() + numSamples, data);
                c.outFIFO.erase(c.outFIFO.begin(), c.outFIFO.begin() + numSamples);
            }
            else
            {
                // startup transient: pad the missing tail with silence
                std::copy(c.outFIFO.begin(), c.outFIFO.end(), data);
                std::fill(data + avail, data + numSamples, 0.0f);
                c.outFIFO.clear();
            }
        }
    }

private:
    struct ChannelState
    {
        std::vector<float> inputFIFO;
        std::vector<float> outputRing;   // size kFFTSize, overlap-add accumulator
        std::vector<float> weightRing;   // running sum of window^2
        int writePos = 0;
        std::vector<float> outFIFO;      // released, ready-to-read samples
        std::vector<float> prevPhi;
        std::vector<float> prevOutPhi;
    };

    void processFrame(ChannelState& c)
    {
        // ---- analysis: window + forward FFT (real-only) ----
        std::fill(fftData.begin(), fftData.end(), 0.0f);
        for (int i = 0; i < kFFTSize; ++i)
            fftData[(size_t) i] = c.inputFIFO[(size_t) i] * window[(size_t) i];

        fft->performRealOnlyForwardTransform(fftData.data(), true);

        for (int k = 0; k < kBins; ++k)
        {
            const float re = fftData[(size_t) (2 * k)];
            const float im = fftData[(size_t) (2 * k + 1)];
            const float mag = std::sqrt(re * re + im * im);
            const float phi = std::atan2(im, re);

            float dphi = phi - c.prevPhi[(size_t) k] - omega[(size_t) k] * (float) kHop;
            dphi -= kTwoPi * std::round(dphi / kTwoPi);     // wrap to [-pi, pi]
            const float trueFreq = omega[(size_t) k] + dphi / (float) kHop;

            oldMag[(size_t) k] = mag;
            oldTF[(size_t) k]  = trueFreq;
            c.prevPhi[(size_t) k] = phi;
        }

        // ---- scale spectrum by ratio; advance phases ----
        std::fill(fftData.begin(), fftData.end(), 0.0f);
        for (int j = 0; j < kBins; ++j)
        {
            const float src = (float) j / ratio;
            int i0 = (int) std::floor(src);
            float frac = src - (float) i0;
            if (i0 < 0)         { i0 = 0; frac = 0.0f; }
            if (i0 > kBins - 1)  { i0 = kBins - 1; frac = 0.0f; }
            const int i1 = juce::jmin(i0 + 1, kBins - 1);

            const float mag = oldMag[(size_t) i0] * (1.0f - frac) + oldMag[(size_t) i1] * frac;
            const float tf  = (oldTF[(size_t) i0] * (1.0f - frac) + oldTF[(size_t) i1] * frac) * ratio;
            const float nphi = c.prevOutPhi[(size_t) j] + tf * (float) kHop;
            c.prevOutPhi[(size_t) j] = nphi;

            fftData[(size_t) (2 * j)]     = mag * std::cos(nphi);
            fftData[(size_t) (2 * j + 1)] = mag * std::sin(nphi);
        }

        // ---- synthesis: inverse FFT + window + overlap-add ----
        fft->performRealOnlyInverseTransform(fftData.data());

        for (int i = 0; i < kFFTSize; ++i)
        {
            const int pos = (c.writePos + i) % kFFTSize;
            const float w = window[(size_t) i];
            c.outputRing[(size_t) pos] += fftData[(size_t) i] * w;
            c.weightRing[(size_t) pos] += w * w;
        }

        // release the kHop samples now fully overlapped (the oldest kHop behind writePos)
        for (int i = 0; i < kHop; ++i)
        {
            const int pos = (c.writePos + i) % kFFTSize;   // [writePos, writePos+kHop)
            const float w = c.weightRing[(size_t) pos];
            float s = c.outputRing[(size_t) pos];
            // suppress under-overlapped (startup/shutdown) positions where the
            // running window weight is too small to normalize stably
            if (w > 0.01f) s /= w; else s = 0.0f;
            c.outFIFO.push_back(s);
            c.outputRing[(size_t) pos] = 0.0f;
            c.weightRing[(size_t) pos] = 0.0f;
        }

        c.writePos = (c.writePos + kHop) % kFFTSize;
    }

    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, omega;
    std::vector<ChannelState> channels;
    std::vector<float> fftData, oldMag, oldTF;
    float ratio = 1.0f, targetRatio = 1.0f;

    static constexpr float kTwoPi = 6.28318530718f;
};
