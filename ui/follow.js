"use strict";

// 再生中のピアノロール: 再生バーがフォーカス(か画面)の外へ出たら、バーを止めて曲の方を流す。
// 流している間は専用の層に曲を描き、フォーカスの外は薄くする。停止したら元の場所へ滑って戻る。
// フォーカスの中を再生している間は、普段の盤のまま(打ち込める)
let following = null;  // { key, home, at, lead, width, seen, chunk, layer, ruler, returning }

let followOn = load("follow", true);  // 追いかける / 画面はそのまま

function setFollow(on) {
  followOn = on;
  store("follow", on);
  $("follow").setAttribute("aria-pressed", String(on));
}
$("follow").addEventListener("click", () => {
  setFollow(!followOn);
  if (!followOn) returnFollow();
});
$("follow").setAttribute("aria-pressed", String(followOn));

// 流している最中に手で横へ動かした: 追いかけるのをやめて、今見えている小節に残る
function holdView() {
  if (!following) return;
  const at = barStart(following.at);
  setFollow(false);
  endFollow();
  setFocus(focus.track, at, at + focus.to - focus.from);
  openRoll();
}
// Shift+ホイールやタッチパッドの横の動きも、手で動かしたことにする。縦は関係ない
$("roll").addEventListener("wheel", (event) => {
  if (event.ctrlKey || !following) return;
  if (event.shiftKey || Math.abs(event.deltaX) > Math.abs(event.deltaY)) holdView();
}, { passive: true, capture: true });

const followKey = () => `${focus.track}:${focus.from}:${focus.to}`;

// 盤の寸法。width = 1拍の幅、seen = 見えている幅、home = 左端の拍
function rollSpan() {
  const scroller = $("roll-scroll"), grid = $("grid").getBoundingClientRect(), keys = $("keys").getBoundingClientRect();
  const width = grid.width / rollLength();
  const seen = scroller.clientWidth - keys.width - parseFloat(getComputedStyle(scroller).paddingRight);
  return { width, seen, left: keys.right - grid.left, home: focus.from + (keys.right - grid.left) / width };
}

function startFollow(beat) {
  const span = rollSpan(), beats = span.seen / span.width;
  if (!(beats > 0)) return;
  if (beat >= span.home && beat < Math.min(focus.to, span.home + beats * 0.85)) return;
  // バーが今ある位置を保ったまま流し始める(飛ばないように)
  const lead = beat >= span.home ? Math.min(0.75, Math.max(0.25, (beat - span.home) / beats)) : 0.35;
  following = { key: followKey(), at: span.home, lead, ...span, chunk: null,
    layer: element("div", "follow"), ruler: element("div", "follow") };
  following.layer.id = "follow-notes";
  following.ruler.id = "follow-ruler";
  following.layer.append(element("div", "follow-strip"));
  following.ruler.append(element("div", "follow-strip"));
  following.layer.addEventListener("pointerdown", (event) => { if (event.button !== 1) event.stopPropagation(); });
  $("grid").append(following.layer);
  $("roll-ruler-view").append(following.ruler);
  hideHover();
  $("roll").classList.add("following");
}

function endFollow() {
  if (!following) return;
  flowHand(null);
  following.layer.remove();
  following.ruler.remove();
  following = null;
  $("roll").classList.remove("following");
}

// 盤を描き直した時: 範囲が変わっていれば普段の盤へ戻り、同じなら曲の層も描き直す
function refreshFollow() {
  if (!following) return;
  if (following.key !== followKey()) return endFollow();
  Object.assign(following, rollSpan(), { chunk: null });
  drawFollow(following.at, following.head);
}

// 再生位置が動くたびに呼ぶ。流している間は、曲の層の音の並びを返す
function followPlayback(beat) {
  if (following && following.key !== followKey()) endFollow();
  if (!transport.playing) {
    returnFollow();
    return null;
  }
  if (!followOn) return null;
  if (beat === undefined || holding) return null;
  if (!following) startFollow(beat);
  if (!following) return null;
  following.returning = false;
  const goal = Math.max(0, beat - (following.lead * following.seen) / following.width);
  const gap = goal - following.at;
  drawFollow(Math.abs(gap) < 0.5 ? goal : following.at + gap * 0.2, beat);
  return following.layer.firstChild;
}

// 停止: 元の場所へ滑って戻り、普段の盤に戻す
function returnFollow() {
  if (!following || following.returning) return;
  following.returning = true;
  const from = following.at, started = performance.now(), length = calm.matches ? 1 : 220;
  const step = () => {
    if (!following?.returning) return;
    const t = Math.min(1, (performance.now() - started) / length);
    drawFollow(from + (following.home - from) * (1 - (1 - t) ** 3));
    if (t < 1) requestAnimationFrame(step);
    else endFollow();
  };
  step();
}

function drawFollow(at, head) {
  const view = following, beats = view.seen / view.width;
  view.at = at;
  view.head = head;
  view.layer.style.left = `${view.left}px`;
  view.layer.style.width = `${view.seen}px`;
  // 描くのは見える所の前後だけ。端まで来たら描き足す
  if (!view.chunk || at < view.chunk[0] || at + beats > view.chunk[1]) {
    view.chunk = [Math.max(0, Math.floor((at - beats) / 4) * 4), Math.ceil((at + beats * 3) / 4) * 4];
    drawFollowChunk(...view.chunk);
  }
  for (const node of [view.layer.firstChild, view.ruler.firstChild]) node.style.transform = `translateX(${-at * view.width}px)`;
  flowHand(view);
  const bar = view.layer.querySelector(".follow-head");
  bar.hidden = head === undefined;
  if (head !== undefined) bar.style.left = `${head * view.width}px`;
}

function drawFollowChunk(low, high) {
  const { width, layer, ruler } = following, track = rollTrack();
  const box = (kind, from, to) => {
    const node = element("i", kind);
    node.style.left = `${from * width}px`;
    if (to !== undefined) node.style.width = `${(to - from) * width}px`;
    return node;
  };
  // 移調で段の色が変わる区間
  const base = shiftAt(focus.from), changes = track.drum ? [] : [[0, shiftAt(0)], ...shiftList().filter(([b]) => b > 0)];
  const zones = changes.flatMap(([from, shift], i) => {
    const to = Math.min(high, changes[i + 1]?.[0] ?? high);
    if (shift === base || to <= Math.max(low, from)) return [];
    const node = box("key-zone", Math.max(low, from), to);
    node.style.background = zoneStripes(shift);
    return [node];
  });
  const shades = [[low, Math.min(high, focus.from)], [Math.max(low, focus.to), high]]
    .filter(([from, to]) => to > from).map(([from, to]) => box("follow-dim", from, to));
  const lines = Array.from({ length: high - low + 1 }, (_, i) => box((low + i) % 4 === 0 ? "line bar-line" : "line beat-line", low + i));
  const notes = rollNotes(track).filter((n) => n[1] < high && n[1] + n[2] > low && rowOf(n[0]) >= 0).map((value) => {
    const [pitch, start, length, mark] = value;
    const shown = drumRoll && !mark ? kStep : length;
    const node = box(`note${start >= focus.from && start < focus.to ? "" : " aside"}`, start, start + shown);
    node.style.setProperty("--row", rowOf(pitch));
    node.classList.toggle("hit", drumRoll);
    node.value = value;
    return node;
  });
  const keys = element("div", "follow-zones");
  keys.id = "follow-zones";
  keys.append(...zones);
  layer.firstChild.replaceChildren(keys, ...shades, ...lines, ...notes, box("follow-head", 0));
  ruler.firstChild.replaceChildren(...Array.from({ length: (high - low) / 4 }, (_, i) => {
    const bar = low + i * 4;
    const node = box("bar", bar, bar + 4);
    node.classList.toggle("outside", bar < focus.from || bar >= focus.to);
    node.append(element("b", "", String(bar / 4 + 1)), ...Array.from({ length: 4 }, () => element("i")));
    return node;
  }));
}
