"use strict";

// ホイール(中ボタン)を押したまま引くと、画面を掴んで動かせる
function panTargets(node, clientY) {
  if (node.closest("#arrange")) return { time: true, y: $("tracks") };
  if (node.closest("#tune")) return {};  // 音程の欄は、自分で動かす
  if (node.closest("#roll")) return { x: $("roll-scroll"), y: splitPane(clientY) ?? $("roll-scroll") };
  // その他は、実際にはみ出している一番近い親
  const scrollable = (axis, size) => {
    for (let at = node; at; at = at.parentElement) {
      if (at[`scroll${size}`] > at[`client${size}`] && /auto|scroll/.test(getComputedStyle(at)[axis])) return at;
    }
    return null;
  };
  return { x: scrollable("overflowX", "Width"), y: scrollable("overflowY", "Height") };
}

// ピアノロールを引く速さ(%)。100 で手の動きと同じ
let panSpeed = load("panSpeed", 50);
$("pan-speed").value = panSpeed;
$("pan-speed").addEventListener("input", () => store("panSpeed", (panSpeed = Number($("pan-speed").value))));
// 端を引いて隣の小節へ移る時の移りやすさ(%)。100 なら手を 96px、50 なら 192px 引くと移る
let panPull = load("panPull", 50);
$("pan-pull").value = panPull;
$("pan-pull").addEventListener("input", () => store("panPull", (panPull = Number($("pan-pull").value))));

// ブラウザ標準の自動スクロール(丸い印)は出さない
document.addEventListener("mousedown", (event) => { if (event.button === 1) event.preventDefault(); }, true);

document.addEventListener("pointerdown", (event) => {
  if (event.button !== 1 || !(event.target instanceof Element)) return;
  const { time, x, y } = panTargets(event.target, event.clientY);
  const start = { x: event.clientX, y: event.clientY, left: x?.scrollLeft, top: y?.scrollTop, bar: viewBar };
  const roll = x && event.target.closest("#roll") && focus ? { x: start.x, left: start.left } : null;
  const speed = event.target.closest("#roll") ? panSpeed / 100 : 1;
  // 引き切る長さは手の長さで決める。速さを掛けてあるのは、中身の動きの単位に直すため
  if (roll) roll.bar = (kPullBar * 100 / panPull) * speed;
  const move = (next) => {
    if (!(next.buttons & 4)) return end();
    const dx = (next.clientX - start.x) * speed, dy = (next.clientY - start.y) * speed, at = start.x + dx;
    if (roll && following && Math.abs(dx) > 8 && Math.abs(dx) > Math.abs(dy)) {
      holdView();
      Object.assign(roll, { x: at, left: x.scrollLeft });
    }
    if (roll && !following) panRoll(roll, at, x);
    else if (roll) return;
    else if (x) x.scrollLeft = start.left - dx;
    if (y) y.scrollTop = start.top - dy;
    if (time) panTimeline(start.bar, dx);
  };
  const end = () => {
    document.body.classList.remove("panning");
    if (roll) dropPull(true);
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

// ピアノロールの横送り。端より先は、ゴムのように引っぱる手応えを出し、引き切ると1小節ずつフォーカスが移る
const kPullBar = 96;    // 移りやすさ 100 の時に、引き切るまでの長さ(px)
const kPullGive = 56;   // 中身がついてくる幅の上限(px)

function panRoll(from, at, scroller) {
  const max = scroller.scrollWidth - scroller.clientWidth;
  const wanted = from.left - (at - from.x), left = Math.max(0, Math.min(max, wanted));
  scroller.scrollLeft = left;
  const over = wanted - left;  // 正: 右の端を引いている
  const next = Math.max(0, focus.from + Math.sign(over) * 4);
  if (Math.abs(over) < from.bar || next === focus.from) return showPull(over, scroller, from.bar);
  dropPull(false);
  setFocus(focus.track, next, next + focus.to - focus.from);
  openRoll();
  from.x = at;
  from.left = over > 0 ? 0 : scroller.scrollWidth - scroller.clientWidth;
}

function showPull(over, scroller, bar) {
  if (!over) return dropPull(false);
  const amount = Math.abs(over), right = over > 0;
  const shift = kPullGive * (1 - Math.exp(-amount / bar));
  const roll = $("roll");
  roll.classList.remove("springing");
  roll.classList.add("pulling");
  roll.style.setProperty("--pull", `${right ? -shift : shift}px`);
  let glow = $("pull-glow");
  if (!glow) {
    glow = element("div");
    glow.id = "pull-glow";
    $("roll").append(glow);
  }
  const view = scroller.getBoundingClientRect(), box = $("roll").getBoundingClientRect();
  glow.className = right ? "right" : "left";
  glow.style.top = `${view.top - box.top}px`;
  glow.style.height = `${scroller.clientHeight}px`;
  glow.style.left = `${view.left - box.left + (right ? scroller.clientWidth : $("keys").offsetWidth)}px`;
  glow.style.setProperty("--reach", Math.min(1, amount / bar));
}

// 手を離した(spring)時は跳ね返り、引き切った時はその場で戻す
function dropPull(spring) {
  const roll = $("roll"), glow = $("pull-glow");
  if (glow) glow.style.setProperty("--reach", 0);
  if (!roll.classList.contains("pulling")) return;
  const done = () => { roll.classList.remove("pulling", "springing"); roll.style.removeProperty("--pull"); };
  if (!spring) return done();
  roll.classList.add("springing");
  roll.style.setProperty("--pull", "0px");
  setTimeout(() => { if (roll.classList.contains("springing")) done(); }, 320);
}

// 上の一覧の横送り。Shift+ホイール(割り当ては変えられる)か、タッチパッドの横の動き。右へはいくらでも行ける
$("arrange").addEventListener("wheel", (event) => {
  const byKey = wheelAction(wheelChord(event)) === "wheel.scrollX";
  const sideways = !event.ctrlKey && Math.abs(event.deltaX) > Math.abs(event.deltaY);
  if (!byKey && !sideways) return;
  event.preventDefault();
  event.stopPropagation();
  panTimeline(viewBar, -(byKey ? event.deltaY || event.deltaX : event.deltaX));
}, { passive: false, capture: true });
