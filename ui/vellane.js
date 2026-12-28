"use strict";

// ベロシティの欄。ピアノロールの下に、ノートの始まりの位置へ棒を立てる。棒を上下に引くと強さが変わり、
// 横へなぞるとまとめて描ける。選んでいるノートがある時は、選んだ分だけが変わる
const velLane = element("div");
velLane.id = "vel-lane";
const velToggle = element("button", "vel-side");
velToggle.type = "button";
const velView = element("div", "vel-view");
const velBars = element("div", "vel-bars");
velView.append(velBars);
velLane.append(velToggle, velView);
$("roll-scroll").after(velLane);

function setVelLane(open) {
  velLane.classList.toggle("folded", !open);
  velToggle.setAttribute("aria-expanded", String(open));
  if (open) renderVelLane();
}

// 横の位置と幅は、上の盤にそろえる
function alignVelLane() {
  const grid = $("grid").getBoundingClientRect();
  velBars.style.left = `${grid.x - velView.getBoundingClientRect().x}px`;
  velBars.style.width = `${grid.width}px`;
}

function renderVelLane() {
  if (velLane.classList.contains("folded") || $("roll").hidden) return;
  alignVelLane();
  while (velBars.children.length > notes.length) velBars.lastChild.remove();
  notes.forEach((note, i) => {
    const bar = velBars.children[i] ?? velBars.appendChild(element("i"));
    bar.style.left = `${(note[1] / rollLength()) * 100}%`;
    bar.style.setProperty("--v", velOf(note[4]) / 127);
    bar.classList.toggle("selected", selection.has(keyOf(note)));
  });
}

function velLanePress(event) {
  if (event.button !== 0 || !notes.length) return;
  event.preventDefault();
  velView.setPointerCapture(event.pointerId);
  const origin = notes.map((note) => note[4]);
  const picked = notes.some((note) => selection.has(keyOf(note)));
  const tag = element("b", "vel-tag");
  velView.append(tag);
  holding = true;
  let last = null;
  const paint = (e) => {
    const box = velBars.getBoundingClientRect();
    const at = { x: e.clientX - box.x, v: clampVelocity(1 + ((box.bottom - e.clientY) / box.height) * 126) };
    const from = last ?? at;
    const low = Math.min(from.x, at.x) - 6, high = Math.max(from.x, at.x) + 6;
    notes.forEach((note, i) => {
      const x = (note[1] / rollLength()) * box.width;
      if (x < low || x > high || (picked && !selection.has(keyOf(note)))) return;
      const t = at.x === from.x ? 1 : Math.min(1, Math.max(0, (x - from.x) / (at.x - from.x)));
      note[4] = clampVelocity(from.v + (at.v - from.v) * t);
    });
    last = at;
    tag.textContent = at.v;
    tag.style.left = `${e.clientX - velView.getBoundingClientRect().x}px`;
    tag.style.top = "1.6rem";
    renderNotes();
  };
  const end = () => {
    holding = false;
    tag.remove();
    velView.removeEventListener("pointermove", paint);
    velView.removeEventListener("pointerup", end);
    velView.removeEventListener("pointercancel", end);
    if (notes.some((note, i) => note[4] !== origin[i])) sendNotes();
  };
  velView.addEventListener("pointermove", paint);
  velView.addEventListener("pointerup", end);
  velView.addEventListener("pointercancel", end);
  paint(event);
}

(() => {
  velToggle.append(element("span"), element("i", "fold"));
  velToggle.firstChild.textContent = t("vel.lane");
  velView.addEventListener("pointerdown", velLanePress);
  velToggle.addEventListener("click", () => {
    const open = velLane.classList.contains("folded");
    setVelLane(open);
    try { localStorage.setItem("velLane", open ? "1" : "0"); } catch { /* 覚えられなくても使える */ }
  });
  $("roll-scroll").addEventListener("scroll", () => { if (!velLane.classList.contains("folded")) alignVelLane(); });
  new ResizeObserver(() => renderVelLane()).observe($("grid"));
  let open = true;
  try { open = localStorage.getItem("velLane") !== "0"; } catch { /* 読めない時は開いておく */ }
  setVelLane(open);
})();
