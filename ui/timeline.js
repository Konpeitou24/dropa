"use strict";

// ---- 時間の目盛りと再生バー ----
// 目盛りは幅に入る小節数だけ作り、再生がはみ出したら次のページへ送る。中ボタンで引くと好きな位置へ動かせる
let transport = { playing: false, beat: 0 };
let viewBar = 0;  // 左端の小節(0始まり。掴んで動かすと小数になる)
let followed = 0;  // 最後に追いかけた再生位置
const barsInView = () => Number($("ruler").dataset.count ?? 0);

function panTimeline(from, dx) {
  if (!barsInView()) return;
  viewBar = Math.max(0, from - (dx / $("ruler").clientWidth) * barsInView());
  renderRuler();
  if (!frame) movePlayhead();
}

// 見ている範囲が動く間は、位置の動き(アニメーション)を切る。残すとノートが目盛りより遅れてついてくる
let shownView = "", slideTimer = 0;
function holdStill(view) {
  if (view === shownView) return;
  shownView = view;
  $("arrange").classList.add("sliding");
  clearTimeout(slideTimer);
  slideTimer = setTimeout(() => $("arrange").classList.remove("sliding"), 150);
}

function renderRuler() {
  const ruler = $("ruler");
  if (!ruler.clientWidth) return;
  const rem = parseFloat(getComputedStyle(document.documentElement).fontSize);
  const count = Math.max(1, Math.floor(ruler.clientWidth / (7 * rem)));
  const panning = document.body.classList.contains("panning");
  if (ruler.dataset.project !== String(project?.path)) {
    ruler.dataset.project = project?.path;
    viewBar = 0;
  }
  // 再生位置が動いて画面の外へ出た時だけ追いかける(見たい所へ動かした後は、そのままにする)
  if (!panning && transport.beat !== followed) {
    followed = transport.beat;
    const bar = Math.floor(transport.beat / 4);
    if (bar < viewBar || bar >= viewBar + count) viewBar = bar - (bar % count);
  }
  const first = Math.floor(viewBar);
  if (ruler.dataset.count !== String(count) || ruler.dataset.base !== String(first)) {
    if (!panning && ruler.dataset.base && ruler.dataset.base !== String(first)) animate(ruler, [{ opacity: 0.2 }, { opacity: 1 }], 240);
    Object.assign(ruler.dataset, { count, base: first });
    ruler.replaceChildren(...Array.from({ length: count + 1 }, (_, i) => {  // 端が欠けないように1つ多く
      const node = element("div", "bar");
      node.append(element("b", "", String(first + i + 1)), ...Array.from({ length: 4 }, () => element("i")));
      return node;
    }));
  }
  holdStill(`${viewBar}:${count}`);
  ruler.dataset.first = viewBar;
  ruler.style.setProperty("--shift", viewBar - first);
  ruler.style.setProperty("--bars", count);
  $("arrange").style.setProperty("--first", viewBar * 4);
  $("arrange").style.setProperty("--count", count * 4);
  const now = transport.playing ? transport.beat - first * 4 : -1;
  ruler.querySelectorAll("i").forEach((tick, i) => tick.classList.toggle("now", i === now));
  window.drawWave?.();
  window.drawTrackWaves?.();
  window.showLoop?.();
}
new ResizeObserver(() => { renderRuler(); if (!frame) movePlayhead(); }).observe($("ruler"));

// ---- 目盛りを押すと、そこ(一番近い拍)へ再生位置を移す。引いている間もついてくる ----
// 再生中は鳴らし直しになるので、離した時にまとめて移す
function seekOnPress(node, beatAt) {
  node.addEventListener("pointerdown", (event) => {
    if (event.button !== 0 || !project) return;
    let sent = null, target = 0;
    const commit = () => { if (target !== sent) send({ type: "seek", beat: (sent = target) }); };
    const pick = (x) => {
      target = Math.max(0, Math.round(beatAt(x)));
      if (!transport.playing) commit();
    };
    pick(event.clientX);
    const x = event.clientX;
    drag(node, event, (dx) => pick(x + dx), commit);
  });
}
seekOnPress($("ruler"), (x) => {
  const box = $("ruler").getBoundingClientRect(), pad = parseFloat(getComputedStyle($("ruler")).paddingLeft);
  return viewBar * 4 + ((x - box.x - pad) / (box.width - pad * 2)) * barsInView() * 4;
});

// 拍の間は画面側で時間から補間して、再生バーをなめらかに動かす
let beatStarted = 0;
let frame = 0;

function movePlayhead() {
  const within = transport.playing && !(transport.loading >= 0) && !(transport.count > 0) ? Math.min(1, ((performance.now() - beatStarted) * (project?.bpm ?? 120)) / 60000) : 0;
  const first = Number($("ruler").dataset.first ?? 0) * 4;
  const count = barsInView() * 4;
  if (count) {
    const at = (transport.beat + within - first) / count;
    $("playhead").style.setProperty("--at", at);
    $("playhead").classList.toggle("away", at < 0 || at > 1);
  }
  window.moveRollHead?.(transport.beat + within);
  frame = transport.playing ? requestAnimationFrame(movePlayhead) : 0;
}

// 線と札は、操作盤の位置と幅に合わせて下に付ける。数字は画面の中央のまま
function placeCount(box) {
  const style = document.documentElement.dataset.count, at = $("island").getBoundingClientRect();
  const attached = style === "lines" || style === "tab";
  box.style.left = attached ? `${at.x + at.width / 2}px` : "";
  box.style.top = attached ? `${at.bottom + (style === "lines" ? 1 : -1)}px` : "";
  box.style.width = style === "lines" ? `${at.width}px` : "";
}

// 録音の前の数え: 今の数字を赤く、済んだ数字は明るく
function showCount(left) {
  const box = $("count-in"), numbers = [...box.querySelectorAll("b")], now = numbers.length - left;
  box.hidden = !left;
  if (left) placeCount(box);
  numbers.forEach((b, i) => {
    b.classList.toggle("on", left > 0 && i === now);
    b.classList.toggle("done", left > 0 && i < now);
  });
}

function renderTransport(next) {
  const waiting = next.loading >= 0;  // 先読み待ちの間は、再生バーを進めない
  document.body.classList.toggle("waiting", next.playing && waiting);
  if (next.beat !== transport.beat || !transport.playing || waiting || transport.loading >= 0 || transport.count > 0) beatStarted = performance.now();
  transport = next;
  showCount(next.playing ? next.count ?? 0 : 0);
  const { playing, metronome, beat } = next;
  renderRuler();
  if (!frame) movePlayhead();
  document.body.classList.toggle("playing", playing);
  showShortcutTitles();
  $("metronome").setAttribute("aria-pressed", String(metronome));
  showPosition();
}

// 小節.拍。標準スタイルは桁をそろえて、数字が動いても揺れないようにする
function showPosition() {
  const bar = String(Math.floor(transport.beat / 4) + 1);
  const studio = document.documentElement.dataset.style === "studio";
  $("position").textContent = `${studio ? bar.padStart(3, "0") : bar}.${(transport.beat % 4) + 1}`;
}

