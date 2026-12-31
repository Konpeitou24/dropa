// ギター: 和音は弦に分けて、下の音から順に鳴る。何度作っても同じ
static void testGuitar() {
    dropa::Project project;
    const int id = project.addInstrumentTrack().id;
    assert(project.setGuitar(id) && !project.setGuitar(id) && project.setGuitarKnob(id, 0, 0.0));
    assert(project.addNotes(id, {{48, 0.0, 1.0}, {52, 0.0, 1.0}, {55, 0.0, 1.0}, {60, 0.0, 1.0}}));
    const auto a = dropa::schedule(project), b = dropa::schedule(project);
    assert(a.size() == 4 && a[0].guitar && a[0].start == 0.0 && a[3].start > a[0].start && a[3].start == b[3].start);
    for (int i = 1; i < 4; ++i) assert(a[i].string > a[i - 1].string && a[i].pitch > a[i - 1].pitch);
    // 奏法: 全音のチョーキングは上がって終わり、戻しは上がった所から下りる
    assert(project.setNotes(id, 0.0, 4.0, {{64, 0.0, 1.0, 0, 100, 2}}) && dropa::schedule(project).front().technique == 2);
    assert(std::abs(dropa::GuitarString::curve(2, 0.0)) < 0.001 && std::abs(dropa::GuitarString::curve(2, 1.0) - 2.0) < 0.01);
    assert(dropa::GuitarString::curve(3, 0.0) == 2.0 && dropa::GuitarString::curve(3, 1.0) == 0.0);
}
