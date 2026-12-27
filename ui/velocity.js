"use strict";

// ノートの強さ(1〜127)。別の欄は作らず、塗りの高さで見せて、ノートの上で直接描く。
//   V を押しながら、ノートを上下に引く: そのノート(選択中なら選択の全部)を、差を保ったまま上下
//   V を押しながら、横へ引く: 始点から終点への線がそのまま強さになる。引きながらホイールで反り
//   ノリ: 拍の強弱を土台に、少しだけ揺らす(開いた時の強さを基準にするので、何度かけても積み重ならない)
const kDefaultVelocity = 100;
const velOf = (value) => value ?? kDefaultVelocity;
const clampVelocity = (value) => Math.round(Math.min(127, Math.max(1, value)));

let velocityHeld = false;
function setVelocityMode(on) {
  velocityHeld = on;
  $("roll").classList.toggle("vel-mode", on);
  if (on) hideHover();
}
document.addEventListener("keyup", (event) => {
  if (velocityHeld && keysOf("velocity.hold").some((chord) => chord.split("+").pop() === event.code)) setVelocityMode(false);
});
addEventListener("blur", () => setVelocityMode(false));

function velocityPress(event) {
  const grid = $("grid"), pressed = event.target.closest(".note:not(.carried)");
  const origin = notes.map((n) => n[4]);
  const picked = new Set(notes.map((_, i) => i).filter((i) => selection.has(keyOf(notes[i]))));
  const index = pressed ? Number(pressed.dataset.index) : -1;
  const start = { x: event.clientX, y: event.clientY };
  // 線の高さは、いま見えている盤の下端が最弱、上端が最強
  const view = $("roll-scroll").getBoundingClientRect();
  const top = view.y + 8, bottom = view.bottom - 8;
  const valueAt = (y) => clampVelocity(1 + ((bottom - y) / (bottom - top)) * 126);
  const beatAt = (x) => {
    const box = grid.getBoundingClientRect();
    return ((x - box.x) / box.width) * rollLength();
  };
  const from = beatAt(start.x);  // 引いている途中で盤が動いても、始点は拍で覚える
  let kind = "", at = start, bend = 0;
  const overlay = element("div", "vel-overlay");
  const line = svgElement("svg", { preserveAspectRatio: "none" });
  const path = svgElement("path", {});
  const tag = element("b", "vel-tag");
  line.append(path);
  overlay.append(line, tag);

  const apply = () => {
    const box = grid.getBoundingClientRect();
    if (kind === "shift") {
      const targets = picked.has(index) ? [...picked] : [index];
      const delta = Math.round(((start.y - at.y) / 200) * 127);
      for (const i of targets) notes[i][4] = clampVelocity(origin[i] + delta);
      tag.textContent = notes[index][4];
    } else {
      const to = beatAt(at.x), v0 = valueAt(start.y), v1 = valueAt(at.y);
      const curve = (t) => v0 + (v1 - v0) * t ** (2 ** bend);
      const low = Math.min(from, to), high = Math.max(from, to);
      notes.forEach((note, i) => {
        const hit = (!picked.size || picked.has(i)) && note[1] + note[2] > low && note[1] <= high;
        const t = to === from ? 1 : Math.min(1, Math.max(0, (note[1] - from) / (to - from)));
        note[4] = hit ? clampVelocity(curve(t)) : origin[i];
      });
      const points = Array.from({ length: 25 }, (_, step) => {
        const t = step / 24, x = start.x + (at.x - start.x) * t + (from * box.width / rollLength() + box.x - start.x) * (1 - t);
        const y = bottom - ((curve(t) - 1) / 126) * (bottom - top);
        return `${step ? "L" : "M"}${x - box.x} ${y - box.y}`;
      });
      path.setAttribute("d", points.join(""));
      tag.textContent = clampVelocity(v1);
    }
    tag.style.left = `${at.x - box.x}px`;
    tag.style.top = `${at.y - box.y}px`;
    renderNotes();
  };
  const wheel = (e) => {
    e.preventDefault();
    e.stopPropagation();
    if (kind !== "line") return;
    bend = Math.min(2.5, Math.max(-2.5, bend + Math.sign(e.deltaY || e.deltaX) * 0.25));
    apply();
  };
  const move = (e) => { at = { x: e.clientX, y: e.clientY }; if (kind) apply(); };

  holding = true;
  addEventListener("wheel", wheel, { capture: true, passive: false });
  grid.addEventListener("pointermove", move);
  drag(grid, event, (dx, dy) => {
    at = { x: start.x + dx, y: start.y + dy };
    if (!kind) {
      if (Math.hypot(dx, dy) < 6) return;
      kind = pressed && Math.abs(dy) > Math.abs(dx) ? "shift" : "line";
      grid.append(overlay);
    }
    apply();
  }, () => {
    holding = false;
    removeEventListener("wheel", wheel, { capture: true });
    grid.removeEventListener("pointermove", move);
    overlay.remove();
    if (notes.some((note, i) => note[4] !== origin[i])) sendNotes();
    else renderRoll();
  });
}

// ---- ノリ ----
// 拍の位置ごとの強弱(-1〜1)。ドラムは楽器ごとの型
function accentOf(beat, pitch, drum) {
  const inBar = ((beat % 4) + 4) % 4;
  const onBeat = Math.abs(inBar - Math.round(inBar)) < 0.01;
  const onEighth = Math.abs(inBar * 2 - Math.round(inBar * 2)) < 0.01;
  const count = Math.round(inBar) % 4;
  if (drum && [37, 38, 39, 40].includes(pitch)) return onBeat ? (count % 2 ? 1 : -0.1) : -0.6;  // スネア類: 2・4拍
  if (drum && [42, 44, 46].includes(pitch)) return onBeat ? 0.6 : onEighth ? 0 : -0.7;       // ハット: 表を立てる
  if (onBeat) return [1, 0.15, 0.55, 0.15][count];
  return onEighth ? -0.35 : -0.7;
}

// 同じ種と同じ音なら、同じ揺れ(つまみを動かしても揺れ方は変わらない)
function noise(seed, key) {
  let hash = seed * 2654435761 >>> 0;
  for (const letter of key) hash = Math.imul(hash ^ letter.charCodeAt(0), 16777619) >>> 0;
  hash = Math.imul(hash ^ (hash >>> 15), 2246822519) >>> 0;
  return (hash / 4294967295) * 2 - 1;
}

const grooveBase = new Map();  // 音 → { from: かける前, set: かけた後 }
let grooveSeed = 1, grooveDirty = false;

function applyGroove() {
  const accent = Number($("groove-accent").value) / 100, jitter = Number($("groove-jitter").value) / 100;
  const some = notes.some((n) => selection.has(keyOf(n)));
  for (const note of notes) {
    const key = keyOf(note);
    if (some && !selection.has(key)) continue;
    let entry = grooveBase.get(`${shown}:${key}`);
    if (!entry || entry.set !== note[4]) grooveBase.set(`${shown}:${key}`, entry = { from: note[4] });  // 手で直した音は、そこを基準に
    const next = clampVelocity(entry.from + accentOf(focus.from + note[1], note[0], drumRoll) * accent * 30
      + noise(grooveSeed, key) * jitter * 15);
    grooveDirty ||= next !== note[4];
    note[4] = entry.set = next;
  }
  renderNotes();
}

// つまみを引いている間は見た目だけ。離した時に1回だけ送る(元に戻すのも1回)
function commitGroove() {
  holding = false;
  if (!grooveDirty) return;
  grooveDirty = false;
  sendNotes();
}

function buildGroove() {
  for (const [id, initial] of [["groove-accent", 50], ["groove-jitter", 30]]) {
    const slider = $(id);
    slider.value = load(id, initial);
    const fill = () => slider.style.setProperty("--filled", `${slider.value}%`);
    fill();
    slider.addEventListener("input", () => { holding = true; fill(); store(id, Number(slider.value)); applyGroove(); });
    for (const done of ["change", "pointerup", "blur"]) slider.addEventListener(done, commitGroove);
    slider.addEventListener("change", () => slider.blur());  // 続けてスペースで再生できるように
  }
  $("groove-toggle").addEventListener("click", () => {
    const open = $("groove").hidden;
    $("groove").hidden = !open;
    $("groove-toggle").setAttribute("aria-pressed", String(open));
    grooveBase.clear();
    if (open) animate($("groove"), [{ opacity: 0, translate: "0 -0.4rem" }, { opacity: 1, translate: "0 0" }], 120);
  });
  $("groove-again").addEventListener("click", () => {
    grooveSeed++;
    applyGroove();
    commitGroove();
    $("groove-again").blur();
  });
}
buildGroove();
