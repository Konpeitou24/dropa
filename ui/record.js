"use strict";

// ---- 録音 ----
// 録った音は、トラックのレーンに箱で置く(中の波形は、先読みした音と同じ仕組みで出る)。
// 録っている間は、届いた分だけ赤い箱が伸びる
const kPeaksPerSecond = 20;  // C++ と同じ
const kCountIn = 4;  // 録音の前に数える拍
let take = null;  // { track, start, peaks } か、鍵盤なら { track, start, midi, now, notes }

// ---- フォーカスした範囲の録音の編集。ノートと同じ操作が使える ----
let audioCopied = false;
const audioFocus = () => (focus && trackOf(focus.track)?.audio ? focus : null);
const editClips = (op, { track, from, to }) => send({ type: "editClips", op, id: track, from, to });
const copyAudio = () => { editClips("copy", audioFocus()); audioCopied = true; };
const eraseAudio = () => editClips("erase", audioFocus());
const cutAudio = () => { copyAudio(); eraseAudio(); };
const pasteAudio = () => editClips("paste", audioFocus());
function duplicateAudio() {
  const { track, from, to } = audioFocus();
  editClips("duplicate", { track, from, to });
  setFocus(track, to, 2 * to - from);  // 続けて押すと、後ろへ並ぶ
  openRoll();
}

function audioMenu(event) {
  event.preventDefault();
  openMenu(event.clientX, event.clientY, [
    { label: t("menu.copy"), icon: "copy", hint: shortcutText("edit.copy"), run: copyAudio },
    { label: t("menu.cut"), icon: "cut", hint: shortcutText("edit.cut"), run: cutAudio },
    { label: t("menu.paste"), icon: "paste", hint: shortcutText("edit.paste"), disabled: !audioCopied, run: pasteAudio },
    { label: t("menu.dupAfter"), icon: "dup-after", hint: shortcutText("edit.duplicate"), run: duplicateAudio },
    { label: t("menu.delete"), icon: "trash", hint: shortcutText("edit.delete"), run: eraseAudio },
  ]);
}

// 選んでいるトラックに録る。何も選んでいなければ、一番上のトラックを選んで、どこに録るかを見せる
function startOrStopRecord() {
  const id = selectedTrack ?? project.tracks[0]?.id;
  if (!id) return;
  if (!take && selectedTrack === null) selectTrack(id);
  send({ type: "toggleRecord", id, count: kCountIn });
}

function receiveRecording({ on, midi, track, start, now, notes, peaks }) {
  $("record").setAttribute("aria-pressed", String(on));
  document.body.classList.toggle("recording", on);
  showShortcutTitles();
  if (!on && take?.midi && midiIn.access) { take = null; listenMidi(); }
  if (!on) take = null;
  else if (midi) {
    const began = !take;
    take = { track, start, midi, now, notes };
    if (began) openMidi();  // 機器を選んでいなくても、録っている間はつながる鍵盤すべてから受ける
  } else {
    if (take?.track !== track) take = { track, start, peaks: [] };
    take.start = start;
    take.peaks.push(...peaks);
  }
  drawTake();
}

// 一覧を描き直した後にも呼ぶ
function drawTake() {
  const area = take && take.start >= 0 ? $("tracks").querySelector(`.track[data-id="${take.track}"] .lane .area`) : null;
  for (const box of document.querySelectorAll(".taking")) if (box.parentNode !== area) box.remove();
  if (!area) return;
  const box = area.querySelector(".taking") ?? area.appendChild(element("i", "taking"));
  const canvas = box.firstChild ?? box.appendChild(element("canvas"));
  const perPeak = project.bpm / 60 / kPeaksPerSecond;  // 拍
  const beats = take.midi ? Math.max(0.25, take.now - take.start) : Math.max(perPeak, take.peaks.length * perPeak);
  box.style.setProperty("--s", take.start);
  box.style.setProperty("--l", beats);
  const ratio = devicePixelRatio || 1;
  const width = Math.round(canvas.clientWidth * ratio), height = Math.round(canvas.clientHeight * ratio);
  if (!width || !height || !(take.midi ? take.notes : take.peaks).length) return;
  Object.assign(canvas, { width, height });
  const pen = canvas.getContext("2d");
  pen.fillStyle = getComputedStyle(canvas).color;
  if (take.midi) return drawPlayed(pen, width, height, ratio, beats);
  for (let x = 0; x < width; x++) {
    const from = Math.floor((x / width) * take.peaks.length);
    const to = Math.max(from + 1, Math.floor(((x + 1) / width) * take.peaks.length));
    let peak = 0;
    for (let i = from; i < to; i++) peak = Math.max(peak, take.peaks[i] ?? 0);
    const half = Math.max(0.5, Math.sqrt(peak / 255) * (height / 2 - ratio));
    pen.fillRect(x, height / 2 - half, 1, half * 2);
  }
}

// 弾いた音は、高い音ほど上の短い線で出す
function drawPlayed(pen, width, height, ratio, beats) {
  const pitches = take.notes.map(([pitch]) => pitch);
  const top = Math.max(...pitches) + 2, span = Math.max(12, top - Math.min(...pitches) + 2);
  const thick = Math.max(2 * ratio, height / span);
  for (const [pitch, start, length] of take.notes) {
    const x = ((start - take.start) / beats) * width;
    pen.fillRect(x, ((top - pitch) / span) * (height - thick), Math.max(2 * ratio, (length / beats) * width - 1), thick);
  }
}

// 録音の前の数えの見た目
function applyCount(name) {
  document.documentElement.dataset.count = name;
  for (const button of document.querySelectorAll("#settings [data-count-name]")) button.setAttribute("aria-pressed", String(button.dataset.countName === name));
  store("countStyle", name);
}
for (const button of document.querySelectorAll("#settings [data-count-name]")) button.addEventListener("click", () => applyCount(button.dataset.countName));
applyCount(load("countStyle", "box"));
