#include "Piano.h"
#include "PianoDeep.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <iterator>

namespace dropa {
namespace {

constexpr double kPi = 3.141592653589793;
constexpr float kOut = 0.12f;     // 全体の大きさ
constexpr float kSilent = 2e-5f;  // これより小さい倍音は計算しない
constexpr double kT60 = 6.907755;  // ln(1000)。60dB 下がるまでの時間から減り方を出す
constexpr int kNoDamper = 90;      // これより上の鍵にはダンパーが無い(実物と同じ)
constexpr double kBloomLevel = 0.013;  // 胴の響きの大きさ(録音の、倍音の間の響きに合わせた)
constexpr double kRoomSeconds = 1.8;  // 部屋の響きが消えるまで
constexpr double kHold = 1.09;   // 長く残る弦の長さの倍率(録音の減り方に合わせる)
constexpr double kLong = 0.14;  // 長く残る弦の大きさ
constexpr int kBlockFrames = 256;
constexpr int kOver = 4;  // ハンマーの計算は、出力の4倍の細かさ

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
constexpr Point kRing[] = {{45, 1.0}, {57, 1.2}, {61, 0.95}, {69, 1.4}, {77, 0.58}, {85, 0.69}, {93, 0.86}};  // 音の伸びの直し(C7 の録音に合わせた)
constexpr Point kSustain[] = {{21, 46.0}, {36, 35.0}, {48, 27.0}, {60, 17.5}, {72, 9.0}, {84, 3.4}, {96, 1.8}, {108, 1.0}};
// ハンマーと弦の値(Chaigne と Askenfelt の測定に近い値)
constexpr Point kStringMass[] = {{21, 0.09}, {36, 0.035}, {60, 0.0039}, {96, 0.00047}, {108, 0.00026}};  // kg
constexpr Point kHammerMass[] = {{21, 0.0055}, {36, 0.0049}, {60, 0.0030}, {96, 0.0022}, {108, 0.0020}};  // kg
constexpr Point kHardness[] = {{21, 1.2e8}, {36, 4e8}, {60, 4.5e9}, {96, 1e12}, {108, 3e12}};
// ダンパーが音を止めるまでの秒数
constexpr Point kDamp[] = {{21, 0.9}, {48, 0.45}, {60, 0.28}, {89, 0.18}};

// 平均律からのずれ(セント)。A0 から C8 まで。外側は端の値のまま
double stretch(int pitch) {
    constexpr double kAt[][2] = {{21, -25}, {33, -10}, {45, -4}, {57, -1}, {69, 0}, {81, 2}, {93, 8}, {105, 20}, {108, 26}};
    if (pitch <= kAt[0][0]) return kAt[0][1];
    for (std::size_t i = 1; i < std::size(kAt); ++i) {
        if (pitch <= kAt[i][0]) return kAt[i - 1][1] + (kAt[i][1] - kAt[i - 1][1]) * (pitch - kAt[i - 1][0]) / (kAt[i][0] - kAt[i - 1][0]);
    }
    return kAt[std::size(kAt) - 1][1];
}

// 倍音の大きさの直し(周波数の特性)。62.5Hz から半オクターブごと(dB)。
// Yamaha C7 の録音と強弱2通りで比べて合わせた。強く弾くほど高い方が開く
constexpr double kToneStrong[] = {0.0, -0.8, -1.4, -2.0, -2.2, -2.5, -2.9, -0.8, 3.7, 8.9, 12.0, 14.0, 14.0, 13.0};
constexpr double kToneSoft[] = {0.0, -0.8, -1.5, -2.1, -2.7, -3.2, -3.2, -0.5, 3.6, 8.3, 10.0, 11.0, 9.0, 6.0};

double tone(double hz, double velocity) {
    const double at = std::clamp(std::log2(hz / 62.5) * 2.0, 0.0, 13.0);
    const int i = (std::min)(static_cast<int>(at), 12);
    const double hardness = std::clamp((velocity - 0.45) / 0.55, -0.8, 1.0);
    const double soft = kToneSoft[i] + (kToneSoft[i + 1] - kToneSoft[i]) * (at - i);
    const double strong = kToneStrong[i] + (kToneStrong[i + 1] - kToneStrong[i]) * (at - i);
    return soft + (strong - soft) * hardness;
}

// 強打の時の周波数の直し(dB)。pitch 45 以下が低音、57 以上が中音で、間はなめらかにつなぐ
double forte(double hz, int pitch, double velocity) {
    constexpr double kAt[] = {100, 300, 700, 1500, 3000, 6000};
    constexpr double kLow[] = {2, -2, 0, 0, 5, 5}, kMid[] = {10, 0, -3, -3, -9, 0};
    const double x = std::clamp(hz, kAt[0], kAt[5]);
    int i = 0;
    while (i < 4 && x > kAt[i + 1]) ++i;
    const double t = std::log(x / kAt[i]) / std::log(kAt[i + 1] / kAt[i]);
    const double low = kLow[i] + (kLow[i + 1] - kLow[i]) * t, mid = kMid[i] + (kMid[i + 1] - kMid[i]) * t;
    const double reg = std::clamp((pitch - 45) / 12.0, 0.0, 1.0);
    return std::clamp((velocity - 0.45) / 0.55, 0.0, 1.0) * (low + (mid - low) * reg);
}

}  // namespace

void Piano::prepare(double sampleRate, int) {
    rate_ = sampleRate;
    // 互いに割り切れない長さにして、特定の高さだけが響かないようにする
    constexpr int kAt48k[kLines] = {1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797};
    for (int k = 0; k < kLines; ++k) {
        length_[k] = (std::min)(kLineSize - 1, static_cast<int>(kAt48k[k] * sampleRate / 48000.0));
        feedback_[k] = static_cast<float>(std::pow(10.0, -3.0 * length_[k] / (kRoomSeconds * sampleRate)));
    }
    // 少し離して立てた2本のマイク。反射が届く時間が左右で違うので、広がりが出る
    constexpr double kTap[2][4] = {{1.3, 6.1, 13.7, 23.9}, {2.1, 7.7, 17.3, 29.3}};  // ミリ秒
    for (int side = 0; side < 2; ++side) {
        for (int t = 0; t < 4; ++t) tapAt_[side][t] = (std::min)(kEarly - 1, static_cast<int>(kTap[side][t] * 0.001 * sampleRate));
    }
    // 響板: 低い方から高い方まで、少しずつ不ぞろいに並んだ共鳴
    std::uint32_t seed = 0x2545F491u;
    const auto random = [&seed] {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        return static_cast<double>(seed >> 8) / 16777216.0;
    };
    for (int k = 0; k < kBoard; ++k) {
        const double hz = 48.0 * std::pow(9000.0 / 48.0, (k + random()) / kBoard);
        const double seconds = 0.5 * std::pow(hz / 100.0, -0.45) * (0.6 + 0.8 * random());
        const double keep = std::exp(-kT60 / seconds / rate_);
        const double turn = 2.0 * kPi * hz / rate_;
        boardCos_[k] = static_cast<float>(keep * std::cos(turn));
        boardSin_[k] = static_cast<float>(keep * std::sin(turn));
        boardIn_[k] = static_cast<float>(std::sqrt(1.0 - keep));
        // 低い胴鳴りと中音を厚めに、高い方は控えめに。左右は少しだけ変えて、広がりを出す
        const double tone = std::pow(hz / 300.0, hz < 300.0 ? 0.25 : -0.35);
        const double amount = tone * (random() * 2.0 - 1.0);
        const double spread = tone * (random() * 2.0 - 1.0) * 0.1;  // 大きく変えると、鍵ごとに左右がばらつく
        boardLeft_[k] = static_cast<float>(amount + spread);
        boardRight_[k] = static_cast<float>(amount - spread);
    }
    reset();
}

void Piano::reset() {
    for (Voice& v : voices_) v.active = false;
    for (auto& line : lines_) line.fill(0.0f);
    damped_.fill(0.0f);
    early_.fill(0.0f);
    earlyR_.fill(0.0f);
    earlyCursor_ = 0;
    boardRe_.fill(0.0f);
    boardIm_.fill(0.0f);
    boardReR_.fill(0.0f);
    boardImR_.fill(0.0f);
    knockLow_ = 0.0f;
    pedal_ = false;
    cursor_ = 0;
    clock_ = 0;
}

int Piano::sounding() const {
    return static_cast<int>(std::count_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.active && !v.knockOnly; }));
}

// 弦の音から削る低い方の境目(基音の何倍か)。高い鍵は胴の低い鳴りが C7 より多く残るので、少し高めにする
static double lowCut(int pitch) { return 0.45 - 0.2 * std::clamp((45 - pitch) / 8.0, 0.0, 1.0) + 0.22 * std::clamp((pitch - 81) / 4.0, 0.0, 1.0); }

Piano::Voice& Piano::allocate(int pitch) {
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
    v.damping = v.deep = v.knockOnly = false;
    v.pitch = pitch;
    v.age = ++clock_;
    return v;
}

void Piano::strike(int pitch, float velocity) {
    // 同じ鍵を打ち直したら、前の音は短く消す(弦は1組しか無い)
    for (Voice& v : voices_) {
        if (v.active && v.pitch == pitch && !v.damping) {
            v.damping = true;
            v.down = false;
        }
    }
    Voice& v = allocate(pitch);

    // 低い音は少し低く、高い音は少し高く合わせる(調律の標準的な曲線)
    const double base = 440.0 * std::pow(2.0, (pitch - 69) / 12.0 + stretch(pitch) / 1200.0);
    const double stiffness = curve(kStiffness, pitch);
    const double strikeAt = pitch < 72 ? 0.134 : (std::max)(0.085, 0.134 - (pitch - 72) * 0.0015);  // 弦を叩く位置

    int partials = 0;
    double hz[kPartials], shape[kPartials];
    for (int n = 1; n <= (pitch < 46 ? kPartials : 56); ++n) {  // 低い弦は、本数を増やさないと高い倍音が出ない
        const double f = n * base * std::sqrt((1.0 + stiffness * n * n) / (1.0 + stiffness));
        if (f > 0.45 * rate_ || f > 15000.0) break;
        hz[partials] = f;
        shape[partials++] = std::sin(kPi * n * strikeAt);
    }

    // ハンマーが弦に当たって跳ね返るまでを計算する
    const double hard = std::clamp(static_cast<double>(velocity), 0.02, 1.0);
    const double stringMass = curve(kStringMass, pitch), hammerMass = curve(kHammerMass, pitch) * 0.43;
    const double stiff = curve(kHardness, pitch) * 0.41;
    const double power = std::clamp(2.33 + (pitch - 36) * 0.012, 2.1, 3.0);
    const double dt = 1.0 / (rate_ * kOver);
    double re[kPartials] = {}, im[kPartials] = {}, turnCos[kPartials], turnSin[kPartials], omega[kPartials];
    for (int n = 0; n < partials; ++n) {
        omega[n] = 2.0 * kPi * hz[n];
        turnCos[n] = std::cos(omega[n] * dt);
        turnSin[n] = std::sin(omega[n] * dt);
    }
    double position = 0.0, speed = 0.3 + 4.7 * std::pow(hard, 1.25);  // m/s
    bool gone = false;
    // 羊毛フェルトは、押し込む時は固く、戻る時はやわらかい(Stulov のヒステリシス)
    const double number = std::clamp(pitch - 20, 1, 88);
    const double memory = (248.0 + 1.83 * number - 0.055 * number * number) * 1e-6;  // 秒
    double before = 0.0;
    v.forceAt = v.forceLength = 0;
    while (v.forceLength < kForce && !gone) {
        double sum = 0.0;
        for (int step = 0; step < kOver; ++step) {
            double string = 0.0;
            for (int n = 0; n < partials; ++n) string += shape[n] * im[n] / omega[n];
            const double pressed = position - string;
            const double squeeze = pressed > 0.0 ? std::pow(pressed, power) : 0.0;
            const double force = squeeze > 0.0 ? (std::max)(0.0, stiff * (squeeze + memory * (squeeze - before) / dt)) : 0.0;
            before = squeeze;
            speed -= dt * force / hammerMass;
            position += dt * speed;
            for (int n = 0; n < partials; ++n) {
                const double r = re[n] + dt * force * 2.0 / stringMass * shape[n];
                re[n] = r * turnCos[n] - im[n] * turnSin[n];
                im[n] = r * turnSin[n] + im[n] * turnCos[n];
            }
            sum += force;
            if (speed < 0.0 && pressed <= 0.0) gone = true;
        }
        v.force[v.forceLength++] = static_cast<float>(sum / kOver);
    }

    // 倍音ごとの響板への伝わり方と、全体の大きさ
    double amp[kPartials], heard[kPartials] = {}, total = 0.0, peak = 1e-9;
    for (int i = 0; i < v.forceLength; ++i) peak = (std::max)(peak, static_cast<double>(v.force[i]));
    for (int n = 0; n < partials; ++n) {
        const double bridge = (n + 1) * base / hz[n];
        const double radiate = hz[n] * hz[n] / (hz[n] * hz[n] + 93.0 * 93.0);  // 低すぎる音は響板が鳴らしきれない
        // 高い倍音の出方は、録音(Yamaha C5)と倍音ごとの大きさを比べて合わせた
        const double edge = 17700.0 * std::pow(base / 261.6, 0.64);
        amp[n] = bridge * radiate * std::pow(1.0 + hz[n] / 900.0, 0.55) / (1.0 + std::pow(hz[n] / edge, 0.72));
        amp[n] *= std::pow(10.0, tone(hz[n], velocity) / 20.0);
        // 弦らしさ(2番から上の倍音)は、強く弾くと出て、弱いと引っ込む(量は C7 の録音を基準に、少し強調)
        if (n > 0) {
            constexpr double kAt[][3] = {{33, 0, 0}, {45, -3, 0}, {57, -1, 4}, {61, -3, 3.5}, {69, -6, 2}, {77, -7, 1}};  // 鍵, 弱, 強(dB)
            std::size_t i = 1;
            while (i + 1 < std::size(kAt) && pitch > kAt[i][0]) ++i;
            const double t = std::clamp((pitch - kAt[i - 1][0]) / (kAt[i][0] - kAt[i - 1][0]), 0.0, 1.0);
            const double soft = kAt[i - 1][1] + (kAt[i][1] - kAt[i - 1][1]) * t, strong = kAt[i - 1][2] + (kAt[i][2] - kAt[i - 1][2]) * t;
            const double hardness = std::clamp((velocity - 0.45) / 0.55, 0.0, 1.0);
            amp[n] *= std::pow(10.0, (soft + (strong - soft) * hardness) / 20.0);
        }
        // 強く弾いた時の直し。低音は高い倍音を足し、中音は弦らしさを抑える(C7 の録音に合わせた)
        amp[n] *= std::pow(10.0, forte(hz[n], pitch, velocity) / 20.0);
        // 低音は 1kHz より上の倍音が C7 より多く、ざらついて聞こえるので削る。弱く弾くほど多めに
        const double low = std::clamp((52 - pitch) / 7.0, 0.0, 1.0) * std::clamp((pitch - 29) / 8.0, 0.0, 1.0), above = std::clamp(std::log2(hz[n] / 700.0) / 1.8, 0.0, 1.0);
        amp[n] *= std::pow(10.0, -low * above * (1.0 - 0.35 * std::clamp(std::log2(hz[n] / 1800.0), 0.0, 1.0)) * (11.0 - 4.0 * std::clamp((velocity - 0.45) / 0.55, 0.0, 1.0)) / 20.0);
        // 低めの鍵は 200〜1000Hz の倍音が基音に迫ると、弦をはじいたような(ギターの)音になる。C7 は基音がずっと強い
        if (n > 0) amp[n] *= std::pow(10.0, -7.0 * std::clamp((56 - pitch) / 11.0, 0.0, 1.0) * std::clamp((hz[n] - 130.0) / 90.0, 0.0, 1.0) * std::clamp((1500.0 - hz[n]) / 500.0, 0.0, 1.0) / 20.0);
        // 実際に鳴らす時と同じ刻みで、この力がその倍音をどれだけ揺らすかを測る
        const double c = std::cos(omega[n] / rate_), d = std::sin(omega[n] / rate_);
        double x = 0.0, y = 0.0, most = 0.0;
        for (int i = 0; i < v.forceLength; ++i) {
            const double r = x + v.force[i] * 2.0 / stringMass * shape[n] / rate_;
            x = r * c - y * d;
            y = r * d + y * c;
            most = (std::max)(most, std::hypot(x, y));
        }
        // 高い鍵は、触れている間の揺れの方が大きいことがある。その分も大きさに数える
        heard[n] = amp[n] * (std::max)(std::hypot(x, y), 0.6 * most);
        total += heard[n] * heard[n];
    }
    const double loud = std::pow(hard, 1.25);
    const double treble = std::pow(2.0, std::clamp(pitch - 60, 0, 48) / 36.0);  // 高い鍵は小さく聞こえるので足す
    const double level = total > 0.0 ? 0.62 * loud * treble / std::sqrt(total) : 0.0;

    // 弦の本数は実物と同じで、低い方から1本・2本・3本。少しずつ高さがずれていて、うねりになる
    // 録音に合わせて、高い鍵ほど長く残す。先に消える分は速く消す
    const double sustain = curve(kSustain, pitch) * 1.33 * curve(kRing, pitch) * std::pow(2.0, std::clamp(pitch - 60, -24, 36) / 12.0 * 0.48);
    const double prompt = 0.6 * std::pow(2.0, std::clamp(pitch - 60, -24, 36) / 12.0 * -0.14);
    const double damp = curve(kDamp, pitch);
    const int strings = pitch < 34 ? 1 : pitch < 46 ? 2 : 3;
    // {セント, 大きさ, 長さ}。1本の所は、縦と横の揺れのわずかな違いを2つ分で表す
    constexpr double kUnison[3][kStrings][3] = {
        {{0.0, 0.72, 0.6}, {0.35, 0.28, 1.2}, {0.0, 0.0, 1.0}},
        {{-0.6, 0.52, 0.55}, {0.5, 0.48, 1.0}, {0.0, 0.0, 1.0}},
        {{-0.8, 0.35, 0.6}, {0.7, 0.34, 0.75}, {0.05, 0.31, 1.2}},
    };
    const auto& unison = kUnison[strings - 1];
    int count = 0;
    // 上の倍音の引き方。低・中音は弦らしさが残り、高くなるほど早く引く(C7 の録音に合わせた)
    const double fade = (0.084 + 0.59 * std::clamp((pitch - 61) / 8.0, 0.0, 1.0)) * (1.25 - 0.3 * std::clamp((velocity - 0.45) / 0.55, 0.0, 1.0));
    for (int n = 0; n < partials; ++n) {
        for (int string = 0; string < kStrings; ++string) {
            const double loss = (1.0 + fade * n) * kT60 / (sustain * unison[string][2] * (string == strings - 1 ? kHold : prompt)) + (string == strings - 1 ? 0.9e-7 : 0.36e-7) * (pitch < 46 ? 0.46 : 1.6) * hz[n] * hz[n];  // 高い倍音ほど早く消える
            // 低い鍵は倍音ごとにずれ方をばらつかせて、ゆっくりした揺らぎを出す
            const double sway = n > 0 ? 3.0 * std::clamp((52 - pitch) / 12.0, 0.0, 1.0) * std::fmod(n * 0.618, 1.0) : 0.0;
            const double f = hz[n] * std::pow(2.0, unison[string][0] * (1.0 + 0.09 * (n % 4) + sway) / 1200.0);
            const double turn = 2.0 * kPi * f / rate_;
            const double keep = std::exp(-loss / rate_);
            const int k = count++;
            v.re[k] = v.im[k] = 0.0f;
            v.cos[k] = static_cast<float>(keep * std::cos(turn));
            v.sin[k] = static_cast<float>(keep * std::sin(turn));
            v.push[k] = static_cast<float>(2.0 / stringMass * shape[n] / rate_);
            v.gain[k] = static_cast<float>(amp[n] * level * unison[string][1] * (string == strings - 1 ? kLong : 1.0) * (n > 0 ? 1.0 - std::clamp((pitch - 68) / 4.0, 0.0, 1.0) : 1.0));
            v.damper[k] = static_cast<float>(std::exp(-(kT60 / damp) * (1.0 + hz[n] / 3000.0) / rate_));
        }
    }
    // 高い鍵の倍音。ハンマーの計算だと抜け落ちるので、C7 の録音で測った大きさ(基音との差 dB)で直に作る
    const double top = std::clamp((pitch - 68) / 4.0, 0.0, 1.0);
    for (int n = 1; top > 0.0 && n <= 6 && n < partials; ++n) {
        constexpr double kStrong[3][6] = {{-13, -16, -18, -21, -28, -45}, {-17, -30, -37, -45, -48, -60}, {-21, -45, -54, -58, -60, -60}};
        constexpr double kSoft[3][6] = {{-19, -24, -28, -35, -38, -50}, {-28, -40, -48, -54, -58, -60}, {-30, -50, -56, -60, -60, -60}};
        const double at = std::clamp((pitch - 77) / 8.0, 0.0, 2.0), hardness = std::clamp((velocity - 0.45) / 0.55, 0.0, 1.0);
        const int i = (std::min)(static_cast<int>(at), 1);
        const double soft = kSoft[i][n - 1] + (kSoft[i + 1][n - 1] - kSoft[i][n - 1]) * (at - i);
        const double strong = kStrong[i][n - 1] + (kStrong[i + 1][n - 1] - kStrong[i][n - 1]) * (at - i);
        const double colour = std::clamp(boardGain(hz[0]) / boardGain(hz[n]), 0.1, 10.0);  // 響板で削られる分・持ち上がる分を先に戻す
        const double a5 = n == 1 ? 4.0 * std::clamp(1.0 - std::abs(pitch - 81) / 4.0, 0.0, 1.0) : 0.0;  // A5 あたりの2番目は C7 で強い
        const double size = top * colour * std::pow(10.0, (soft + (strong - soft) * hardness + a5) / 20.0) * heard[0] * level;
        for (int string = 0; string < strings; ++string) {  // 減り方は基音と同じ
            const bool last = string == strings - 1;
            const double loss = kT60 / (sustain * unison[string][2] * (last ? kHold : prompt)) + (last ? 0.9e-7 : 0.36e-7) * hz[n] * hz[n];
            const double turn = 2.0 * kPi * hz[n] * std::pow(2.0, unison[string][0] / 1200.0) / rate_, keep = std::exp(-loss / rate_);
            const int k = count++;
            v.re[k] = 1.0f;
            v.im[k] = 0.0f;
            v.cos[k] = static_cast<float>(keep * std::cos(turn));
            v.sin[k] = static_cast<float>(keep * std::sin(turn));
            v.push[k] = 0.0f;
            v.gain[k] = static_cast<float>(size * unison[string][1] * (last ? kLong : 1.0));
            v.damper[k] = static_cast<float>(std::exp(-(kT60 / damp) * (1.0 + hz[n] / 3000.0) / rate_));
        }
    }
    // 高い鍵は弦の音だけだと細い。C7 にある、基音より下の胴の「コツ」という鳴りを足す(高域通過と響板で削られる分は先に戻す)
    for (double f : {75.0, 115.0, 165.0, 235.0, 320.0}) {
        if (top <= 0.0) break;
        const double fc = lowCut(pitch) * base, lost = (f * f + fc * fc) / (f * f);
        const double colour = std::clamp(boardGain(hz[0]) / boardGain(f), 0.1, 10.0);
        const double keep = std::exp(-kT60 / 0.3 / rate_), turn = 2.0 * kPi * f / rate_;
        const int k = count++;
        v.re[k] = 1.0f;
        v.im[k] = 0.0f;
        v.cos[k] = static_cast<float>(keep * std::cos(turn));
        v.sin[k] = static_cast<float>(keep * std::sin(turn));
        v.push[k] = 0.0f;
        v.gain[k] = static_cast<float>(top * (0.025 - 0.018 * std::clamp((pitch - 79) / 6.0, 0.0, 1.0)) * colour * lost * heard[0] * level);
        v.damper[k] = static_cast<float>(std::exp(-(kT60 / damp) / rate_));
    }
    // 幽霊倍音: 弦の張りが揺れるせいで、2つの倍音を足した高さも鳴る。低中音を強く弾くほど目立つ
    const int phantoms = pitch < 66 ? (std::min)(kPhantoms, partials - 1) : 0;
    for (int i = 0; i < phantoms; ++i) {
        const int m = i / 2, n = m + 1 + i % 2;  // となり同士と、1つ飛び
        if (n >= partials) continue;
        const double f = hz[m] + hz[n];
        if (f > 0.45 * rate_ || f > 15000.0) continue;
        const double loss = 2.0 * kT60 / 2.5 + 2.2e-7 * (hz[m] * hz[m] + hz[n] * hz[n]);
        const double keep = std::exp(-loss / rate_), turn = 2.0 * kPi * f / rate_;
        const int k = count++;
        v.re[k] = 1.0f;
        v.im[k] = 0.0f;
        v.cos[k] = static_cast<float>(keep * std::cos(turn));
        v.sin[k] = static_cast<float>(keep * std::sin(turn));
        v.push[k] = 0.0f;
        v.gain[k] = static_cast<float>(0.21 * loud * level * std::sqrt(heard[m] * heard[n]));
        v.damper[k] = static_cast<float>(std::exp(-(kT60 / damp) * (1.0 + f / 3000.0) / rate_));
    }
    // 胴の響き: 叩いた直後は聞こえず、伸ばすうちにふくらんで、やがて消える。
    // 胴の高さは鍵に関係なく決まっていて、弾いた音の倍音に近い所ほどよく鳴る
    double weight[kBloom], tone[kBloom], sumWeight = 1e-12;
    for (int i = 0; i < kBloom; ++i) {
        tone[i] = 85.0 * std::pow(1100.0 / 85.0, (i + 0.5 + 0.4 * std::sin(i * 12.9)) / kBloom);
        double near = 0.12;
        for (int n = 0; n < (std::min)(partials, 6); ++n) {
            const double gap = (tone[i] - hz[n]) / (0.12 * tone[i]);
            near += 1.0 / ((1.0 + gap * gap) * (n + 1));
        }
        weight[i] = near * std::pow(tone[i] / 300.0, tone[i] < 300.0 ? 0.3 : -0.5);
        sumWeight += weight[i] * weight[i];
    }
    // 胴の響きは低い音のもの。高い音で鳴らし続けると、弦をはじいたような音になる
    const double body = std::clamp(1.0 - (pitch - 45) * 0.7 / 12.0, 0.08, 1.0);
    const double bloom = body * 0.6 * kBloomLevel * 0.62 * loud * treble / std::sqrt(sumWeight);
    const double rest = (std::min)(sustain * 2.0, 40.0);
    for (int i = 0; i < kBloom; ++i) {
        for (int part = 0; part < 2; ++part) {  // 同じ高さの「長い」から「短い」を引くと、ふくらむ形になる
            const double seconds = part == 0 ? rest * std::pow(tone[i] / 200.0, -0.25) : 0.4;  // 短い方が早く消えるほど、叩いた音から胴の響きへすぐつながる
            const double keep = std::exp(-kT60 / seconds / rate_), turn = 2.0 * kPi * tone[i] / rate_;
            const int k = count++;
            v.re[k] = 1.0f;
            v.im[k] = 0.0f;
            v.cos[k] = static_cast<float>(keep * std::cos(turn));
            v.sin[k] = static_cast<float>(keep * std::sin(turn));
            v.push[k] = 0.0f;
            v.gain[k] = static_cast<float>((part == 0 ? bloom : -bloom) * weight[i]);
            v.damper[k] = static_cast<float>(std::exp(-(kT60 / (damp * 1.6)) / rate_));  // 胴は弦より少し後に残る
        }
    }
    for (; count % 4 != 0; ++count) v.re[count] = v.im[count] = v.cos[count] = v.sin[count] = v.push[count] = v.gain[count] = v.damper[count] = 0.0f;
    v.count = count;

    const float pan = static_cast<float>(std::clamp((pitch - 63) / 30.0, -0.45, 0.4));  // 弾く人の位置。低い鍵は左(量は C7 の録音に合わせた)
    v.left = std::sqrt(0.5f * (1.0f - pan));
    v.right = std::sqrt(0.5f * (1.0f + pan));
    v.cut = static_cast<float>(1.0 - std::exp(-2.0 * kPi * (std::min)(lowCut(pitch) * base, 0.2 * rate_) / rate_));
    v.low1 = v.low2 = 0.0f;
    v.knock = static_cast<float>(0.03 * loud / peak);  // 叩いた力そのものが響板を鳴らす(打音)
    // 低音は、ここで作った弦の音を引っ込めて(打音だけ残す)、測定値の声に入れ替える
    const float mix = static_cast<float>(std::clamp((45 - pitch) / 4.0, 0.0, 1.0));
    if (mix <= 0.0f || !kDeepReady) return;  // 測定値が無ければ、計算の音のまま
    for (int k = 0; k < v.count; ++k) v.gain[k] *= 1.0f - mix;
    if (mix >= 1.0f) v.count = 0, v.knockOnly = true;
    strikeDeep(pitch, velocity, mix, curve(kDamp, pitch));
}

// その高さの音が、響板を通ると何倍になるか(左右の平均)
double Piano::boardGain(double hz) const {
    const std::complex<double> delay = std::polar(1.0, -2.0 * kPi * hz / rate_), half(0.0, 0.5);
    std::complex<double> left = 0.18, right = 0.18;
    for (int k = 0; k < kBoard; ++k) {
        const std::complex<double> turn(boardCos_[k], boardSin_[k]), back = std::conj(turn);
        const std::complex<double> h = -half * (turn / (1.0 - turn * delay) - back / (1.0 - back * delay)) * static_cast<double>(boardIn_[k]);
        left += 0.47 * boardLeft_[k] * h;
        right += 0.47 * boardRight_[k] * h;
    }
    return 0.5 * (std::abs(left) + std::abs(right)) + 1e-9;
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
    if (v.forceAt < v.forceLength) return;  // まだ叩いている途中
    while (v.count > 0) {
        float loudest = 0.0f;
        for (int k = v.count - 4; k < v.count; ++k) loudest = (std::max)(loudest, (std::abs(v.re[k]) + std::abs(v.im[k])) * (std::max)(v.gain[k], v.deep ? std::abs(v.gainRight[k]) + std::abs(v.gainQuad[k]) : 0.0f));
        if (loudest > kSilent) break;
        v.count -= 4;
    }
    if (v.count == 0) v.active = false;
}

void Piano::render(float* left, float* right, float* knock, float* dryLeft, float* dryRight, int frames) noexcept {
    std::array<float, kOsc> open;  // ダンパーが上がっている間は、減らさない
    open.fill(1.0f);
    for (Voice& v : voices_) {
        if (!v.active) continue;
        const float* fade = v.damping ? v.damper.data() : open.data();
        if (v.deep) {  // 測定値の声は、そのまま出口へ
            const float rise = static_cast<float>(std::exp(-1.0 / (0.004 * rate_)));
            const float hissKeep = static_cast<float>(std::exp(-1.0 / (0.045 * rate_)));
            for (int i = 0; i < frames; ++i) {
                float lanes[4] = {}, others[4] = {};
                for (int k = 0; k < v.count; k += 4) {
                    for (int j = 0; j < 4; ++j) {
                        const float re = v.re[k + j], im = v.im[k + j], c = v.cos[k + j], s = v.sin[k + j];
                        const float nextIm = (re * s + im * c) * fade[k + j];
                        v.re[k + j] = (re * c - im * s) * fade[k + j];
                        v.im[k + j] = nextIm;
                        lanes[j] += nextIm * v.gain[k + j];
                        others[j] += nextIm * v.gainRight[k + j] + v.re[k + j] * v.gainQuad[k + j];
                    }
                }
                const float open = 1.0f - v.rise;
                float noise[2] = {};
                if (v.hiss > 1e-5f) {  // 左右で別々の雑音。1500〜6000Hz くらいに絞る
                    for (int side = 0; side < 2; ++side) {
                        v.seed = v.seed * 1664525u + 1013904223u;
                        const float white = static_cast<float>(static_cast<std::int32_t>(v.seed)) / 2147483648.0f;
                        v.noiseLow[side] += 0.55f * (white - v.noiseLow[side]);
                        v.noiseHigh[side] += 0.18f * (v.noiseLow[side] - v.noiseHigh[side]);
                        noise[side] = (v.noiseLow[side] - v.noiseHigh[side]) * v.hiss;
                    }
                    v.hiss *= hissKeep;
                }
                v.rise *= rise;
                dryLeft[i] += (lanes[0] + lanes[1] + lanes[2] + lanes[3]) * v.left * open + noise[0] * open;
                dryRight[i] += (others[0] + others[1] + others[2] + others[3]) * v.right * open + noise[1] * open;
            }
            trim(v);
            continue;
        }
        for (int i = 0; i < frames; ++i) {
            float force = 0.0f;
            if (v.forceAt < v.forceLength) {
                force = v.force[v.forceAt++];
                knock[i] += force * v.knock;
            }
            // 4本ずつ並べて書き、コンパイラがまとめて計算できるようにする
            float lanes[4] = {};
            for (int k = 0; k < v.count; k += 4) {
                for (int j = 0; j < 4; ++j) {
                    const float re = v.re[k + j] + force * v.push[k + j], im = v.im[k + j];
                    const float c = v.cos[k + j], s = v.sin[k + j];
                    const float nextIm = (re * s + im * c) * fade[k + j];
                    v.re[k + j] = (re * c - im * s) * fade[k + j];
                    v.im[k + j] = nextIm;
                    lanes[j] += nextIm * v.gain[k + j];
                }
            }
            float sample = (lanes[0] + lanes[1] + lanes[2] + lanes[3]) * kOut;
            v.low1 += v.cut * (sample - v.low1);
            sample -= v.low1;
            v.low2 += v.cut * (sample - v.low2);
            sample -= v.low2;
            left[i] += sample * v.left;
            right[i] += sample * v.right;
        }
        trim(v);
    }
}

// 弦の振動と打音を響板に通す。ピアノらしい胴の鳴りはここで付く
void Piano::board(float* left, float* right, const float* knock, int frames) noexcept {
    const float low = static_cast<float>(1.0 - std::exp(-2.0 * kPi * 350.0 / rate_));
    for (int i = 0; i < frames; ++i) {
        knockLow_ += low * (knock[i] - knockLow_);  // 打音の低すぎる「ドン」は削る
        const float hit = (knock[i] - knockLow_) * kOut * 0.5f;
        const float inLeft = left[i] + hit, inRight = right[i] + hit;  // 左右を混ぜない(混ぜると鍵の位置が消える)
        float lanesLeft[4] = {}, lanesRight[4] = {};
        for (int k = 0; k < kBoard; k += 4) {
            for (int j = 0; j < 4; ++j) {
                const float c = boardCos_[k + j], s = boardSin_[k + j];
                const float re = boardRe_[k + j] + inLeft * boardIn_[k + j], im = boardIm_[k + j];
                const float nextRe = re * c - im * s, nextIm = re * s + im * c;
                boardRe_[k + j] = std::abs(nextRe) < 1e-18f ? 0.0f : nextRe;
                boardIm_[k + j] = std::abs(nextIm) < 1e-18f ? 0.0f : nextIm;
                lanesLeft[j] += nextIm * boardLeft_[k + j];
                const float reR = boardReR_[k + j] + inRight * boardIn_[k + j], imR = boardImR_[k + j];
                const float nextReR = reR * c - imR * s, nextImR = reR * s + imR * c;
                boardReR_[k + j] = std::abs(nextReR) < 1e-18f ? 0.0f : nextReR;
                boardImR_[k + j] = std::abs(nextImR) < 1e-18f ? 0.0f : nextImR;
                lanesRight[j] += nextImR * boardRight_[k + j];
            }
        }
        left[i] = left[i] * 0.18f + 0.47f * (lanesLeft[0] + lanesLeft[1] + lanesLeft[2] + lanesLeft[3]);
        right[i] = right[i] * 0.18f + 0.47f * (lanesRight[0] + lanesRight[1] + lanesRight[2] + lanesRight[3]);
    }
}

void Piano::process(const NoteEvent* events, std::size_t count, float* left, float* right, int frames) noexcept {
    std::array<float, kBlockFrames> wetLeft{}, wetRight{}, knock{}, dryLeft{}, dryRight{};
    std::size_t e = 0;
    for (int start = 0; start < frames; start += kBlockFrames) {
        const int length = (std::min)(kBlockFrames, frames - start);
        wetLeft.fill(0.0f);
        wetRight.fill(0.0f);
        knock.fill(0.0f);
        dryLeft.fill(0.0f);
        dryRight.fill(0.0f);
        int done = 0;
        while (done < length) {
            int until = length;
            if (e < count && events[e].offset < start + length) until = std::clamp(events[e].offset - start, done, length);
            if (until > done) render(wetLeft.data() + done, wetRight.data() + done, knock.data() + done, dryLeft.data() + done, dryRight.data() + done, until - done);
            done = until;
            if (done < length) {
                const NoteEvent& event = events[e++];
                if (event.pedal) pedal(event.on);
                else if (event.on) strike(event.pitch, event.velocity);
                else release(event.pitch);
            }
        }
        board(wetLeft.data(), wetRight.data(), knock.data(), length);
        room(wetLeft.data(), wetRight.data(), length);
        for (int i = 0; i < length; ++i) {
            left[start + i] += wetLeft[i] + dryLeft[i];
            right[start + i] += wetRight[i] + dryRight[i];
        }
    }
}

}  // namespace dropa
