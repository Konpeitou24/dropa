"use strict";

// タブの「選んでいる印」を動かす。一覧の aria-selected を変えるだけで、印がそこへ滑る。
function moveMark(list) {
  const selected = list.querySelector('[aria-selected="true"]');
  const width = selected?.offsetWidth ?? 0;
  // 隠れていた一覧が出た時は、左端から走らせず、最初から正しい場所に置く
  list.classList.toggle("slides", width > 0 && parseFloat(list.style.getPropertyValue("--mark-w")) > 0);
  if (!width) return list.style.setProperty("--mark-w", "0px");
  list.style.setProperty("--mark-x", `${selected.offsetLeft}px`);
  list.style.setProperty("--mark-w", `${width}px`);
}

for (const list of document.querySelectorAll('[role="tablist"]')) {
  new MutationObserver(() => moveMark(list)).observe(list, { subtree: true, attributeFilter: ["aria-selected", "hidden"] });
  // 文字の大きさや画面の幅が変わった時も、印を合わせ直す
  const sizes = new ResizeObserver(() => moveMark(list));
  for (const node of [list, ...list.children]) sizes.observe(node);
  moveMark(list);
}
