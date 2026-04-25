#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <functiondiscoverykeys_devpkey.h>
#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <algorithm>
#include <cmath>
#include <complex>
#include <array>
#include <map>
#include <thread>
#include <mutex>
#include <atomic>
#include <queue>
#include <stdexcept>
#include <numeric>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

namespace Tweakify {
namespace Micify {

    constexpr size_t FFT_SIZE = 2048;
    constexpr size_t OVERLAP = FFT_SIZE / 2;
    constexpr float PI = 3.14159265358979323846f;
    constexpr float TWO_PI = 2.0f * PI;

    struct AudioFormat {
        UINT32 sampleRate;
        UINT16 channels;
        UINT16 bitsPerSample;
        UINT32 blockAlign;
        UINT32 avgBytesPerSec;
    };

    struct FilterConfig {
        float noiseReductionAmount;
        float echoReductionAmount;
        float gainDb;
        bool enableAGC;
        float agcTargetLevel;
        float agcMaxGain;
        float agcMinGain;
        bool enableHighPassFilter;
        float highPassCutoffHz;
        bool enableLowPassFilter;
        float lowPassCutoffHz;
        bool enableDeEsser;
        float deEsserThreshold;
        bool enableCompressor;
        float compressorRatio;
        float compressorThreshold;
        float compressorAttack;
        float compressorRelease;
        bool enableLimiter;
        float limiterCeiling;
    };

    class MathUtils {
    public:
        static float DbToLinear(float db) {
            return std::pow(10.0f, db / 20.0f);
        }

        static float LinearToDb(float linear) {
            if (linear <= 0.0f) return -144.0f;
            return 20.0f * std::log10(linear);
        }

        static float Clamp(float val, float min, float max) {
            return std::max(min, std::min(max, val));
        }

        static float SmoothStep(float edge0, float edge1, float x) {
            x = Clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
            return x * x * (3.0f - 2.0f * x);
        }
    };

    class HannWindow {
        std::vector<float> window_;
    public:
        explicit HannWindow(size_t size) : window_(size) {
            for (size_t i = 0; i < size; ++i) {
                window_[i] = 0.5f * (1.0f - std::cos(TWO_PI * i / (size - 1)));
            }
        }
        void Apply(std::vector<float>& buf) const {
            for (size_t i = 0; i < std::min(buf.size(), window_.size()); ++i) {
                buf[i] *= window_[i];
            }
        }
        const std::vector<float>& Data() const { return window_; }
    };

    class FFT {
    public:
        using Complex = std::complex<float>;

        static void Forward(std::vector<Complex>& data) {
            size_t n = data.size();
            if (n <= 1) return;
            for (size_t i = 1, j = 0; i < n; ++i) {
                size_t bit = n >> 1;
                for (; j & bit; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j) std::swap(data[i], data[j]);
            }
            for (size_t len = 2; len <= n; len <<= 1) {
                float ang = -TWO_PI / len;
                Complex wlen(std::cos(ang), std::sin(ang));
                for (size_t i = 0; i < n; i += len) {
                    Complex w(1.0f, 0.0f);
                    for (size_t j = 0; j < len / 2; ++j) {
                        Complex u = data[i + j];
                        Complex v = data[i + j + len / 2] * w;
                        data[i + j] = u + v;
                        data[i + j + len / 2] = u - v;
                        w *= wlen;
                    }
                }
            }
        }

        static void Inverse(std::vector<Complex>& data) {
            for (auto& c : data) c = std::conj(c);
            Forward(data);
            for (auto& c : data) c = std::conj(c) / static_cast<float>(data.size());
        }

        static std::vector<float> PowerSpectrum(const std::vector<Complex>& data) {
            std::vector<float> ps(data.size() / 2 + 1);
            for (size_t i = 0; i < ps.size(); ++i) {
                ps[i] = std::norm(data[i]);
            }
            return ps;
        }
    };

    class SpectralNoiseGate {
        std::vector<float> noiseProfile_;
        float reductionFactor_;
        HannWindow window_;
        bool profileEstablished_;
        size_t profileFrameCount_;
        static constexpr size_t PROFILE_FRAMES = 30;

    public:
        SpectralNoiseGate(float reductionFactor = 0.85f)
            : reductionFactor_(reductionFactor)
            , window_(FFT_SIZE)
            , profileEstablished_(false)
            , profileFrameCount_(0)
            , noiseProfile_(FFT_SIZE / 2 + 1, 0.0f) {}

        void EstimateNoiseProfile(const std::vector<float>& silentBuffer) {
            std::vector<FFT::Complex> spectrum(FFT_SIZE);
            for (size_t i = 0; i < std::min(FFT_SIZE, silentBuffer.size()); ++i) {
                spectrum[i] = FFT::Complex(silentBuffer[i], 0.0f);
            }
            window_.Apply(reinterpret_cast<std::vector<float>&>(spectrum));
            FFT::Forward(spectrum);
            auto ps = FFT::PowerSpectrum(spectrum);
            for (size_t i = 0; i < noiseProfile_.size(); ++i) {
                noiseProfile_[i] = noiseProfile_[i] * 0.9f + ps[i] * 0.1f;
            }
            if (++profileFrameCount_ >= PROFILE_FRAMES) {
                profileEstablished_ = true;
            }
        }

        std::vector<float> Process(const std::vector<float>& input) {
            if (!profileEstablished_ || input.size() < FFT_SIZE) return input;
            std::vector<FFT::Complex> spectrum(FFT_SIZE);
            for (size_t i = 0; i < FFT_SIZE; ++i) {
                spectrum[i] = FFT::Complex(i < input.size() ? input[i] : 0.0f, 0.0f);
            }
            window_.Apply(reinterpret_cast<std::vector<float>&>(spectrum));
            FFT::Forward(spectrum);
            for (size_t i = 0; i <= FFT_SIZE / 2; ++i) {
                float power = std::norm(spectrum[i]);
                float noiseFloor = noiseProfile_[i] * (1.0f + reductionFactor_);
                float gain = (power > noiseFloor) ? 1.0f : (power / noiseFloor);
                gain = MathUtils::SmoothStep(0.0f, 1.0f, gain);
                spectrum[i] *= gain;
                if (i > 0 && i < FFT_SIZE / 2) {
                    spectrum[FFT_SIZE - i] *= gain;
                }
            }
            FFT::Inverse(spectrum);
            std::vector<float> output(FFT_SIZE);
            for (size_t i = 0; i < FFT_SIZE; ++i) {
                output[i] = spectrum[i].real();
            }
            return output;
        }
    };

    class DynamicCompressor {
        float ratio_;
        float thresholdDb_;
        float attackCoef_;
        float releaseCoef_;
        float gainDb_;
        float envelopeDb_;

    public:
        DynamicCompressor(float ratio = 4.0f, float thresholdDb = -20.0f,
            float attackMs = 5.0f, float releaseMs = 100.0f,
            float sampleRate = 48000.0f)
            : ratio_(ratio)
            , thresholdDb_(thresholdDb)
            , gainDb_(0.0f)
            , envelopeDb_(-144.0f) {
            attackCoef_ = std::exp(-1.0f / (attackMs * 0.001f * sampleRate));
            releaseCoef_ = std::exp(-1.0f / (releaseMs * 0.001f * sampleRate));
        }

        float ProcessSample(float sample) {
            float inputDb = MathUtils::LinearToDb(std::abs(sample));
            if (inputDb > envelopeDb_) {
                envelopeDb_ = attackCoef_ * envelopeDb_ + (1.0f - attackCoef_) * inputDb;
            } else {
                envelopeDb_ = releaseCoef_ * envelopeDb_ + (1.0f - releaseCoef_) * inputDb;
            }
            float overshootDb = envelopeDb_ - thresholdDb_;
            if (overshootDb > 0.0f) {
                gainDb_ = -overshootDb * (1.0f - 1.0f / ratio_);
            } else {
                gainDb_ = 0.0f;
            }
            return sample * MathUtils::DbToLinear(gainDb_);
        }

        std::vector<float> ProcessBuffer(const std::vector<float>& input) {
            std::vector<float> output(input.size());
            for (size_t i = 0; i < input.size(); ++i) {
                output[i] = ProcessSample(input[i]);
            }
            return output;
        }
    };

    class BiquadFilter {
        enum class Type { LowPass, HighPass, BandPass, Notch, Peak, LowShelf, HighShelf };
        float b0_, b1_, b2_, a1_, a2_;
        float x1_, x2_, y1_, y2_;

    public:
        BiquadFilter() : b0_(1), b1_(0), b2_(0), a1_(0), a2_(0), x1_(0), x2_(0), y1_(0), y2_(0) {}

        void SetHighPass(float freq, float sampleRate, float q = 0.707f) {
            float w0 = TWO_PI * freq / sampleRate;
            float cosw0 = std::cos(w0);
            float sinw0 = std::sin(w0);
            float alpha = sinw0 / (2.0f * q);
            float a0 = 1.0f + alpha;
            b0_ = ((1.0f + cosw0) / 2.0f) / a0;
            b1_ = (-(1.0f + cosw0)) / a0;
            b2_ = b0_;
            a1_ = (-2.0f * cosw0) / a0;
            a2_ = (1.0f - alpha) / a0;
        }

        void SetLowPass(float freq, float sampleRate, float q = 0.707f) {
            float w0 = TWO_PI * freq / sampleRate;
            float cosw0 = std::cos(w0);
            float sinw0 = std::sin(w0);
            float alpha = sinw0 / (2.0f * q);
            float a0 = 1.0f + alpha;
            b0_ = ((1.0f - cosw0) / 2.0f) / a0;
            b1_ = (1.0f - cosw0) / a0;
            b2_ = b0_;
            a1_ = (-2.0f * cosw0) / a0;
            a2_ = (1.0f - alpha) / a0;
        }

        float Process(float x) {
            float y = b0_ * x + b1_ * x1_ + b2_ * x2_ - a1_ * y1_ - a2_ * y2_;
            x2_ = x1_; x1_ = x;
            y2_ = y1_; y1_ = y;
            return y;
        }

        std::vector<float> ProcessBuffer(const std::vector<float>& input) {
            std::vector<float> out(input.size());
            for (size_t i = 0; i < input.size(); ++i) {
                out[i] = Process(input[i]);
            }
            return out;
        }
    };

    class AutoGainController {
        float targetLevelDb_;
        float maxGainDb_;
        float minGainDb_;
        float currentGainDb_;
        float attackCoef_;
        float releaseCoef_;

    public:
        AutoGainController(float targetDb = -18.0f, float maxDb = 30.0f, float minDb = -30.0f)
            : targetLevelDb_(targetDb), maxGainDb_(maxDb), minGainDb_(minDb), currentGainDb_(0.0f) {
            attackCoef_ = 0.999f;
            releaseCoef_ = 0.99f;
        }

        std::vector<float> Process(const std::vector<float>& input) {
            if (input.empty()) return {};
            float rms = std::sqrt(std::inner_product(input.begin(), input.end(), input.begin(), 0.0f) / input.size());
            float inputDb = MathUtils::LinearToDb(rms);
            float neededGainDb = targetLevelDb_ - inputDb;
            neededGainDb = MathUtils::Clamp(neededGainDb, minGainDb_, maxGainDb_);
            float coef = (neededGainDb > currentGainDb_) ? attackCoef_ : releaseCoef_;
            currentGainDb_ = coef * currentGainDb_ + (1.0f - coef) * neededGainDb;
            float gain = MathUtils::DbToLinear(currentGainDb_);
            std::vector<float> output(input.size());
            for (size_t i = 0; i < input.size(); ++i) {
                output[i] = MathUtils::Clamp(input[i] * gain, -1.0f, 1.0f);
            }
            return output;
        }
    };

    class AudioFilterEngine {
        FilterConfig config_;
        std::unique_ptr<SpectralNoiseGate> noiseGate_;
        std::unique_ptr<DynamicCompressor> compressor_;
        std::unique_ptr<BiquadFilter> highPassFilter_;
        std::unique_ptr<BiquadFilter> lowPassFilter_;
        std::unique_ptr<AutoGainController> agc_;
        float sampleRate_;
        std::mutex mutex_;
        std::atomic<bool> active_{false};

    public:
        explicit AudioFilterEngine(float sampleRate = 48000.0f) : sampleRate_(sampleRate) {
            config_.noiseReductionAmount = 0.85f;
            config_.echoReductionAmount = 0.6f;
            config_.gainDb = 0.0f;
            config_.enableAGC = true;
            config_.agcTargetLevel = -18.0f;
            config_.agcMaxGain = 30.0f;
            config_.agcMinGain = -30.0f;
            config_.enableHighPassFilter = true;
            config_.highPassCutoffHz = 80.0f;
            config_.enableLowPassFilter = false;
            config_.lowPassCutoffHz = 8000.0f;
            config_.enableCompressor = true;
            config_.compressorRatio = 4.0f;
            config_.compressorThreshold = -20.0f;
            config_.compressorAttack = 5.0f;
            config_.compressorRelease = 100.0f;
            config_.enableLimiter = true;
            config_.limiterCeiling = -0.3f;
        }

        void Initialize() {
            noiseGate_ = std::make_unique<SpectralNoiseGate>(config_.noiseReductionAmount);
            compressor_ = std::make_unique<DynamicCompressor>(
                config_.compressorRatio, config_.compressorThreshold,
                config_.compressorAttack, config_.compressorRelease, sampleRate_);
            highPassFilter_ = std::make_unique<BiquadFilter>();
            highPassFilter_->SetHighPass(config_.highPassCutoffHz, sampleRate_);
            lowPassFilter_ = std::make_unique<BiquadFilter>();
            lowPassFilter_->SetLowPass(config_.lowPassCutoffHz, sampleRate_);
            agc_ = std::make_unique<AutoGainController>(
                config_.agcTargetLevel, config_.agcMaxGain, config_.agcMinGain);
            active_ = true;
        }

        std::vector<float> Process(const std::vector<float>& input) {
            if (!active_) return input;
            std::lock_guard<std::mutex> lock(mutex_);
            std::vector<float> buf = input;
            if (config_.enableHighPassFilter && highPassFilter_) {
                buf = highPassFilter_->ProcessBuffer(buf);
            }
            if (config_.noiseReductionAmount > 0.0f && noiseGate_) {
                buf = noiseGate_->Process(buf);
            }
            if (config_.enableCompressor && compressor_) {
                buf = compressor_->ProcessBuffer(buf);
            }
            if (config_.enableAGC && agc_) {
                buf = agc_->Process(buf);
            }
            if (config_.enableLowPassFilter && lowPassFilter_) {
                buf = lowPassFilter_->ProcessBuffer(buf);
            }
            if (config_.enableLimiter) {
                float ceiling = MathUtils::DbToLinear(config_.limiterCeiling);
                for (auto& s : buf) s = MathUtils::Clamp(s, -ceiling, ceiling);
            }
            return buf;
        }

        void UpdateConfig(const FilterConfig& cfg) {
            std::lock_guard<std::mutex> lock(mutex_);
            config_ = cfg;
            Initialize();
        }

        FilterConfig& GetConfig() { return config_; }
        bool IsActive() const { return active_; }
        void SetActive(bool a) { active_ = a; }
    };

}
}
