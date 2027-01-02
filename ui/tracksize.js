"use strict";

// トラックの高さ。行の下の端を引くと、その行だけが変わる。ダブルクリックで元の高さに戻る
(() => {
  const list = $("tracks");
  const kLow = 2.6, kHigh = 9, kEdge = 6;  // rem と、掴める端の幅(px)。元の高さは見た目の CSS が持つ
  const rem = () => parseFloat(getComputedStyle(document.documentElement).fontSize);
  // 曲ごと・トラックごとに覚える
  let saved = {};
  try { saved = JSON.parse(localStorage.getItem("trackHeights")) ?? {}; } catch { /* 読めない時は元の高さ */ }
  const heights = () => saved[project?.path] ?? {};
  const apply = (item, next) => {
    const height = next && Math.max(kLow, Math.min(kHigh, next));
    if (height) item.style.setProperty("--track-h", `${height}rem`);
    else item.style.removeProperty("--track-h");
    return height;
  };
  const keep = (item, height) => {
    const own = { ...heights() };
    if (height) own[item.dataset.id] = height;
    else delete own[item.dataset.id];
    saved[project?.path] = own;
    try { localStorage.setItem("trackHeights", JSON.stringify(saved)); } catch { /* 覚えられなくても使える */ }
  };
  window.sizeTracks = () => {
    for (const item of list.querySelectorAll(".track:not(.leaving)")) apply(item, heights()[item.dataset.id]);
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
    let height = heights()[item.dataset.id];
    const start = item.offsetHeight / rem(), top = item.getBoundingClientRect().bottom;
    list.classList.add("settling");  // 引いている間は、行を滑らせない
    // 掴んだ行の下の端が指についてくるようにする
    drag(list, event, (dx, dy) => {
      height = apply(item, start + dy / rem());
      list.scrollTop += item.getBoundingClientRect().bottom - (top + dy);
    }, () => {
      list.classList.remove("settling");
      keep(item, height);
    });
  }, true);
  list.addEventListener("dblclick", (event) => {
    const item = edgeOf(event);
    if (!item) return;
    event.stopPropagation();
    apply(item, 0);
    keep(item, 0);
  }, true);
})();
