"use strict";

// 説明の吹き出し。OS 標準の見た目にならないように、title を引き取って自分で出す
const tip = { node: element("div", null), owner: null, timer: 0 };
tip.node.id = "tooltip";
tip.node.setAttribute("role", "tooltip");
tip.node.hidden = true;
document.body.append(tip.node);

function hideTip() {
  clearTimeout(tip.timer);
  tip.owner = null;
  tip.node.hidden = true;
}

function placeTip() {
  const owner = tip.owner;
  if (!owner?.isConnected) return hideTip();
  tip.node.textContent = owner.dataset.tip;
  tip.node.hidden = false;
  const box = owner.getBoundingClientRect(), own = tip.node.getBoundingClientRect(), gap = 6;
  const left = Math.min(Math.max(gap, box.x + box.width / 2 - own.width / 2), innerWidth - own.width - gap);
  // 下に出して、入らなければ上へ。部品からはみ出して書いてある数値などは隠さない
  const rects = [box, ...[...owner.children].map((child) => child.getBoundingClientRect()).filter((r) => r.height)];
  const above = Math.min(...rects.map((r) => r.top)), below = Math.max(...rects.map((r) => r.bottom));
  const top = below + gap + own.height <= innerHeight ? below + gap : above - own.height - gap;
  tip.node.style.left = `${left}px`;
  tip.node.style.top = `${Math.max(gap, top)}px`;
}

// 画面の処理は今まで通り title を書けばよい。ここで data-tip に移す
function takeTitle(node) {
  if (!node.title) return;
  node.dataset.tip = node.title;
  if (!node.textContent.trim() && !node.hasAttribute("aria-label")) node.setAttribute("aria-label", node.title);
  node.removeAttribute("title");
}

document.addEventListener("pointerover", (event) => {
  const owner = event.target.closest?.("[title], [data-tip]");
  if (owner) takeTitle(owner);
  if (owner === tip.owner) return;
  hideTip();
  if (!owner?.dataset.tip || event.buttons) return;
  tip.owner = owner;
  tip.timer = setTimeout(placeTip, 450);
});
for (const name of ["pointerdown", "keydown", "wheel", "blur"]) addEventListener(name, hideTip, true);
document.documentElement.addEventListener("pointerleave", hideTip);
