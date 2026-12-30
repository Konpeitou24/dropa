#pragma once
#include <vector>

// エレキギターの弦1本を、モードの足し合わせで作る。録音は使わない。
// 弦の減り方は Valette-Cuesta の式、拾う所はピックアップの位置と幅。
namespace dropa {

struct GuitarStringSpec {
    double openHz;      // 開放弦の高さ
    double diameter;    // 弦の外径 m
    double core;        // 芯線の径 m(プレーン弦は外径と同じ)
};

struct GuitarPluck {
    int fret = 0;
    double velocity = 0.8;   // 0〜1
    double position = 0.11;  // 駒からピックまで m
    double width = 0.003;    // ピックが触れる幅 m
};

// 6弦(0)から1弦(5)までの、10-46 の弦。
GuitarStringSpec guitarString(int index);

// out の start から end の手前まで、ピックアップの位置の弦の速さを足す。
// end は同じ弦の次の音が始まる所(そこで前の音は止まる)。
void addGuitarNote(std::vector<float>& out, double sampleRate, const GuitarStringSpec& string,
                   const GuitarPluck& pluck, double pickup, int start, int end);

// ピックアップのコイルとケーブルが作る共振つきのローパス。
void applyPickupCircuit(std::vector<float>& signal, double sampleRate, double hz, double q);

}  // namespace dropa
