#include <vector>
#include <cmath>
#include <algorithm>
#include <numeric>
#include <array>
#include <string>
#include <functional>
#include <memory>
#include <atomic>

constexpr float kPI = 3.14159265358979323846f;
constexpr int kFFTSize = 512;
constexpr int kHopSize = 256;
constexpr float kSampleRate = 48000.0f;

struct VoiceProcessorConfig {
    bool noise_suppression{ true };
    bool echo_cancellation{ true };
    bool auto_gain{ true };
    bool high_pass_filter{ true };
    float noise_gate_threshold_db{ -40.0f };
    float compressor_threshold_db{ -18.0f };
    float compressor_ratio{ 4.0f };
    float compressor_attack_ms{ 5.0f };
    float compressor_release_ms{ 80.0f };
    float high_pass_cutoff_hz{ 85.0f };
    float target_rms_db{ -20.0f };
    int channels{ 2 };
    int sample_rate{ 48000 };
};

class ComplexFFT {
    int N_;
    std::vector<float> cos_table_, sin_table_;

public:
    explicit ComplexFFT(int N) : N_(N), cos_table_(N), sin_table_(N) {
        for (int i = 0; i < N; i++) {
            cos_table_[i] = cosf(2.0f * kPI * i / N);
            sin_table_[i] = sinf(2.0f * kPI * i / N);
        }
    }

    void Forward(std::vector<float>& re, std::vector<float>& im) {
        int n = re.size();
        for (int i = 1, j = 0; i < n; i++) {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { std::swap(re[i], re[j]); std::swap(im[i], im[j]); }
        }
        for (int len = 2; len <= n; len <<= 1) {
            float ang = 2.0f * kPI / len;
            float wre = cosf(ang), wim = sinf(ang);
            for (int i = 0; i < n; i += len) {
                float cur_re = 1.0f, cur_im = 0.0f;
                for (int j = 0; j < len / 2; j++) {
                    float ure = re[i + j], uim = im[i + j];
                    float vre = re[i + j + len / 2] * cur_re - im[i + j + len / 2] * cur_im;
                    float vim = re[i + j + len / 2] * cur_im + im[i + j + len / 2] * cur_re;
                    re[i + j] = ure + vre; im[i + j] = uim + vim;
                    re[i + j + len / 2] = ure - vre; im[i + j + len / 2] = uim - vim;
                    float new_re = cur_re * wre - cur_im * wim;
                    cur_im = cur_re * wim + cur_im * wre;
                    cur_re = new_re;
                }
            }
        }
    }

    void Inverse(std::vector<float>& re, std::vector<float>& im) {
        for (auto& v : im) v = -v;
        Forward(re, im);
        for (auto& v : im) v = -v;
        float inv_n = 1.0f / re.size();
        for (auto& v : re) v *= inv_n;
        for (auto& v : im) v *= inv_n;
    }
};

class SpectralNoiseGate {
    std::vector<float> noise_profile_;
    float gate_threshold_;
    bool calibrated_{ false };
    int calibration_frames_{ 0 };
    static constexpr int kCalibFrames = 20;

public:
    explicit SpectralNoiseGate(int fft_bins, float threshold_db)
        : noise_profile_(fft_bins, 0.0f)
        , gate_threshold_(powf(10.0f, threshold_db / 20.0f))
    {}

    void UpdateNoiseProfile(const std::vector<float>& magnitude) {
        if (calibrated_) return;
        for (size_t i = 0; i < magnitude.size() && i < noise_profile_.size(); i++) {
            noise_profile_[i] = noise_profile_[i] * 0.9f + magnitude[i] * 0.1f;
        }
        if (++calibration_frames_ >= kCalibFrames) calibrated_ = true;
    }

    void Apply(std::vector<float>& re, std::vector<float>& im) {
        if (!calibrated_) return;
        for (size_t i = 0; i < re.size(); i++) {
            float mag = sqrtf(re[i] * re[i] + im[i] * im[i]);
            float threshold = noise_profile_[i % noise_profile_.size()] * (1.0f + gate_threshold_);
            if (mag < threshold) {
                re[i] *= 0.01f;
                im[i] *= 0.01f;
            }
        }
    }

    bool IsCalibrated() const { return calibrated_; }
    void ResetCalibration() { calibrated_ = false; calibration_frames_ = 0; }
};

class DynamicCompressor {
    float threshold_;
    float ratio_;
    float attack_coeff_;
    float release_coeff_;
    float envelope_{ 0.0f };
    float makeup_gain_{ 1.0f };

public:
    DynamicCompressor(float threshold_db, float ratio, float attack_ms, float release_ms, float sr) {
        threshold_ = powf(10.0f, threshold_db / 20.0f);
        ratio_ = ratio;
        attack_coeff_ = expf(-1.0f / (attack_ms * 0.001f * sr));
        release_coeff_ = expf(-1.0f / (release_ms * 0.001f * sr));
        makeup_gain_ = powf(10.0f, (-threshold_db * (1.0f - 1.0f / ratio) * 0.5f) / 20.0f);
    }

    float ProcessSample(float sample) {
        float abs_s = fabsf(sample);
        float coeff = abs_s > envelope_ ? attack_coeff_ : release_coeff_;
        envelope_ = abs_s + coeff * (envelope_ - abs_s);

        float gain = 1.0f;
        if (envelope_ > threshold_) {
            float over = envelope_ / threshold_;
            gain = (1.0f + (over - 1.0f) / ratio_) / over;
        }
        return sample * gain * makeup_gain_;
    }

    void ProcessBuffer(std::vector<float>& buf) {
        for (auto& s : buf) s = ProcessSample(s);
    }
};

class HighPassFilter {
    float b0_, b1_, b2_, a1_, a2_;
    float x1_{ 0 }, x2_{ 0 }, y1_{ 0 }, y2_{ 0 };

public:
    HighPassFilter(float cutoff_hz, float sample_rate) {
        float omega = 2.0f * kPI * cutoff_hz / sample_rate;
        float alpha = sinf(omega) / (2.0f * 0.707f);
        float cos_w = cosf(omega);
        float a0 = 1.0f + alpha;
        b0_ = (1.0f + cos_w) / 2.0f / a0;
        b1_ = -(1.0f + cos_w) / a0;
        b2_ = b0_;
        a1_ = -2.0f * cos_w / a0;
        a2_ = (1.0f - alpha) / a0;
    }

    float Process(float x) {
        float y = b0_ * x + b1_ * x1_ + b2_ * x2_ - a1_ * y1_ - a2_ * y2_;
        x2_ = x1_; x1_ = x;
        y2_ = y1_; y1_ = y;
        return y;
    }

    void ProcessBuffer(std::vector<float>& buf) {
        for (auto& s : buf) s = Process(s);
    }
};

class AutoGainController {
    float target_rms_;
    float current_gain_{ 1.0f };
    float smoothing_{ 0.995f };

public:
    explicit AutoGainController(float target_db)
        : target_rms_(powf(10.0f, target_db / 20.0f)) {}

    void ProcessBuffer(std::vector<float>& buf) {
        float sum_sq = 0.0f;
        for (float s : buf) sum_sq += s * s;
        float rms = sqrtf(sum_sq / buf.size());
        if (rms > 1e-6f) {
            float desired = target_rms_ / rms;
            current_gain_ = current_gain_ * smoothing_ + desired * (1.0f - smoothing_);
            current_gain_ = std::clamp(current_gain_, 0.1f, 10.0f);
        }
        for (auto& s : buf) s = std::clamp(s * current_gain_, -1.0f, 1.0f);
    }
};

class VoiceProcessor {
    VoiceProcessorConfig config_;
    std::unique_ptr<SpectralNoiseGate> noise_gate_;
    std::unique_ptr<DynamicCompressor> compressor_;
    std::unique_ptr<HighPassFilter> hpf_;
    std::unique_ptr<AutoGainController> agc_;
    std::unique_ptr<ComplexFFT> fft_;
    std::vector<float> overlap_buf_;
    std::vector<float> window_;

    void BuildHannWindow(int N) {
        window_.resize(N);
        for (int i = 0; i < N; i++) {
            window_[i] = 0.5f * (1.0f - cosf(2.0f * kPI * i / (N - 1)));
        }
    }

public:
    explicit VoiceProcessor(const VoiceProcessorConfig& cfg)
        : config_(cfg)
        , overlap_buf_(kFFTSize, 0.0f)
    {
        fft_ = std::make_unique<ComplexFFT>(kFFTSize);
        BuildHannWindow(kFFTSize);
        noise_gate_ = std::make_unique<SpectralNoiseGate>(kFFTSize / 2 + 1, config_.noise_gate_threshold_db);
        compressor_ = std::make_unique<DynamicCompressor>(
            config_.compressor_threshold_db, config_.compressor_ratio,
            config_.compressor_attack_ms, config_.compressor_release_ms,
            (float)config_.sample_rate);
        hpf_ = std::make_unique<HighPassFilter>(config_.high_pass_cutoff_hz, (float)config_.sample_rate);
        agc_ = std::make_unique<AutoGainController>(config_.target_rms_db);
    }

    std::vector<float> Process(const std::vector<float>& input) {
        std::vector<float> output(input.size(), 0.0f);
        std::vector<float> frame(kFFTSize, 0.0f);

        for (size_t offset = 0; offset + kHopSize <= input.size(); offset += kHopSize) {
            for (int i = 0; i < kFFTSize; i++) {
                int src = (int)offset + i - kHopSize;
                frame[i] = (src >= 0 && src < (int)input.size()) ? input[src] : 0.0f;
                frame[i] *= window_[i];
            }

            std::vector<float> re(frame), im(kFFTSize, 0.0f);
            fft_->Forward(re, im);

            std::vector<float> mag(kFFTSize / 2 + 1);
            for (int i = 0; i <= kFFTSize / 2; i++) {
                mag[i] = sqrtf(re[i] * re[i] + im[i] * im[i]);
            }

            if (config_.noise_suppression) {
                noise_gate_->UpdateNoiseProfile(mag);
                noise_gate_->Apply(re, im);
            }

            fft_->Inverse(re, im);

            for (int i = 0; i < kFFTSize && (int)(offset + i) < (int)output.size(); i++) {
                output[offset + i] += re[i] * window_[i];
            }
        }

        if (config_.high_pass_filter) hpf_->ProcessBuffer(output);
        if (config_.echo_cancellation) compressor_->ProcessBuffer(output);
        if (config_.auto_gain) agc_->ProcessBuffer(output);

        return output;
    }

    void RecalibrateNoise() {
        noise_gate_->ResetCalibration();
    }

    bool IsNoiseProfileReady() const {
        return noise_gate_->IsCalibrated();
    }
};
