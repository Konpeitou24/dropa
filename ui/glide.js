"use strict";

// フォーカスの横移動。盤の線・音・小節の番号・コードがまとめて流れて、見ている場所が移ったと分かるようにする
function copyView() {
  return [$("grid-lines"), $("notes")].map((layer) => {
    const copy = layer.cloneNode(true);
    copy.removeAttribute("id");
    copy.className = "old-view";
    return copy;
  });
}

// side: 移った向き(右が 1)。流れる距離は移った分だけ(遠くへ移っても、盤の幅まで)
function panView(copies, side, beats) {
  const width = $("grid").offsetWidth, scroller = $("roll-scroll"), time = 280;
  const from = side * Math.min(width, (beats * width) / rollLength());
  for (const node of $("notes").children) node.getAnimations().forEach((a) => a.cancel());  // 1音ずつは弾ませない
  // はみ出した分で、横のスクロールバーが一瞬出ないようにする
  const fits = scroller.scrollWidth <= scroller.clientWidth;
  if (fits) scroller.style.overflowX = "hidden";
  for (const layer of document.querySelectorAll(".old-view")) layer.remove();
  $("notes").before(...copies);
  for (const copy of copies) {
    animate(copy, [{ translate: "0px", opacity: 1 }, { translate: `${-from}px`, opacity: 0 }], time)
      .finished.then(() => copy.remove(), () => copy.remove());
  }
  const layers = ["grid-lines", "notes", "peek-notes", "chords", "roll-ruler"].map($);
  for (const layer of [...layers, ...document.querySelectorAll(".aside-area > *")]) {
    animate(layer, [{ translate: `${from}px` }, { translate: "0px" }], time)
      .finished.then(() => { if (fits) scroller.style.overflowX = ""; }, () => {});
  }
}
