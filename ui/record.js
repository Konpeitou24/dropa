"use strict";

// ---- 録音 ----
// 録った音は、トラックのレーンに箱で置く(中の波形は、先読みした音と同じ仕組みで出る)。
// 録っている間は、届いた分だけ赤い箱が伸びる
const kPeaksPerSecond = 20;  // C++ と同じ
let take = null;  // { track, start, peaks }

function showClips(area, track) {
  const old = [...area.querySelectorAll(".clip")];
  const clips = track.clips ?? [];
  clips.forEach(([start, beats], i) => {
    const box = old[i] ?? area.appendChild(element("i", "clip"));
    box.style.setProperty("--s", start);
    box.style.setProperty("--l", beats);
  });
  for (const box of old.slice(clips.length)) box.remove();
}

function receiveRecording({ on, track, start, peaks }) {
  $("record").setAttribute("aria-pressed", String(on));
  document.body.classList.toggle("recording", on);
  showShortcutTitles();
  if (!on) take = null;
  else {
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
  box.style.setProperty("--s", take.start);
  box.style.setProperty("--l", Math.max(perPeak, take.peaks.length * perPeak));
  const ratio = devicePixelRatio || 1;
  const width = Math.round(canvas.clientWidth * ratio), height = Math.round(canvas.clientHeight * ratio);
  if (!width || !height || !take.peaks.length) return;
  Object.assign(canvas, { width, height });
  const pen = canvas.getContext("2d");
  pen.fillStyle = getComputedStyle(canvas).color;
  for (let x = 0; x < width; x++) {
    const from = Math.floor((x / width) * take.peaks.length);
    const to = Math.max(from + 1, Math.floor(((x + 1) / width) * take.peaks.length));
    let peak = 0;
    for (let i = from; i < to; i++) peak = Math.max(peak, take.peaks[i] ?? 0);
    const half = Math.max(0.5, Math.sqrt(peak / 255) * (height / 2 - ratio));
    pen.fillRect(x, height / 2 - half, 1, half * 2);
  }
}
