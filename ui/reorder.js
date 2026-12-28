"use strict";

// トラックの並べ替え: 左端の持ち手(番号の欄)を左ボタンで掴んで上下に引く。
// 隣の行との境を半分越えるたびに、行そのものが入れ替わる(手には付いてこない)。Esc でやめる
const kReorderStart = 4, kScrollEdge = 24, kScrollSpeed = 8;

function startReorder(event) {
  const grip = event.target.closest(".track-grip");
  if (event.button !== 0 || !grip) return;
  const list = $("tracks"), item = grip.closest(".track");
  const rows = [...list.querySelectorAll(".track:not(.leaving)")];
  const from = rows.indexOf(item);
  if (from < 0 || rows.length < 2 || event.ctrlKey || event.shiftKey) return;
  // まとめて選んだ行を掴んだら、まとめて運ぶ
  const picked = (row) => pickedTracks.has(Number(row.dataset.id));
  const group = picked(item) ? rows.filter(picked) : [item];
  const others = rows.filter((row) => !group.includes(row));
  const home = rows.slice(0, from).filter((row) => !group.includes(row)).length;  // 掴んだ行より上の、残る行の数
  const orderAt = (at) => [...others.slice(0, at), ...group, ...others.slice(at)];

  const startY = event.clientY, startScroll = list.scrollTop;
  let pointerY = startY, to = home, step = 0, carrying = false, frame = 0;

  const place = () => {
    const shift = pointerY - startY + list.scrollTop - startScroll;
    to = Math.max(0, Math.min(others.length, home + Math.round(shift / step)));
    const order = orderAt(to);
    rows.forEach((row, i) => {
      const move = (order.indexOf(row) - i) * step;
      row.style.transform = move ? `translateY(${move}px)` : "";
    });
  };
  // 一覧の端に寄せている間は、自動で送る
  const scroll = () => {
    const box = list.getBoundingClientRect();
    const direction = pointerY < box.top + kScrollEdge ? -1 : pointerY > box.bottom - kScrollEdge ? 1 : 0;
    if (direction) {
      const before = list.scrollTop;
      list.scrollTop += direction * kScrollSpeed;
      if (list.scrollTop !== before) place();
    }
    frame = requestAnimationFrame(scroll);
  };
  const begin = () => {
    step = rows[1].offsetTop - rows[0].offsetTop;
    carrying = true;
    rows.forEach((row) => row.classList.remove("new"));
    for (const row of group) row.classList.add("carried");
    document.body.classList.add("reordering");
    frame = requestAnimationFrame(scroll);
  };
  const move = (e) => {
    pointerY = e.clientY;
    if (!carrying) {
      if (Math.abs(pointerY - startY) < kReorderStart) return;
      begin();
    }
    place();
  };
  const finish = (commit) => {
    document.removeEventListener("pointermove", move);
    document.removeEventListener("pointerup", up);
    document.removeEventListener("pointercancel", cancel);
    document.removeEventListener("keydown", key, true);
    window.removeEventListener("blur", cancel);
    if (!carrying) return;  // 引いていない = ただのクリック
    cancelAnimationFrame(frame);
    document.body.classList.remove("reordering");
    for (const row of group) row.classList.remove("carried");
    list.classList.add("settling");  // 並びを入れ替える瞬間は、滑らせない
    rows.forEach((row) => { row.style.transform = ""; });
    const order = orderAt(to);
    if (commit && order.some((row, i) => row !== rows[i]) && group.every((row) => row.isConnected)) {
      for (const row of order) list.append(row);
      const ids = group.map((row) => Number(row.dataset.id));
      send(ids.length > 1 ? { type: "moveTracks", ids, to } : { type: "moveTrack", id: ids[0], to });
    }
    void list.offsetHeight;
    list.classList.remove("settling");
  };
  const up = () => finish(true);
  const cancel = () => finish(false);
  const key = (e) => {
    if (e.key !== "Escape" || !carrying) return;
    e.preventDefault();
    e.stopPropagation();
    finish(false);
  };
  document.addEventListener("pointermove", move);
  document.addEventListener("pointerup", up);
  document.addEventListener("pointercancel", cancel);
  document.addEventListener("keydown", key, true);
  window.addEventListener("blur", cancel);
}

// 持ち手。トラックの行を作る側(tracks.js)が名前の欄の左端に置く
function reorderGrip() {
  const grip = element("span", "track-grip");
  grip.title = t("track.move");
  grip.append(icon("updown"));
  return grip;
}

$("tracks").addEventListener("pointerdown", startReorder);
