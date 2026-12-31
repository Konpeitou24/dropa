"use strict";

// 他のトラックを、ピアノロールの後ろに薄く重ねる(和音をなぞって打てる)。どれを重ねるかは曲ごとに覚える
// 曲の中に持つ。前の版はパスごとに画面側で覚えていたので、曲にまだ無ければそちらを使う
const peeked = () => new Set(project?.peek ?? load("peek", {})[project?.path] ?? []);
function savePeek(ids) {
  project.peek = ids;
  send({ type: "setPeek", ids });
}
const peekTracks = () => {
  const ids = peeked();
  // ドラムの音の高さは和音ではないので、重ねない(ドラムの画面にも重ねない)
  if (rollTrack()?.drum) return [];
  return project.tracks.filter((track) => ids.has(track.id) && track.id !== focus?.track && !track.drum);
};

// ピアノロールを閉じている時は、描き直すものがない
function refreshRoll() {
  if (!rollOpen() || !focus) return;
  renderPeek();
  renderNotes();
}

function togglePeek(id) {
  const ids = peeked();
  if (!ids.delete(id)) ids.add(id);
  savePeek([...ids]);
  showPeekButtons();
  refreshRoll();
}

const allPeeked = () => {
  const ids = peeked();
  return !!project?.tracks.length && project.tracks.every((track) => ids.has(track.id));
};

// 全部出ていれば全部消し、そうでなければ全部出す
function toggleAllPeek() {
  const ids = allPeeked() ? [] : project.tracks.map((track) => track.id);
  savePeek(ids);
  showPeekButtons();
  refreshRoll();
}

function showPeekButtons() {
  const ids = peeked(), all = allPeeked();
  $("peek-all").setAttribute("aria-pressed", String(all));
  $("peek-all").lastElementChild.textContent = t(all ? "peek.none" : "peek.all");
  $("peek-all").disabled = !project?.tracks.length;
  for (const item of $("tracks").children) {
    item.querySelector(".peek")?.setAttribute("aria-pressed", String(ids.has(Number(item.dataset.id))));
  }
}

function renderPeek() {
  if (!rollOpen() || !focus) return;
  const nodes = peekTracks().flatMap((track) => {
    const hue = project.tracks.indexOf(track) * 67 % 360;  // トラックごとに色を変える
    return rollNotes(track).filter((n) => n[1] < focus.to && n[1] + n[2] > focus.from && rowOf(n[0]) >= 0).map(([p, s, l]) => {
      const node = element("i", "shade");
      const start = Math.max(0, s - focus.from);
      placeNote(node, [p, start, s + l - focus.from - start]);
      node.style.setProperty("--hue", hue);
      return node;
    });
  });
  $("peek-notes").replaceChildren(...nodes);
}

$("peek-all").addEventListener("click", toggleAllPeek);
