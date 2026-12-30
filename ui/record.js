"use strict";

// ---- 録音 ----
// 録った音は、トラックのレーンに箱で置く(中の波形は、先読みした音と同じ仕組みで出る)。
// 録っている間は、届いた分だけ赤い箱が伸びる
const kPeaksPerSecond = 20;  // C++ と同じ
const kCountIn = 4;  // 録音の前に数える拍
let take = null;  // { track, start, peaks } か、鍵盤なら { track, start, midi, now, notes }

// 録った音の箱: 押すと選んで Delete で消せる。乗せると × も出る
let pickedClip = null;  // { track, index }
const clipOf = (box) => ({ track: Number(box.closest(".track").dataset.id), index: Number(box.dataset.index) });

function pickClip(clip) {
  pickedClip = clip;
  for (const box of document.querySelectorAll(".clip")) {
    const own = clipOf(box);
    box.classList.toggle("picked", clip?.track === own.track && clip.index === own.index);
  }
}

function removeClip({ track, index }) {
  pickClip(null);
  send({ type: "removeClip", id: track, index });
}

function clipBox() {
  const box = element("i", "clip");
  const remove = iconButton("clip-remove", "cross", "clip.delete", () => removeClip(clipOf(box)));
  remove.type = "button";
  box.append(remove);
  box.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    // ゴミ箱は下のレーンに渡さない(渡すと範囲選びになって、押したことにならない)。箱はフォーカスにも使う
    if (event.target.closest(".clip-remove")) return event.stopPropagation();
    pickClip(clipOf(box));
  });
  return box;
}

document.addEventListener("pointerdown", (event) => {
  if (pickedClip && event.button === 0 && !event.target.closest?.(".clip")) pickClip(null);
}, true);

function showClips(area, track) {
  const old = [...area.querySelectorAll(".clip")];
  const clips = track.clips ?? [];
  clips.forEach(([start, beats], i) => {
    const box = old[i] ?? area.appendChild(clipBox());
    box.dataset.index = i;
    box.classList.toggle("picked", pickedClip?.track === track.id && pickedClip.index === i);
    box.style.setProperty("--s", start);
    box.style.setProperty("--l", beats);
  });
  for (const box of old.slice(clips.length)) box.remove();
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
