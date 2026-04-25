#include <vector>
#include <array>
#include <string>
#include <cmath>
#include <algorithm>
#include <memory>
#include <stdexcept>

constexpr float kPI_EQ = 3.14159265358979323846f;

enum class FilterType {
    LowPass, HighPass, BandPass, Notch,
    Peak, LowShelf, HighShelf, AllPass
};

struct EQBand {
    float frequency_hz;
    float gain_db;
    float q;
    FilterType type;
    bool enabled{ true };
};

struct BiquadCoeffs {
    float b0, b1, b2, a1, a2;
};

class BiquadCalculator {
public:
    static BiquadCoeffs Compute(const EQBand& band, float sample_rate) {
        float omega = 2.0f * kPI_EQ * band.frequency_hz / sample_rate;
        float sin_w = sinf(omega);
        float cos_w = cosf(omega);
        float A = powf(10.0f, band.gain_db / 40.0f);
        float alpha = sin_w / (2.0f * band.q);

        BiquadCoeffs c{};
        float a0 = 1.0f;

        switch (band.type) {
        case FilterType::LowPass:
            c.b0 = (1.0f - cos_w) / 2.0f;
            c.b1 = 1.0f - cos_w;
            c.b2 = (1.0f - cos_w) / 2.0f;
            a0   = 1.0f + alpha;
            c.a1 = -2.0f * cos_w;
            c.a2 = 1.0f - alpha;
            break;
        case FilterType::HighPass:
            c.b0 = (1.0f + cos_w) / 2.0f;
            c.b1 = -(1.0f + cos_w);
            c.b2 = (1.0f + cos_w) / 2.0f;
            a0   = 1.0f + alpha;
            c.a1 = -2.0f * cos_w;
            c.a2 = 1.0f - alpha;
            break;
        case FilterType::BandPass:
            c.b0 = band.q * alpha;
            c.b1 = 0.0f;
            c.b2 = -band.q * alpha;
            a0   = 1.0f + alpha;
            c.a1 = -2.0f * cos_w;
            c.a2 = 1.0f - alpha;
            break;
        case FilterType::Notch:
            c.b0 = 1.0f;
            c.b1 = -2.0f * cos_w;
            c.b2 = 1.0f;
            a0   = 1.0f + alpha;
            c.a1 = -2.0f * cos_w;
            c.a2 = 1.0f - alpha;
            break;
        case FilterType::Peak:
            c.b0 = 1.0f + alpha * A;
            c.b1 = -2.0f * cos_w;
            c.b2 = 1.0f - alpha * A;
            a0   = 1.0f + alpha / A;
            c.a1 = -2.0f * cos_w;
            c.a2 = 1.0f - alpha / A;
            break;
        case FilterType::LowShelf:
            c.b0 = A * ((A + 1.0f) - (A - 1.0f) * cos_w + 2.0f * sqrtf(A) * alpha);
            c.b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cos_w);
            c.b2 = A * ((A + 1.0f) - (A - 1.0f) * cos_w - 2.0f * sqrtf(A) * alpha);
            a0   = (A + 1.0f) + (A - 1.0f) * cos_w + 2.0f * sqrtf(A) * alpha;
            c.a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cos_w);
            c.a2 = (A + 1.0f) + (A - 1.0f) * cos_w - 2.0f * sqrtf(A) * alpha;
            break;
        case FilterType::HighShelf:
            c.b0 = A * ((A + 1.0f) + (A - 1.0f) * cos_w + 2.0f * sqrtf(A) * alpha);
            c.b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cos_w);
            c.b2 = A * ((A + 1.0f) + (A - 1.0f) * cos_w - 2.0f * sqrtf(A) * alpha);
            a0   = (A + 1.0f) - (A - 1.0f) * cos_w + 2.0f * sqrtf(A) * alpha;
            c.a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cos_w);
            c.a2 = (A + 1.0f) - (A - 1.0f) * cos_w - 2.0f * sqrtf(A) * alpha;
            break;
        case FilterType::AllPass:
            c.b0 = 1.0f - alpha;
            c.b1 = -2.0f * cos_w;
            c.b2 = 1.0f + alpha;
            a0   = 1.0f + alpha;
            c.a1 = -2.0f * cos_w;
            c.a2 = 1.0f - alpha;
            break;
        }

        c.b0 /= a0; c.b1 /= a0; c.b2 /= a0;
        c.a1 /= a0; c.a2 /= a0;
        return c;
    }
};

class BiquadFilter {
    BiquadCoeffs coeffs_{};
    float x1_{ 0 }, x2_{ 0 }, y1_{ 0 }, y2_{ 0 };

public:
    void SetCoeffs(const BiquadCoeffs& c) {
        coeffs_ = c;
        x1_ = x2_ = y1_ = y2_ = 0.0f;
    }

    float Process(float x) {
        float y = coeffs_.b0 * x + coeffs_.b1 * x1_ + coeffs_.b2 * x2_
                  - coeffs_.a1 * y1_ - coeffs_.a2 * y2_;
        x2_ = x1_; x1_ = x;
        y2_ = y1_; y1_ = y;
        return y;
    }

    void ProcessBuffer(float* buf, int len) {
        for (int i = 0; i < len; i++) buf[i] = Process(buf[i]);
    }
};

class DeEsser {
    BiquadFilter detect_filter_;
    BiquadFilter cut_filter_;
    float threshold_;
    float ratio_;
    float envelope_{ 0 };
    float attack_coeff_;
    float release_coeff_;

public:
    DeEsser(float freq_hz, float threshold_db, float ratio, float sample_rate) {
        threshold_ = powf(10.0f, threshold_db / 20.0f);
        ratio_ = ratio;
        attack_coeff_ = expf(-1.0f / (0.001f * sample_rate));
        release_coeff_ = expf(-1.0f / (0.05f * sample_rate));

        EQBand detect_band{ freq_hz, 6.0f, 4.0f, FilterType::HighShelf, true };
        EQBand cut_band{ freq_hz, -12.0f, 4.0f, FilterType::HighShelf, true };

        detect_filter_.SetCoeffs(BiquadCalculator::Compute(detect_band, sample_rate));
        cut_filter_.SetCoeffs(BiquadCalculator::Compute(cut_band, sample_rate));
    }

    float Process(float sample) {
        float detected = detect_filter_.Process(sample);
        float abs_d = fabsf(detected);
        float coeff = abs_d > envelope_ ? attack_coeff_ : release_coeff_;
        envelope_ = abs_d + coeff * (envelope_ - abs_d);

        if (envelope_ > threshold_) {
            float gain = (threshold_ + (envelope_ - threshold_) / ratio_) / envelope_;
            return cut_filter_.Process(sample) * gain + sample * (1.0f - gain);
        }
        return sample;
    }
};

class ParametricEQ {
    std::vector<EQBand> bands_;
    std::vector<BiquadFilter> filters_;
    float sample_rate_;
    bool enabled_{ true };

public:
    explicit ParametricEQ(float sample_rate) : sample_rate_(sample_rate) {}

    void SetBands(const std::vector<EQBand>& bands) {
        bands_ = bands;
        filters_.resize(bands.size());
        for (size_t i = 0; i < bands.size(); i++) {
            auto coeffs = BiquadCalculator::Compute(bands[i], sample_rate_);
            filters_[i].SetCoeffs(coeffs);
        }
    }

    void AddBand(const EQBand& band) {
        bands_.push_back(band);
        BiquadFilter f;
        f.SetCoeffs(BiquadCalculator::Compute(band, sample_rate_));
        filters_.push_back(std::move(f));
    }

    void UpdateBand(size_t index, const EQBand& band) {
        if (index >= bands_.size()) throw std::out_of_range("Band index out of range");
        bands_[index] = band;
        filters_[index].SetCoeffs(BiquadCalculator::Compute(band, sample_rate_));
    }

    void SetEnabled(bool enabled) { enabled_ = enabled; }

    float Process(float sample) {
        if (!enabled_) return sample;
        for (size_t i = 0; i < filters_.size(); i++) {
            if (bands_[i].enabled) sample = filters_[i].Process(sample);
        }
        return sample;
    }

    void ProcessBuffer(std::vector<float>& buf) {
        if (!enabled_) return;
        for (auto& s : buf) s = Process(s);
    }

    const std::vector<EQBand>& GetBands() const { return bands_; }

    std::vector<float> ComputeFrequencyResponse(const std::vector<float>& freqs) const {
        std::vector<float> response(freqs.size(), 0.0f);
        for (size_t fi = 0; fi < freqs.size(); fi++) {
            float total_db = 0;
            for (const auto& band : bands_) {
                if (!band.enabled) continue;
                float omega = 2.0f * kPI_EQ * freqs[fi] / sample_rate_;
                float cos_w = cosf(omega);
                float H_db = band.type == FilterType::Peak
                    ? band.gain_db / (1.0f + powf((freqs[fi] - band.frequency_hz) / (band.frequency_hz / (2.0f * band.q)), 2.0f))
                    : 0.0f;
                total_db += H_db;
            }
            response[fi] = total_db;
        }
        return response;
    }
};
