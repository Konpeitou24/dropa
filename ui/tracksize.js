"use strict";

// トラックの高さ。行の下の端を引くと全トラックがそろって変わる。ダブルクリックで元の高さに戻る
(() => {
  const list = $("tracks");
  const kLow = 2.6, kHigh = 9, kEdge = 6;  // rem と、掴める端の幅(px)。元の高さは見た目の CSS が持つ
  const rem = () => parseFloat(getComputedStyle(document.documentElement).fontSize);
  let height = 0;  // 0 は元の高さ
  const apply = (next) => {
    height = next && Math.max(kLow, Math.min(kHigh, next));
    if (height) list.style.setProperty("--track-h", `${height}rem`);
    else list.style.removeProperty("--track-h");
  };
  try {
    const saved = Number(localStorage.getItem("trackHeight"));
    if (saved) apply(saved);
  } catch { /* 読めない時は元の高さ */ }
  const keep = () => {
    try { localStorage.setItem("trackHeight", String(height)); } catch { /* 覚えられなくても使える */ }
  };
  // 押した所が行の下の端なら、その行
  const edgeOf = (event) => {
    const item = document.elementFromPoint(event.clientX, event.clientY)?.closest(".track");  // 掴んだ後の知らせは一覧に届くので、位置から調べる
    return item && event.clientY >= item.getBoundingClientRect().bottom - kEdge ? item : null;
  };

  list.addEventListener("pointerdown", (event) => {
    const item = event.button === 0 && edgeOf(event);
    if (!item) return;
    event.preventDefault();
    event.stopPropagation();  // 選択や範囲の操作にはしない
    const rows = [...list.querySelectorAll(".track:not(.leaving)")];
    const at = rows.indexOf(item) + 1, start = item.offsetHeight / rem(), top = item.getBoundingClientRect().bottom;
    list.classList.add("settling");  // 引いている間は、行を滑らせない
    // 掴んだ行の下の端が指についてくるように、上にある行の数で割る
    drag(list, event, (dx, dy) => {
      apply(start + dy / at / rem());
      list.scrollTop += item.getBoundingClientRect().bottom - (top + dy);
    }, () => {
      list.classList.remove("settling");
      keep();
    });
  }, true);
  list.addEventListener("dblclick", (event) => {
    if (!edgeOf(event)) return;
    event.stopPropagation();
    apply(0);
    keep();
  }, true);
})();
