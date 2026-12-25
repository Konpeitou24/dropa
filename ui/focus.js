"use strict";

// フォーカス: タイムラインで選んだ範囲(小節単位)のノートを、下のピアノロールに出す。区画は作らない。
//   押す: その1小節 / 横に引く: 範囲を広げる
let focus = null;  // { track, from, to }  from と to は拍

const barStart = (beat) => Math.max(0, Math.floor(beat / 4) * 4);

function setFocus(track, from, to) {
  focus = { track, from, to };
  showFocus();
}

function clearFocus() {
  focus = null;
  showFocus();
}

// レーン上の選択範囲の表示を合わせる(描き直さずに動かせる)
function showFocus() {
  for (const item of $("tracks").children) {
    const box = item.querySelector(".focus");
    box.hidden = Number(item.dataset.id) !== focus?.track;
    if (box.hidden) continue;
    box.style.setProperty("--s", focus.from);
    box.style.setProperty("--l", focus.to - focus.from);
  }
}

function createLane(track) {
  const lane = element("div", "lane");
  const area = element("div", "area");
  const box = element("div", "focus");
  box.hidden = focus?.track !== track.id;
  if (!box.hidden) {
    box.style.setProperty("--s", focus.from);
    box.style.setProperty("--l", focus.to - focus.from);
  }
  area.append(box);

  // ノートの小さな表示。高さはそのトラックで使っている音域に合わせる
  const pitches = track.notes.map((n) => n[0]);
  const high = Math.max(...pitches) + 2, range = Math.max(12, high - Math.min(...pitches) + 2);
  for (const [pitch, start, length] of track.notes) {
    const mini = element("i", "mini");
    mini.style.setProperty("--s", start);
    mini.style.setProperty("--l", length);
    mini.style.top = `${((high - pitch) / range) * 100}%`;
    area.append(mini);
  }
  lane.append(area);

  lane.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    const rect = area.getBoundingClientRect();
    const count = $("ruler").childElementCount * 4;
    const first = Number($("ruler").dataset.first ?? 0) * 4;
    const beatAt = (x) => first + (Math.min(rect.width - 1, Math.max(0, x - rect.x)) / rect.width) * count;
    const anchor = barStart(beatAt(event.clientX));
    const pick = (x) => {
      const bar = barStart(beatAt(x));
      setFocus(track.id, Math.min(anchor, bar), Math.max(anchor, bar) + 4);
    };
    pick(event.clientX);
    const x = event.clientX;
    drag(lane, event, (dx) => pick(x + dx), () => openRoll());
  });
  return lane;
}
