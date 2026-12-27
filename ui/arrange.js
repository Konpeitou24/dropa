"use strict";

// タイムラインの範囲選択と右クリックのメニュー。ピアノロールと同じ操作にする。
//   右ボタンを引く: 小節単位・トラックをまたいで選ぶ / 単押し: その小節を選ぶ / 選んだ所を単押し: メニュー
//   トラック名の列の右クリック: そのトラックのメニュー
let region = null;       // { tracks: [id], from, to }  from と to は拍
let laneClipboard = null;  // { span, rows: [[pitch, 範囲の先頭からの拍, length, chord]] }

const trackOf = (id) => project?.tracks.find((t) => t.id === id);
const rangeNotes = (track, from, to) => track.notes.filter((n) => n[1] >= from && n[1] < to);

function showRegion() {
  for (const item of $("tracks").children) {
    const box = item.querySelector(".region");
    const on = !!region?.tracks.includes(Number(item.dataset.id));
    if (on) {
      box.style.setProperty("--s", region.from);
      box.style.setProperty("--l", region.to - region.from);
    }
    box.classList.toggle("on", on);
  }
}

function clearRegion() {
  if (!region) return;
  region = null;
  showRegion();
}

// 消えたトラックは選択から外す
function pruneRegion() {
  if (region) region.tracks = region.tracks.filter((id) => trackOf(id));
  if (region && !region.tracks.length) region = null;
  showRegion();
}

function copyRegion() {
  if (!region) return;
  laneClipboard = { span: region.to - region.from, rows: region.tracks.map((id) =>
    rangeNotes(trackOf(id), region.from, region.to).map(([p, s, ...rest]) => [p, s - region.from, ...rest])) };
}

function eraseRegion() {
  if (!region) return;
  send({ type: "setRanges", ranges: region.tracks.map((id) => ({ track: id, from: region.from, to: region.to, notes: [] })) });
}

function cutRegion() {
  copyRegion();
  eraseRegion();
}

// 貼る先にある音は残し、同じ高さ・同じ位置の音だけを置き換える
function pasteRegion(trackId, beat) {
  if (!laneClipboard) return;
  const top = project.tracks.findIndex((t) => t.id === trackId);
  if (top < 0) return;
  const from = beat, to = beat + laneClipboard.span;
  const targets = project.tracks.slice(top, top + laneClipboard.rows.length);
  const ranges = targets.map((track, k) => {
    const added = laneClipboard.rows[k].map(([p, s, ...rest]) => [p, from + s, ...rest]);
    const kept = rangeNotes(track, from, to).filter((n) => !added.some((a) => a[0] === n[0] && a[1] === n[1]));
    return { track: track.id, from, to, notes: [...kept, ...added] };
  });
  send({ type: "setRanges", ranges });
  region = { tracks: targets.map((t) => t.id), from, to };
  showRegion();
}

function duplicateRegion() {
  if (!region) return;
  const saved = laneClipboard;
  copyRegion();
  pasteRegion(region.tracks[0], region.to);
  laneClipboard = saved;  // 複製では、コピーしてあった中身を変えない
}

function openRegionMenu(x, y, trackId, beat) {
  openMenu(x, y, [
    { label: t("menu.copy"), icon: "copy", hint: shortcutText("edit.copy"), run: copyRegion },
    { label: t("menu.cut"), icon: "cut", hint: shortcutText("edit.cut"), run: cutRegion },
    { label: t("menu.paste"), icon: "paste", hint: shortcutText("edit.paste"), disabled: !laneClipboard, run: () => pasteRegion(trackId, beat) },
    "-",
    { label: t("menu.dupAfter"), icon: "dup-after", hint: shortcutText("edit.duplicate"), run: duplicateRegion },
    "-",
    { label: t("menu.delete"), icon: "trash", hint: shortcutText("edit.delete"), run: eraseRegion },
  ]);
}

function lanePress(event, lane, trackId) {
  event.preventDefault();
  const beatAt = (x) => {
    const rect = lane.firstElementChild.getBoundingClientRect();
    const first = Number($("ruler").dataset.first ?? 0) * 4;
    return first + (Math.min(rect.width - 1, Math.max(0, x - rect.x)) / rect.width) * barsInView() * 4;
  };
  const items = () => [...$("tracks").querySelectorAll(".track:not(.leaving)")];
  const rowAt = (y) => {
    const list = items();
    const i = list.findIndex((item) => y < item.getBoundingClientRect().bottom);
    return i < 0 ? list.length - 1 : i;
  };
  const anchorRow = items().findIndex((item) => Number(item.dataset.id) === trackId);
  const anchorBar = barStart(beatAt(event.clientX));
  // 押した時点で選んである所なら、離した時にメニューを出す
  const inside = !!region?.tracks.includes(trackId) && anchorBar >= region.from && anchorBar < region.to;
  const pick = (e) => {
    const bar = barStart(beatAt(e.clientX)), row = rowAt(e.clientY);
    const tracks = items().slice(Math.min(anchorRow, row), Math.max(anchorRow, row) + 1).map((item) => Number(item.dataset.id));
    region = { tracks, from: Math.min(anchorBar, bar), to: Math.max(anchorBar, bar) + 4 };
    showRegion();
  };
  let moved = false;
  if (!inside) pick(event);
  const move = (e) => {
    moved ||= Math.hypot(e.clientX - event.clientX, e.clientY - event.clientY) > 4;
    if (moved) pick(e);
  };
  const end = (e) => {
    lane.removeEventListener("pointermove", move);
    lane.removeEventListener("pointerup", end);
    lane.removeEventListener("pointercancel", end);
    if (moved || !inside || e.type === "pointercancel") return;
    openRegionMenu(e.clientX, e.clientY, trackId, anchorBar);
  };
  lane.setPointerCapture(event.pointerId);
  lane.addEventListener("pointermove", move);
  lane.addEventListener("pointerup", end);
  lane.addEventListener("pointercancel", end);
}

function openTrackMenu(x, y, item) {
  const id = Number(item.dataset.id), track = trackOf(id);
  if (!track) return;
  selectTrack(id);
  openMenu(x, y, [
    ...kSounds.map((sound) => ({ label: t(`sound.${sound.key}`), icon: sound.icon, disabled: sound.is(track), run: () => chooseSound(id, sound.key) })),
    "-",
    { label: t("menu.rename"), icon: "pencil", run: () => item.querySelector(".name")?.dispatchEvent(new MouseEvent("dblclick")) },
    { label: t(track.mute ? "menu.unmute" : "mixer.mute"), icon: "mute", run: () => item.querySelector(".ms.mute").click() },
    { label: t(track.solo ? "menu.unsolo" : "mixer.solo"), icon: "solo", run: () => item.querySelector(".ms.solo").click() },
    "-",
    { label: t("menu.removeTrack"), icon: "trash", run: () => send({ type: "removeTrack", id }) },
  ]);
}

$("tracks").addEventListener("contextmenu", (event) => {
  event.preventDefault();
  const head = event.target.closest(".track-head");
  if (head && !event.target.closest("input")) openTrackMenu(event.clientX, event.clientY, head.parentElement);
});
// ピアノロールを触ったら、キー操作の対象はノートに戻す
$("grid").addEventListener("pointerdown", () => clearRegion(), true);
