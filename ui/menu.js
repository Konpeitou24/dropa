"use strict";

// 右クリックのメニュー(汎用)。items は { label, icon, hint, disabled, run } か "-"(区切り線)
let menu = null;

function closeMenu() {
  if (!menu) return false;
  const node = menu;
  menu = null;
  leave(node, [{ opacity: 1 }, { opacity: 0 }], 120);
  return true;
}

function openMenu(x, y, items) {
  closeMenu();
  const node = element("div", "menu");
  node.setAttribute("role", "menu");
  for (const item of items) {
    if (item === "-") { node.append(element("hr")); continue; }
    const button = element("button");
    button.type = "button";
    button.setAttribute("role", "menuitem");
    button.disabled = !!item.disabled;
    button.append(icon(item.icon), element("span", "label", item.label), element("span", "hint", item.hint ?? ""));
    button.addEventListener("click", () => { closeMenu(); item.run(); });
    node.append(button);
  }
  node.addEventListener("contextmenu", (event) => event.preventDefault());
  document.body.append(node);
  // 画面の端では、内側へ折り返す
  const { offsetWidth: width, offsetHeight: height } = node;
  node.style.left = `${Math.max(4, x + width > innerWidth - 4 ? x - width : x)}px`;
  node.style.top = `${Math.max(4, Math.min(y, innerHeight - height - 4))}px`;
  animate(node, [{ opacity: 0, transform: "scale(0.94)" }, { opacity: 1, transform: "none" }], 140);
  menu = node;
}

// 外を押す・Esc・窓の変化で閉じる
document.addEventListener("pointerdown", (event) => {
  if (!menu || menu.contains(event.target)) return;
  closeMenu();
  // 閉じるための左クリックで、ノートを置いてしまわない
  if (event.button === 0 && event.target.closest("#grid")) event.stopPropagation();
}, true);
document.addEventListener("keydown", (event) => {
  if (event.code !== "Escape" || !closeMenu()) return;
  event.stopPropagation();  // ピアノロールまで閉じない
  event.preventDefault();
}, true);
document.addEventListener("wheel", () => closeMenu(), { passive: true, capture: true });
window.addEventListener("resize", () => closeMenu());
window.addEventListener("blur", () => closeMenu());
