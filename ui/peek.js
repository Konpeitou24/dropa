"use strict";

// 他のトラックを、ピアノロールの後ろに薄く重ねる(和音をなぞって打てる)。どれを重ねるかは曲ごとに覚える
const peeked = () => new Set(load("peek", {})[project?.path] ?? []);
const peekTracks = () => {
  const ids = peeked();
  return project.tracks.filter((track) => ids.has(track.id) && track.id !== focus?.track);
};

function togglePeek(id) {
  const ids = peeked();
  if (!ids.delete(id)) ids.add(id);
  store("peek", { ...load("peek", {}), [project.path]: [...ids] });
  showPeekButtons();
  renderPeek();
  renderNotes();
}

function showPeekButtons() {
  const ids = peeked();
  for (const item of $("tracks").children) {
    item.querySelector(".peek")?.setAttribute("aria-pressed", String(ids.has(Number(item.dataset.id))));
  }
}

function renderPeek() {
  if (!rollOpen() || !focus) return;
  const nodes = peekTracks().flatMap((track) => {
    const hue = project.tracks.indexOf(track) * 67 % 360;  // トラックごとに色を変える
    return track.notes.filter((n) => n[1] < focus.to && n[1] + n[2] > focus.from).map(([p, s, l]) => {
      const node = element("i", "shade");
      const start = Math.max(0, s - focus.from);
      placeNote(node, [p, start, s + l - focus.from - start]);
      node.style.setProperty("--hue", hue);
      return node;
    });
  });
  $("peek-notes").replaceChildren(...nodes);
}
