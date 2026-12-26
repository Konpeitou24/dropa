"use strict";

// 動きの共通部品。画面の部品は作り直さずに使い回して、位置や大きさの変化を CSS でつなぐ。
const kEase = "cubic-bezier(0.16, 1, 0.3, 1)";  // 出だしが速く、すっと止まる
const kSpeed = 0.55;  // JS の動き全体の長さの倍率
const calm = window.matchMedia("(prefers-reduced-motion: reduce)");  // OS で動きを減らす設定

const animate = (node, frames, ms) => node.animate(frames, { duration: calm.matches ? 0 : ms * kSpeed, easing: kEase });

// 画面の切り替え。重ねた上の画面を、右から入れる(entering)か、右へ抜く。下の画面は残したまま
function turn(node, entering, done) {
  const frames = [{ transform: "translateX(100%)" }, { transform: "none" }];
  const moving = animate(node, entering ? frames : frames.reverse(), 320);
  let over = false;
  const settle = () => {
    if (over) return;
    over = true;
    moving.cancel();
    done();
  };
  moving.finished.then(settle, () => {});
  return settle;  // 途中で次の切り替えが来たら、すぐ終わらせる
}

// 消える動きを見せてから取り除く
function leave(node, frames, ms = 160) {
  node.classList.add("leaving");
  animate(node, frames, ms).finished.then(() => node.remove(), () => node.remove());
}

// 動きを付けずに位置を決める(現れる前に、前の場所から滑ってこないようにする)
function jump(node, apply) {
  node.style.transition = "none";
  apply();
  void node.offsetWidth;
  node.style.transition = "";
}

// いまある部品 nodes と、これから出したい値 wanted([a, b, c] の並び)を組にする。
// 同じ値 → 同じ部品。残りは、高さか位置が同じもの同士を組にする(元に戻す操作でも滑って動く)
function pairNodes(nodes, wanted) {
  const rest = new Set(nodes);
  const pairs = wanted.map(() => null);
  const match = (test) => wanted.forEach((value, i) => {
    if (pairs[i]) return;
    for (const node of rest) {
      if (test(node.value, value)) { pairs[i] = node; rest.delete(node); return; }
    }
  });
  match((a, b) => a[0] === b[0] && a[1] === b[1] && a[2] === b[2]);
  match((a, b) => a[0] === b[0] || a[1] === b[1]);
  return { pairs, rest };
}
