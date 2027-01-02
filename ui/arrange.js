"use strict";

// タイムラインの範囲選択と右クリックのメニュー。ピアノロールと同じ操作にする。
//   右ボタンを引く: 小節単位・トラックをまたいで選ぶ / 単押し: その小節を選ぶ / 選んだ所を単押し: メニュー
//   トラック名の列の右クリック: そのトラックのメニュー
let region = null;       // { tracks: [id], from, to }  from と to は拍
let laneClipboard = null;  // { span, rows: [[pitch, 範囲の先頭からの拍, length, chord]], sounding }
// sounding: MIDI ファイルから来た音。高さは鳴る高さなので、貼る先の移調を引く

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
  const targets = project.tracks.slice(top).filter((track) => !track.automation).slice(0, laneClipboard.rows.length);
  const ranges = targets.map((track, k) => {
    const added = laneClipboard.rows[k].map(([p, s, ...rest]) =>
      [p - (laneClipboard.sounding ? viewShift(track, from + s) : 0), from + s, ...rest]);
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

// MIDI ファイルがコピーされた: 範囲にもピアノロールにも貼れるようにする(後からコピーした方が残る)
function receiveMidiClipboard({ span, rows }) {
  laneClipboard = { span, rows, sounding: true };
  clipboard = rows.flat().sort((a, b) => a[1] - b[1]);
  clipboardSounding = true;
}

// トラックの音を、曲の頭から最後の小節まで全部選ぶ
function selectEvents(ids) {
  const ends = ids.flatMap((id) => trackOf(id).notes.map((n) => n[1] + n[2]));
  if (!ends.length) return;
  region = { tracks: ids, from: 0, to: Math.ceil(Math.max(...ends) / 4 - 1e-6) * 4 };
  showRegion();
}

const eventsItem = (ids) => ({ label: t("menu.selectEvents"), icon: "select-all",
  disabled: !ids.some((id) => trackOf(id).notes.length), run: () => selectEvents(ids) });

const copyMidi = () => region && send({ type: "copyMidi", tracks: region.tracks, from: region.from, to: region.to });

function openRegionMenu(x, y, trackId, beat) {
  openMenu(x, y, [
    { label: t("menu.copy"), icon: "copy", hint: shortcutText("edit.copy"), run: copyRegion },
    { label: t("menu.cut"), icon: "cut", hint: shortcutText("edit.cut"), run: cutRegion },
    { label: t("menu.paste"), icon: "paste", hint: shortcutText("edit.paste"), disabled: !laneClipboard, run: () => pasteRegion(trackId, beat) },
    { label: t("menu.copyMidi"), icon: "midi-file", run: copyMidi },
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
    const tracks = items().slice(Math.min(anchorRow, row), Math.max(anchorRow, row) + 1).map((item) => Number(item.dataset.id)).filter((id) => !trackOf(id).automation);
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

// 選んだ範囲の中かどうか(左で引くと、中の音ごと運べる)
const inRegion = (trackId, beat) => !!region?.tracks.includes(trackId) && beat >= region.from && beat < region.to;

// 選んだ範囲の音を delta 拍、rows 段ずらす。行き先の同じ高さ・同じ位置の音は置き換える
function moveRegion(delta, rows) {
  if (!delta && !rows) return;
  const all = project.tracks.map((track) => track.id);
  const { from, to } = region;
  const targets = region.tracks.map((id) => all[all.indexOf(id) + rows]);
  const carried = new Map(region.tracks.map((id, k) => [targets[k], rangeNotes(trackOf(id), from, to).map(([p, s, ...rest]) => [p, s + delta, ...rest])]));
  const ranges = [...new Set([...region.tracks, ...targets])].map((id) => {
    const source = region.tracks.includes(id), added = carried.get(id);
    const low = Math.min(source ? from : Infinity, added ? from + delta : Infinity);
    const high = Math.max(source ? to : -Infinity, added ? to + delta : -Infinity);
    const kept = rangeNotes(trackOf(id), low, high).filter((n) => !(source && n[1] >= from && n[1] < to)
      && !added?.some((a) => a[0] === n[0] && a[1] === n[1]));
    return { track: id, from: low, to: high, notes: [...kept, ...(added ?? [])] };
  });
  send({ type: "setRanges", ranges });
  region = { tracks: targets, from: from + delta, to: to + delta };
}

// 選んだ範囲を左で引く: 小節とトラックの単位で運ぶ。引かずに離した時は clicked
function carryRegion(event, lane, clicked) {
  const items = [...$("tracks").querySelectorAll(".track:not(.leaving)")];
  const ids = items.map((item) => Number(item.dataset.id));
  const rows = region.tracks.map((id) => ids.indexOf(id));
  const home = { ...region };
  const barWidth = lane.firstElementChild.getBoundingClientRect().width / barsInView();
  const startRow = items.findIndex((item) => item.contains(lane));
  let pointerY = event.clientY, delta = 0, step = 0, ghosts = [];
  const note = (e) => { pointerY = e.clientY; };
  const clean = () => {
    for (const ghost of ghosts) ghost.remove();
    for (const mini of $("tracks").querySelectorAll(".mini.lifted")) mini.classList.remove("lifted");
  };
  // 運んでいる音は行き先の枠の中に写して見せ、元の場所のものは薄くする
  const preview = () => {
    clean();
    region = { tracks: rows.map((row) => ids[row + step]), from: home.from + delta, to: home.to + delta };
    showRegion();
    ghosts = rows.flatMap((row) => [...items[row].querySelectorAll(".mini:not(.leaving)")]
      .filter((mini) => mini.value[1] >= home.from && mini.value[1] < home.to)
      .map((mini) => {
        mini.classList.add("lifted");
        const ghost = element("i", "ghost");
        ghost.style.left = `${((mini.value[1] - home.from) / (home.to - home.from)) * 100}%`;
        ghost.style.width = `${(mini.value[2] / (home.to - home.from)) * 100}%`;
        ghost.style.top = mini.style.top;
        items[row + step].querySelector(".region").append(ghost);
        return ghost;
      }));
  };
  lane.addEventListener("pointermove", note);
  lane.style.cursor = "grabbing";
  drag(lane, event, (dx) => {
    const over = items.findIndex((item) => pointerY < item.getBoundingClientRect().bottom);
    const nextStep = Math.max(-Math.min(...rows), Math.min(items.length - 1 - Math.max(...rows), (over < 0 ? items.length - 1 : over) - startRow));
    const nextDelta = Math.max(-home.from, Math.round(dx / barWidth) * 4);
    if (nextStep === step && nextDelta === delta) return;
    if (rows.some((row) => trackOf(ids[row + nextStep])?.automation)) return;  // 線のトラックへは運べない
    step = nextStep;
    delta = nextDelta;
    preview();
  }, (moved) => {
    lane.removeEventListener("pointermove", note);
    lane.style.cursor = "";
    clean();
    region = home;
    moveRegion(delta, step);
    showRegion();
    if (!moved) clicked();
  });
}

// まとめて選んだトラックのメニュー。どれも「元に戻す」1回で戻る
function openTracksMenu(x, y) {
  const chosen = project.tracks.filter((track) => pickedTracks.has(track.id));
  const switchAll = (key, on) => chosen.forEach(({ id, volume, pan, mute, solo }, i) =>
    send({ type: "setChannel", id, volume, pan, mute, solo, [key]: on, commit: i === chosen.length - 1 }));
  const muted = chosen.every((track) => track.mute), soloed = chosen.every((track) => track.solo);
  openMenu(x, y, [
    { label: t(muted ? "menu.unmute" : "mixer.mute"), icon: "mute", run: () => switchAll("mute", !muted) },
    { label: t(soloed ? "menu.unsolo" : "mixer.solo"), icon: "solo", run: () => switchAll("solo", !soloed) },
    "-",
    eventsItem(chosen.map((track) => track.id)),
    { label: t("menu.removeTracks", chosen.length), icon: "trash", run: () => send({ type: "removeTracks", ids: chosen.map((track) => track.id) }) },
  ]);
}

function openTrackMenu(x, y, item) {
  const id = Number(item.dataset.id), track = trackOf(id);
  if (!track) return;
  if (pickedTracks.size > 1 && pickedTracks.has(id)) return openTracksMenu(x, y);
  selectTrack(id);
  openMenu(x, y, [
    ...kSounds.map((sound) => ({ label: t(`sound.${sound.key}`), icon: sound.icon, disabled: sound.is(track), run: () => chooseSound(id, sound.key) })),
    "-",
    eventsItem([id]),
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
