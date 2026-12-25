"use strict";

// 右下の通知。クリックは下へ素通りする。
// 表示時間は文字数で変える。1.5秒でも長く感じるので、それを上限にする
const kToastBase = 500, kToastPerChar = 60, kToastMax = 1500, kToastLimit = 3;

const toastDuration = (text) => Math.min(kToastMax, kToastBase + kToastPerChar * [...text].length);

function notify(key, failed = false) {
  const text = t(key);
  const box = $("toasts");
  // 同じ通知は積まずに出し直す(Ctrl+S の連打など)
  for (const old of [...box.children]) if (old.textContent === text) old.remove();
  const toast = element("div", failed ? "toast failed" : "toast", text);
  box.append(toast);
  while (box.childElementCount > kToastLimit) box.firstElementChild.remove();
  setTimeout(() => {
    toast.classList.add("leave");
    setTimeout(() => toast.remove(), 150);  // 消える動きの分
  }, toastDuration(text));
}

// 画面側の思わぬ失敗も、黙って止まらずに知らせる(続けて起きても3秒に1回)
let reportedAt = -Infinity;
function reportFailure() {
  if (performance.now() - reportedAt < 3000) return;
  reportedAt = performance.now();
  notify("error.unexpected", true);
}
window.addEventListener("error", reportFailure);
window.addEventListener("unhandledrejection", reportFailure);
