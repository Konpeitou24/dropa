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
  // キーで呼べる操作は、薄い区切りの右にキーを並べる
  const keys = (owner.dataset.keys ?? "").split(" ").filter(Boolean);
  const row = element("span", "tip-keys");
  row.append(...keys.map((key) => element("kbd", null, key)));
  tip.node.replaceChildren(element("span", null, owner.dataset.tip), ...(keys.length ? [row] : []));
  tip.node.hidden = false;
  const own = tip.node.getBoundingClientRect(), gap = 6;
  // 部品ではなくカーソルを基準に、すぐ上へ。画面の上端で入らない時は、矢印のすぐ下へ
  const above = tip.y - gap - own.height;
  tip.node.style.left = `${Math.min(Math.max(gap, tip.x - own.width / 2), innerWidth - own.width - gap)}px`;
  tip.node.style.top = `${above >= 2 ? above : tip.y + 22}px`;
}

// 画面の処理は今まで通り title を書けばよい。ここで data-tip に移す
function takeTitle(node) {
  if (!node.title) return;
  node.dataset.tip = node.title;
  if (!node.textContent.trim() && !node.hasAttribute("aria-label")) node.setAttribute("aria-label", node.title);
  node.removeAttribute("title");
}

document.addEventListener("pointermove", (event) => Object.assign(tip, { x: event.clientX, y: event.clientY }), { passive: true });
document.addEventListener("pointerover", (event) => {
  const owner = event.target.closest?.("[title], [data-tip]");
  if (owner) takeTitle(owner);
  if (owner === tip.owner) return;
  hideTip();
  if (!owner?.dataset.tip || event.buttons) return;
  Object.assign(tip, { owner, x: event.clientX, y: event.clientY });
  tip.timer = setTimeout(placeTip, 450);
});
for (const name of ["pointerdown", "keydown", "wheel", "blur"]) addEventListener(name, hideTip, true);
document.documentElement.addEventListener("pointerleave", hideTip);
