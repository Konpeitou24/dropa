#include "Piano.h"

#include <algorithm>
#include <cmath>

namespace dropa {
namespace {

constexpr double kPi = 3.141592653589793;
constexpr float kOut = 0.17f;     // 全体の大きさ
constexpr float kSilent = 2e-5f;  // これより小さい倍音は計算しない
constexpr double kT60 = 6.907755;  // ln(1000)。60dB 下がるまでの時間から減り方を出す
constexpr int kNoDamper = 90;      // これより上の鍵にはダンパーが無い(実物と同じ)

struct Point {
    double pitch, value;
};

// 鍵の高さごとの値を、点の間をなめらかに(対数で)つないで出す
template <std::size_t N>
double curve(const Point (&points)[N], double pitch) {
    if (pitch <= points[0].pitch) return points[0].value;
    for (std::size_t i = 1; i < N; ++i) {
        if (pitch > points[i].pitch) continue;
        const double t = (pitch - points[i - 1].pitch) / (points[i].pitch - points[i - 1].pitch);
        return points[i - 1].value * std::pow(points[i].value / points[i - 1].value, t);
    }
    return points[N - 1].value;
}

// 弦の硬さ(倍音が上へずれる量)
constexpr Point kStiffness[] = {{21, 2.6e-4}, {36, 8e-5}, {48, 1.3e-4}, {60, 4e-4}, {72, 1.1e-3}, {84, 3e-3}, {96, 7e-3}, {108, 1.4e-2}};
// 長く残る音が 60dB 下がるまでの秒数
constexpr Point kSustain[] = {{21, 34.0}, {36, 26.0}, {48, 20.0}, {60, 14.0}, {72, 8.0}, {84, 4.0}, {96, 2.0}, {108, 1.1}};
// ハンマーの音色の境目(Hz)。弱く弾いた時
constexpr Point kFelt[] = {{21, 260.0}, {48, 520.0}, {60, 750.0}, {72, 1150.0}, {96, 2600.0}, {108, 3600.0}};
// ダンパーが音を止めるまでの秒数
constexpr Point kDamp[] = {{21, 0.9}, {48, 0.45}, {60, 0.28}, {89, 0.18}};

}  // namespace

float Piano::noise() {
    seed_ ^= seed_ << 13;
    seed_ ^= seed_ >> 17;
    seed_ ^= seed_ << 5;
    return static_cast<float>(seed_ >> 8) / 8388608.0f - 1.0f;
}

void Piano::prepare(double sampleRate, int) {
    rate_ = sampleRate;
    // 互いに割り切れない長さにして、特定の高さだけが響かないようにする
    constexpr int kAt48k[kLines] = {743, 887, 1039, 1181, 1361, 1523, 1747, 1949};
    for (int k = 0; k < kLines; ++k) {
        length_[k] = (std::min)(kLineSize - 1, static_cast<int>(kAt48k[k] * sampleRate / 48000.0));
        feedback_[k] = static_cast<float>(std::pow(10.0, -3.0 * length_[k] / (0.9 * sampleRate)));
    }
    reset();
}

void Piano::reset() {
    for (Voice& v : voices_) v.active = false;
    for (auto& line : lines_) line.fill(0.0f);
    damped_.fill(0.0f);
    pedal_ = false;
    cursor_ = 0;
    clock_ = 0;
    seed_ = 0x2545F491u;
}

int Piano::sounding() const {
    return static_cast<int>(std::count_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.active; }));
}

void Piano::strike(int pitch, float velocity) {
    // 同じ鍵を打ち直したら、前の音は短く消す(弦は1組しか無い)
    for (Voice& v : voices_) {
        if (v.active && v.pitch == pitch && !v.damping) {
            v.damping = true;
            v.down = false;
        }
    }
    Voice* voice = &voices_[0];
    for (Voice& v : voices_) {
        if (!v.active) {
            voice = &v;
            break;
        }
        // 空きが無ければ、離した音の中で一番古いものから使う
        if ((voice->down && !v.down) || (voice->down == v.down && v.age < voice->age)) voice = &v;
    }
    Voice& v = *voice;
    v.active = v.down = true;
    v.damping = false;
    v.pitch = pitch;
    v.age = ++clock_;
    v.ramp = 0.0f;

    const double key = std::clamp((pitch - 21) / 87.0, -0.5, 1.5);
    // 低い音は少し低く、高い音は少し高く調律する(実物の調律師と同じ)
    const double middle = (pitch - 69) / 39.0;
    const double cents = 12.0 * middle * middle * middle + 4.0 * middle;
    const double base = 440.0 * std::pow(2.0, (pitch - 69) / 12.0 + cents / 1200.0);
    const double stiffness = curve(kStiffness, pitch);
    const double sustain = curve(kSustain, pitch);
    const double hard = std::clamp(static_cast<double>(velocity), 0.02, 1.0);
    const double cutoff = curve(kFelt, pitch) * (0.55 + 4.2 * std::pow(hard, 1.8));  // 強いほど明るい
    const double loud = std::pow(hard, 1.35);
    const double strikeAt = pitch < 72 ? 0.121 : (std::max)(0.075, 0.121 - (pitch - 72) * 0.0015);  // 弦を叩く位置
    const double damp = curve(kDamp, pitch);

    int count = 0;
    double total = 0.0;
    for (int n = 1; n <= kOsc / 2; ++n) {
        const double hz = n * base * std::sqrt(1.0 + stiffness * n * n);
        if (hz > 0.45 * rate_ || hz > 14000.0) break;
        const double felt = 1.0 / (1.0 + std::pow(hz / cutoff, 2.6));
        const double comb = std::abs(std::sin(kPi * n * strikeAt)) * 0.92 + 0.08;
        const double radiate = hz * hz / (hz * hz + 75.0 * 75.0);       // 低すぎる音は響板が鳴らしきれない
        const double board = 1.0 + 0.28 * std::sin(11.0 * std::log(hz)) + 0.16 * std::sin(29.0 * std::log(hz));
        const double amp = loud * felt * comb * radiate * board / std::pow(n, 0.62);
        total += amp * amp;
        // 2本の弦のわずかなずれ。うなりと、二段階の減り方になる
        const double spread = (pitch < 34 ? 0.25 : 0.55) * (1.0 + 0.12 * (n % 5));
        for (int half = 0; half < 2; ++half) {
            const double seconds = half == 0 ? sustain * 0.22 : sustain;
            const double loss = kT60 / seconds + 1.6e-7 * hz * hz;  // 高い倍音ほど早く消える
            const double f = hz * std::pow(2.0, (half == 0 ? -spread : spread) / 1200.0);
            const double turn = 2.0 * kPi * f / rate_;
            const double keep = std::exp(-loss / rate_);
            const int k = count++;
            v.re[k] = 1.0f;
            v.im[k] = 0.0f;
            v.cos[k] = static_cast<float>(keep * std::cos(turn));
            v.sin[k] = static_cast<float>(keep * std::sin(turn));
            v.gain[k] = static_cast<float>(amp * (half == 0 ? 0.74 : 0.26));
            v.damper[k] = static_cast<float>(std::exp(-(kT60 / damp) * (1.0 + hz / 3000.0) / rate_));
        }
    }
    // 倍音の数が違っても、同じ強さならほぼ同じ大きさにする
    const float level = total > 0.0 ? static_cast<float>(loud / std::pow(total, 0.35) / std::pow(loud, 0.30)) : 0.0f;
    for (int k = 0; k < count; ++k) v.gain[k] *= (std::min)(level, 4.0f);
    for (; count % 4 != 0; ++count) v.re[count] = v.im[count] = v.cos[count] = v.sin[count] = v.gain[count] = v.damper[count] = 0.0f;
    v.count = count;

    const float pan = static_cast<float>((key - 0.5) * 0.6);  // 弾く人の位置。低い鍵は左
    v.left = std::sqrt(0.5f * (1.0f - pan));
    v.right = std::sqrt(0.5f * (1.0f + pan));
    v.thump = static_cast<float>(0.10 * std::pow(hard, 1.6) * (0.7 + 0.6 * key));
    v.thumpDecay = static_cast<float>(std::exp(-1.0 / (0.007 * rate_)));
    v.thumpCut = static_cast<float>(1.0 - std::exp(-2.0 * kPi * (350.0 + 2200.0 * key * key + 900.0 * hard) / rate_));
    v.thumpLow = 0.0f;
}

void Piano::release(int pitch) {
    for (Voice& v : voices_) {
        if (!v.active || v.pitch != pitch || !v.down) continue;
        v.down = false;
        if (!pedal_ && pitch < kNoDamper) v.damping = true;
    }
}

void Piano::pedal(bool down) {
    pedal_ = down;
    if (down) return;
    for (Voice& v : voices_) {
        if (v.active && !v.down && v.pitch < kNoDamper) v.damping = true;
    }
}

void Piano::trim(Voice& v) const {
    // 高い倍音ほど先に消えるので、後ろから4個ずつ外す
    while (v.count > 0) {
        float loudest = 0.0f;
        for (int k = v.count - 4; k < v.count; ++k) loudest = (std::max)(loudest, (std::abs(v.re[k]) + std::abs(v.im[k])) * v.gain[k]);
        if (loudest > kSilent) break;
        v.count -= 4;
    }
    if (v.count == 0 && v.thump < kSilent) v.active = false;
}

void Piano::render(float* left, float* right, int frames) noexcept {
    const float rise = static_cast<float>(1.0 / (0.0015 * rate_));
    std::array<float, kOsc> open;  // ダンパーが上がっている間は、減らさない
    open.fill(1.0f);
    for (Voice& v : voices_) {
        if (!v.active) continue;
        const float* fade = v.damping ? v.damper.data() : open.data();
        for (int i = 0; i < frames; ++i) {
            // 4本ずつ並べて書き、コンパイラがまとめて計算できるようにする
            float lanes[4] = {};
            for (int k = 0; k < v.count; k += 4) {
                for (int j = 0; j < 4; ++j) {
                    const float re = v.re[k + j], im = v.im[k + j], c = v.cos[k + j], s = v.sin[k + j];
                    const float nextIm = (re * s + im * c) * fade[k + j];
                    v.re[k + j] = (re * c - im * s) * fade[k + j];
                    v.im[k + j] = nextIm;
                    lanes[j] += nextIm * v.gain[k + j];
                }
            }
            float sample = lanes[0] + lanes[1] + lanes[2] + lanes[3];
            v.ramp = (std::min)(1.0f, v.ramp + rise);
            if (v.thump >= kSilent) {
                v.thumpLow += v.thumpCut * (noise() * v.thump - v.thumpLow);
                sample += v.thumpLow;
                v.thump *= v.thumpDecay;
            }
            sample *= v.ramp * kOut;
            left[i] += sample * v.left;
            right[i] += sample * v.right;
        }
        trim(v);
    }
}

// 響板と胴の響き。8本の遅延を混ぜ合わせて戻す
void Piano::body(float* left, float* right, int frames) noexcept {
    for (int i = 0; i < frames; ++i) {
        float out[kLines];
        float sum = 0.0f;
        for (int k = 0; k < kLines; ++k) {
            const float x = lines_[k][(cursor_ + kLineSize - length_[k]) % kLineSize];
            damped_[k] += 0.45f * (x - damped_[k]);
            out[k] = damped_[k];
            sum += out[k];
        }
        const float in = (left[i] + right[i]) * 0.5f;
        for (int k = 0; k < kLines; ++k) {
            const float mixed = out[k] - sum * (2.0f / kLines);
            const float x = in + mixed * feedback_[k];
            lines_[k][cursor_] = std::abs(x) < 1e-20f ? 0.0f : x;
        }
        cursor_ = (cursor_ + 1) % kLineSize;
        left[i] += 0.11f * (out[0] - out[2] + out[4] - out[6]);
        right[i] += 0.11f * (out[1] - out[3] + out[5] - out[7]);
    }
}

void Piano::process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept {
    int done = 0;
    for (std::size_t e = 0; e <= count; ++e) {
        const int until = e < count ? std::clamp(events[e].offset, done, frames) : frames;
        if (until > done) render(left + done, right + done, until - done);
        done = until;
        if (e == count) break;
        const NoteEvent& event = events[e];
        if (event.pedal) pedal(event.on);
        else if (event.on) strike(event.pitch, event.velocity);
        else release(event.pitch);
    }
    body(left, right, frames);
}

}  // namespace dropa
