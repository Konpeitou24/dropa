#include "../src/core/GuitarPlay.h"

// ギター: 和音は弦に分けて、下の音から順に鳴る。何度作っても同じ
static void testGuitar() {
    // パワーコードは、6弦か5弦をベースにした低い3本。高い弦は鳴らさない
    assert((dropa::guitarShapes({40, 47}).front() == dropa::Shape{0, 2, 2, -1, -1, -1}));
    assert((dropa::guitarShapes({48, 55}).front() == dropa::Shape{-1, 3, 5, 5, -1, -1}));
    assert((dropa::guitarShapes({43, 48}).front() == dropa::Shape{3, 3, 5, -1, -1, -1}));
    dropa::Project project;
    const int id = project.addInstrumentTrack().id;
    assert(project.setGuitar(id) && !project.setGuitar(id) && project.setGuitarKnob(id, 0, 0.0));
    assert(project.addNotes(id, {{48, 0.0, 1.0}, {52, 0.0, 1.0}, {55, 0.0, 1.0}}));
    assert(dropa::schedule(project).empty());  // コードは押さえ方を決めるだけ
    assert(project.addNotes(id, {{35, 0.0, 1.0}}));
    const auto a = dropa::schedule(project), b = dropa::schedule(project);
    assert(a.size() == 5 && a[0].guitar && a[0].start == 0.0 && a[4].start > a[0].start && a[4].start == b[4].start);
    for (int i = 1; i < 5; ++i) assert(a[i].string > a[i - 1].string && a[i].pitch > a[i - 1].pitch);
    assert(project.setNotes(id, 0.0, 4.0, {{48, 0.0, 1.0}, {52, 0.0, 1.0}, {55, 0.0, 1.0}}));
    // F はいつもの形(133211)から始まり、ネックの上の形も選べる
    const auto shapes = dropa::guitarShapes({41, 45, 48});
    assert(shapes.size() >= 4 && shapes.size() <= 5 && (shapes[0] == dropa::Shape{1, 3, 3, 2, 1, 1}));
    assert((dropa::guitarShapes({48, 52, 55})[0] == dropa::Shape{-1, 3, 2, 0, 1, 0}));
    // 弦の指示は、押さえた形の弦だけが鳴る
    assert(project.addNotes(id, {{26, 0.0, 0.5}, {31, 1.0, 0.5}, {32, 1.0, 0.1}, {23, 1.0, 0.5}}));
    const auto keys = dropa::schedule(project);
    assert(keys.size() == 2 && keys[0].string == 1 && keys[0].pitch == 48 && keys[1].string == 4 && keys[1].pitch == 60);
    assert(keys[0].style == 0 && keys[1].style == (dropa::guitar::Bridged | dropa::guitar::Slid) && keys[1].slide != 0);
    // 下の段の指示は、重なる音を曲げる
    assert(project.setNotes(id, 0.0, 4.0, {{64, 0.0, 1.0}, {16, 0.0, 1.0}, {12, 0.0, 1.0}}) && dropa::schedule(project).front().technique == 6);
    // ストラムは6弦からではなく、押さえた形の弦を鳴らす
    assert(project.setNotes(id, 0.0, 4.0, {{48, 0.0, 2.0}, {52, 0.0, 2.0}, {55, 0.0, 2.0}, {35, 0.0, 1.0}}));
    assert(dropa::schedule(project).size() == 5);
    // つなげて打ったストラムは、次に同じ弦を弾くまで鳴り続ける。休みを空けた所では止まる
    assert(project.setNotes(id, 0.0, 4.0, {{48, 0.0, 4.0}, {52, 0.0, 4.0}, {55, 0.0, 4.0}, {35, 0.0, 0.99}, {35, 1.0, 0.5}, {35, 2.0, 0.5}}));
    const auto row = dropa::schedule(project);
    assert(row.size() == 15);
    for (int i = 0; i < 5; ++i) {
        for (int k = 5; k < 10; ++k) {
            if (row[k].string == row[i].string) assert(row[i].end == row[k].start);
        }
    }
    for (int i = 5; i < 10; ++i) assert(row[i].end < 1.75);
    // 長い音の途中からの揺れと曲げ。120 BPM なら 2 拍目は弾いて 1 秒後
    assert(project.setNotes(id, 0.0, 4.0, {{64, 0.0, 4.0}, {12, 2.0, 1.0}, {17, 2.0, 1.0}}));
    const auto late = dropa::schedule(project).front();
    assert(late.technique == 5 && std::abs(late.timing.vibratoFrom - 1.0f) < 0.05f && std::abs(late.timing.vibratoTo - 1.5f) < 0.05f);
    assert(std::abs(late.timing.bendAt - 1.0f) < 0.05f);
    assert(std::abs(dropa::GuitarString::curve(late.technique, 0.9, late.timing)) < 1e-6);
    assert(std::abs(dropa::GuitarString::curve(late.technique, 2.5, late.timing) - 1.0) < 0.01);
    // 奏法: 全音のチョーキングは上がって終わり、戻しは上がった所から下りる
    assert(project.setNotes(id, 0.0, 4.0, {{64, 0.0, 1.0, 0, 100, 2}}) && dropa::schedule(project).front().technique == 2);
    assert(std::abs(dropa::GuitarString::curve(2, 0.0)) < 0.001 && std::abs(dropa::GuitarString::curve(2, 1.0) - 2.0) < 0.01);
    assert(dropa::GuitarString::curve(3, 0.0) == 2.0 && dropa::GuitarString::curve(3, 1.0) == 0.0);
}
