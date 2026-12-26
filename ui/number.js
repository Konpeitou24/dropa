"use strict";

// 数値の欄: 標準の上下ボタンは使わず、上下に引くかホイールで変える。押すだけなら入力できる。
// 引いている間は表示だけ変え、止まってから change で確定する(元に戻す履歴を1回分にする)
const kDragStart = 3, kPixelsPerStep = 4, kWheelSettle = 350;

function scrubNumber(input) {
  const limit = (value) => Math.min(Number(input.max || Infinity), Math.max(Number(input.min || -Infinity), Math.round(value)));
  const commit = () => input.dispatchEvent(new Event("change"));
  let settle = 0;

  input.addEventListener("wheel", (event) => {
    event.preventDefault();
    if (!event.deltaY) return;
    input.value = limit(Number(input.value) - Math.sign(event.deltaY) * (event.shiftKey ? 10 : 1));
    clearTimeout(settle);
    settle = setTimeout(commit, kWheelSettle);
  }, { passive: false });

  input.addEventListener("pointerdown", (event) => {
    if (event.button !== 0 || document.activeElement === input) return;  // 入力中は文字を選べるように
    event.preventDefault();
    const from = { y: event.clientY, value: Number(input.value) };
    let dragged = false;
    input.setPointerCapture(event.pointerId);
    const move = (e) => {
      dragged ||= Math.abs(e.clientY - from.y) > kDragStart;
      if (dragged) input.value = limit(from.value + (from.y - e.clientY) / kPixelsPerStep);
    };
    const end = (e) => {
      input.removeEventListener("pointermove", move);
      input.removeEventListener("pointerup", end);
      input.removeEventListener("pointercancel", end);
      if (e.type === "pointercancel") input.value = from.value;
      else if (!dragged) input.select();
      else if (Number(input.value) !== from.value) commit();
      if (!dragged && e.type === "pointerup") input.focus();
    };
    input.addEventListener("pointermove", move);
    input.addEventListener("pointerup", end);
    input.addEventListener("pointercancel", end);
  });
}

for (const input of document.querySelectorAll('input[type="number"]')) scrubNumber(input);
