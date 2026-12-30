"use strict";

// 押してから離すまでの移動量を知らせる。moved は少しでも動かしたら true
function drag(node, event, onMove, onEnd) {
  const x = event.clientX, y = event.clientY;
  let moved = false;
  node.setPointerCapture(event.pointerId);
  const move = (e) => {
    const dx = e.clientX - x, dy = e.clientY - y;
    moved ||= Math.abs(dx) > 3 || Math.abs(dy) > 3;
    if (moved) onMove(dx, dy, e);
  };
  const end = () => {
    node.removeEventListener("pointermove", move);
    node.removeEventListener("pointerup", end);
    node.removeEventListener("pointercancel", end);
    node.removeEventListener("lostpointercapture", end);
    onEnd(moved);
  };
  node.addEventListener("pointermove", move);
  node.addEventListener("pointerup", end);
  node.addEventListener("pointercancel", end);
  node.addEventListener("lostpointercapture", end);  // 離した合図が来ない時も、必ず終わらせる
}

const svgElement = (tag, attributes) => {
  const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
  for (const [key, value] of Object.entries(attributes)) node.setAttribute(key, value);
  return node;
};
