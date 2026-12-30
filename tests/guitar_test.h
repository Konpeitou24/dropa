// ギター: 和音は弦に分けて、下の音から順に鳴る。何度作っても同じ
static void testGuitar() {
    dropa::Project project;
    const int id = project.addInstrumentTrack().id;
    assert(project.setGuitar(id) && !project.setGuitar(id) && project.setGuitarKnob(id, 0, 0.0));
    assert(project.addNotes(id, {{48, 0.0, 1.0}, {52, 0.0, 1.0}, {55, 0.0, 1.0}, {60, 0.0, 1.0}}));
    const auto a = dropa::schedule(project), b = dropa::schedule(project);
    assert(a.size() == 4 && a[0].guitar && a[0].start == 0.0 && a[3].start > a[0].start && a[3].start == b[3].start);
    for (int i = 1; i < 4; ++i) assert(a[i].string > a[i - 1].string && a[i].pitch > a[i - 1].pitch);
}
