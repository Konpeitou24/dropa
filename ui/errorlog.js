"use strict";

// 画面側のエラーを C++ 側の記録(logs/error.log)へ送る。読み込み中の失敗も拾うため、最初に読み込む
let errorsLogged = 0;
function logError(detail) {
  if (errorsLogged++ >= 50) return;  // 同じ失敗が続いても、記録を埋め尽くさない
  window.chrome?.webview?.postMessage(JSON.stringify({ type: "logError", detail: String(detail).slice(0, 2000) }));
}
window.addEventListener("error", (event) =>
  logError(`${event.message} (${event.filename}:${event.lineno}:${event.colno}) ${event.error?.stack ?? ""}`));
window.addEventListener("unhandledrejection", (event) => logError(event.reason?.stack ?? event.reason));
