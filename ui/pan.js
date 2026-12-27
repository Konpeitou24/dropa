"use strict";

// ホイール(中ボタン)を押したまま引くと、画面を掴んで動かせる
function panTargets(node) {
  if (node.closest("#arrange")) return { time: true, y: $("tracks") };
  if (node.closest("#roll")) return { x: $("roll-scroll"), y: $("roll-scroll") };
  // その他は、実際にはみ出している一番近い親
  const scrollable = (axis, size) => {
    for (let at = node; at; at = at.parentElement) {
      if (at[`scroll${size}`] > at[`client${size}`] && /auto|scroll/.test(getComputedStyle(at)[axis])) return at;
    }
    return null;
  };
  return { x: scrollable("overflowX", "Width"), y: scrollable("overflowY", "Height") };
}

// ブラウザ標準の自動スクロール(丸い印)は出さない
document.addEventListener("mousedown", (event) => { if (event.button === 1) event.preventDefault(); }, true);

document.addEventListener("pointerdown", (event) => {
  if (event.button !== 1 || !(event.target instanceof Element)) return;
  const { time, x, y } = panTargets(event.target);
  const start = { x: event.clientX, y: event.clientY, left: x?.scrollLeft, top: y?.scrollTop, bar: viewBar };
  const move = (next) => {
    if (!(next.buttons & 4)) return end();
    const dx = next.clientX - start.x, dy = next.clientY - start.y;
    if (x) x.scrollLeft = start.left - dx;
    if (y) y.scrollTop = start.top - dy;
    if (time) panTimeline(start.bar, dx);
  };
  const end = () => {
    document.body.classList.remove("panning");
    window.removeEventListener("pointermove", move);
    window.removeEventListener("pointerup", end);
    window.removeEventListener("pointercancel", end);
    window.removeEventListener("blur", end);
  };
  document.body.classList.add("panning");
  window.addEventListener("pointermove", move);
  window.addEventListener("pointerup", end);
  window.addEventListener("pointercancel", end);
  window.addEventListener("blur", end);
}, true);

// 上の一覧の横送り。Shift+ホイール(割り当ては変えられる)か、タッチパッドの横の動き。右へはいくらでも行ける
$("arrange").addEventListener("wheel", (event) => {
  const byKey = wheelAction(wheelChord(event)) === "wheel.scrollX";
  const sideways = !event.ctrlKey && Math.abs(event.deltaX) > Math.abs(event.deltaY);
  if (!byKey && !sideways) return;
  event.preventDefault();
  event.stopPropagation();
  panTimeline(viewBar, -(byKey ? event.deltaY || event.deltaX : event.deltaX));
}, { passive: false, capture: true });
