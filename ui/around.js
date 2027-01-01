"use strict";

// 盤の横に余裕がある時、フォーカスの前後の音を薄く見せる(見るだけ。編集はその小節をフォーカスする)
// 下の欄(ギター)は段の番号が別なので、lower で分けて作る
function sideNotes(track, low, high, lower = false) {
  const beats = high - low;
  const nodes = [];
  const dense = $("grid").offsetWidth / rollLength() < 14;  // 大きく縮めた時は、拍の線を省いて小節の線だけ
  for (let beat = Math.ceil(low); beat < high; beat++) {
    if (dense && beat % 4 !== 0) continue;
    const line = element("i", beat % 4 === 0 ? "line bar-line" : "line beat-line");
    line.style.left = `${((beat - low) / beats) * 100}%`;
    nodes.push(line);
  }
  for (const [pitch, start, length, mark] of rollNotes(track)) {
    const shown = drumRoll && !mark ? kStep : length;
    const from = Math.max(low, start), to = Math.min(high, start + shown);
    if (to <= from || rowOf(pitch) < 0 || (!!track.guitar && rowOf(pitch) >= kMainRows) !== lower) continue;
    const node = element("i", "note aside");
    node.style.left = `${((from - low) / beats) * 100}%`;
    node.style.width = `${((to - from) / beats) * 100}%`;
    node.style.setProperty("--row", rowOf(pitch) - (lower ? kMainRows : 0));
    nodes.push(node);
  }
  return nodes;
}

function placeAround() {
  const track = rollOpen() && focus ? rollTrack() : null;
  if (!track) return;
  const scroller = $("roll-scroll"), width = $("grid").offsetWidth;
  const room = scroller.clientWidth - parseFloat(getComputedStyle(scroller).paddingRight) - $("keys").offsetWidth - width;
  const space = width && room > 8 ? Math.floor(room) - 1 : 0;
  const beatWidth = width / rollLength();
  const before = Math.floor(Math.min(space / 2, focus.from * beatWidth));  // 曲の頭より前は無い
  const after = space - before;
  $("roll").style.setProperty("--before", `${before}px`);
  $("roll").style.setProperty("--after", `${after}px`);
  $("aside-before").replaceChildren(...(before ? sideNotes(track, focus.from - before / beatWidth, focus.from) : []));
  $("aside-after").replaceChildren(...(after ? sideNotes(track, focus.to, focus.to + after / beatWidth) : []));
  if (track.guitar) {
    $("hand-before").replaceChildren(...(before ? sideNotes(track, focus.from - before / beatWidth, focus.from, true) : []));
    $("hand-after").replaceChildren(...(after ? sideNotes(track, focus.to, focus.to + after / beatWidth, true) : []));
  }
  placeChords();
}

// 横の薄い所を押すと、音は置かずに、そこが入るようにフォーカスを移す
function asidePress(event) {
  if (event.button === 1) return;
  event.stopPropagation();
  event.preventDefault();
  if (event.button === 2) return rightPress(event);  // 範囲選択は、フォーカスの外から引き始められる
  if (event.button !== 0) return;
  const box = $("grid").getBoundingClientRect();
  reachFocus(barStart(focus.from + ((event.clientX - box.x) / box.width) * rollLength()));
}
for (const id of ["aside-before", "aside-after"]) $(id).addEventListener("pointerdown", asidePress);
new ResizeObserver(() => placeAround()).observe($("roll-scroll"));
