"use strict";

// 打ち込みの区切り(スナップ)と、表に引く線の細かさ。ピアノロールの上の帯で、押すたびに切り替える
const kGridSteps = [1, 0.5, 0.25, 0.125];  // 拍。1/4、1/8、1/16、1/32
let snapStep = 0.25, gridStep = 0.25, gridLinked = true;

(() => {
  try {
    const saved = JSON.parse(localStorage.getItem("gridSize"));
    if (kGridSteps.includes(saved?.snap) && kGridSteps.includes(saved?.grid)) {
      snapStep = saved.snap;
      gridStep = saved.grid;
      gridLinked = !!saved.linked;
    }
  } catch { /* 読めない時は 1/16 のまま */ }
  const link = $("grid-link");
  const show = () => {
    $("snap-size").querySelector("b").textContent = `1/${4 / snapStep}`;
    $("grid-size").querySelector("b").textContent = `1/${4 / gridStep}`;
    link.setAttribute("aria-pressed", String(gridLinked));
  };
  const keep = (redraw) => {
    show();
    try { localStorage.setItem("gridSize", JSON.stringify({ snap: snapStep, grid: gridStep, linked: gridLinked })); } catch { /* 覚えられなくても使える */ }
    if (redraw && rollOpen()) renderRoll();
  };
  // 押す・下へ回す: 細かく / 右で押す・上へ回す: 粗く
  const turn = (which, way) => {
    const at = kGridSteps.indexOf(which === "snap" ? snapStep : gridStep);
    const next = kGridSteps[(at + way + kGridSteps.length) % kGridSteps.length];
    if (which === "snap" || gridLinked) snapStep = next;
    if (which === "grid" || gridLinked) gridStep = next;
    keep(true);
  };
  for (const which of ["snap", "grid"]) {
    const node = $(`${which}-size`);
    // 右端の上下の矢印。上で粗く、下で細かく
    node.append(element("i", "up"), element("i", "down"));
    node.addEventListener("click", (event) => turn(which, event.target.closest(".up") ? -1 : 1));
    node.addEventListener("contextmenu", (event) => { event.preventDefault(); turn(which, -1); });
    node.addEventListener("wheel", (event) => { event.preventDefault(); turn(which, event.deltaY > 0 ? 1 : -1); }, { passive: false });
  }
  link.addEventListener("click", () => {
    gridLinked = !gridLinked;
    if (gridLinked) gridStep = snapStep;  // そろえる時は、区切りの方に合わせる
    keep(true);
  });
  show();
})();
