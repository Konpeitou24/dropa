"use strict";

// マスターの波形。再生して実際に鳴った大きさを、その拍の位置に残す。
// もう一度鳴らした所は上書き。プロジェクトを閉じると消える(保存はしない)
const kWavePerBeat = 32;  // Player.h と合わせる
const masterWave = { bins: new Map(), path: null, canvas: element("canvas"), frame: 0 };
masterWave.canvas.id = "wave";
document.querySelector("#master-track .lane").append(masterWave.canvas);

function addWave(wave) {
  if (!wave?.length) return;
  for (const [bin, peak] of wave) masterWave.bins.set(bin, peak);
  drawWave();
}

// 何度呼んでも、描くのは1コマに1回
function drawWave() {
  masterWave.frame ||= requestAnimationFrame(paintWave);
}

function paintWave() {
  masterWave.frame = 0;
  if (masterWave.path !== (project?.path ?? null)) {
    masterWave.path = project?.path ?? null;
    masterWave.bins.clear();
  }
  const { canvas, bins } = masterWave;
  const box = canvas.getBoundingClientRect(), ratio = window.devicePixelRatio || 1;
  canvas.width = Math.round(box.width * ratio);
  canvas.height = Math.round(box.height * ratio);
  const count = barsInView() * 4;
  if (!count || !canvas.width || !bins.size) return;

  // 再生バー(css/roll-tools.css の #arrange #playhead)と同じ式で、拍を横の位置にする
  const arrange = $("arrange").getBoundingClientRect();
  const rem = parseFloat(getComputedStyle(document.documentElement).fontSize);
  const head = document.querySelector("#master-track .track-head").getBoundingClientRect().width;
  const origin = arrange.x + 0.25 * rem + head, span = arrange.width - 1.1 * rem - head;
  const first = Number($("ruler").dataset.first ?? 0) * 4;
  const binAt = (x) => (first + ((box.x + x / ratio - origin) / span) * count) * kWavePerBeat;

  const paint = canvas.getContext("2d"), style = getComputedStyle(canvas);
  const color = (name) => style.getPropertyValue(name).trim();
  const over = color("--meter-over"), warn = color("--meter-warn"), ok = color("--text");
  const middle = canvas.height / 2;
  // 中心から離れるほど大きい音。メーターと同じく -12dB から黄、-3dB から赤(下の高さの式に合わせた位置)
  const full = middle - 2 * ratio;
  const bands = paint.createLinearGradient(0, middle - full, 0, middle + full);
  // 波形の高さは大きさの 0.7 乗。同じ式で、色が変わる音量を中心からの位置に直す
  const edge = (db) => 0.5 - (10 ** (db / 20)) ** 0.7 / 2;
  const top = edge(meterColors.over), mid = edge(meterColors.warn);
  for (const [at, tone] of [[top - 0.015, over], [top + 0.015, warn], [mid - 0.02, warn], [mid + 0.02, ok]]) {
    bands.addColorStop(at, tone);
    bands.addColorStop(1 - at, tone);
  }
  for (let x = 0; x < canvas.width; x++) {
    const from = Math.floor(binAt(x)), to = Math.max(from + 1, Math.ceil(binAt(x + 1) - 1e-6));
    let peak = -1;
    for (let bin = from; bin < to; bin++) peak = Math.max(peak, bins.get(bin) ?? -1);
    if (peak < 0) continue;  // まだ鳴らしていない所
    const half = Math.max(0.5 * ratio, Math.min(1, peak) ** 0.7 * full);
    paint.fillStyle = peak >= 0.98 ? over : bands;  // 音割れはその位置を丸ごと赤く
    paint.fillRect(x, middle - half, 1, half * 2);
  }
}
