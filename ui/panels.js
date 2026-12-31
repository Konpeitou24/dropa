"use strict";

// 境目を引いて大きさを変える。トラックリストの幅と、ピアノロールの高さ。ダブルクリックで元に戻す
const remSize = () => parseFloat(getComputedStyle(document.documentElement).fontSize);
const clamp = (value, low, high) => Math.min(high, Math.max(low, value));
const kMinHead = 13;  // rem。これより狭いと中身が重なる
let headWidth = Math.max(kMinHead, load("headWidth", 13.5));
let rollShare = load("rollShare", 0.58);  // 画面の高さに対する割合
let guitarShare = load("guitarShare", 0.8);  // ギターは段が多いので、別に覚える
const guitarRoll = () => $("roll").classList.contains("guitar");

function applyPanels() {
  $("editor").style.setProperty("--head", `min(${headWidth}rem, 45vw)`);
  // 上のタイムラインとマスターが残る高さまで
  $("editor").style.setProperty("--roll-h", `min(${rollShare * 100}%, 100% - 9rem)`);
  $("editor").style.setProperty("--guitar-h", `min(${guitarShare * 100}%, 100% - 9rem)`);
}

function grip(node, measure, onDrag, reset, key, value) {
  node.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.preventDefault();
    event.stopPropagation();
    const start = measure();
    document.body.classList.add("resizing");
    node.classList.add("held");
    drag(node, event, (dx, dy) => { onDrag(start, dx, dy); applyPanels(); }, () => {
      document.body.classList.remove("resizing");
      node.classList.remove("held");
      store(key, value());
    });
  });
  node.addEventListener("dblclick", () => { reset(); applyPanels(); store(key, value()); });
}

grip($("head-grip"), () => $("lane-head").offsetWidth / remSize(),
  (start, dx) => { headWidth = clamp(start + dx / remSize(), kMinHead, 24); },
  () => { headWidth = 13.5; }, "headWidth", () => headWidth);
grip($("roll-grip"), () => $("roll").offsetHeight / $("editor").clientHeight,
  (start, dx, dy) => {
    const share = clamp(start - dy / $("editor").clientHeight, 0.25, 0.85);
    if (guitarRoll()) store("guitarShare", guitarShare = share);
    else rollShare = share;
  },
  () => { if (guitarRoll()) store("guitarShare", guitarShare = 0.8); else rollShare = 0.58; }, "rollShare", () => rollShare);
applyPanels();
