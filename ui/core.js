"use strict";

// 画面は「命令を送る」「届いた状態を描く」だけ。曲のデータは C++ 側が持つ。
const host = window.chrome?.webview;
const send = (message) => host?.postMessage(typeof message === "string" ? message : JSON.stringify(message));
const $ = (id) => document.getElementById(id);

// 文言はキーで引く。見つからないキーはそのまま出して気づけるようにする
function t(key, ...values) {
  const text = window.LANG[key] ?? key;
  return text.replace(/\{(\d+)\}/g, (_, i) => values[i]);
}

function applyLanguage() {
  for (const node of document.querySelectorAll("[data-i18n]")) node.textContent = t(node.dataset.i18n);
  for (const node of document.querySelectorAll("[data-i18n-title]")) node.title = t(node.dataset.i18nTitle);
  for (const node of document.querySelectorAll("[data-i18n-placeholder]")) node.placeholder = t(node.dataset.i18nPlaceholder);
  for (const node of document.querySelectorAll("[data-i18n-label]")) node.setAttribute("aria-label", t(node.dataset.i18nLabel));
}

let project = null;
let folder = null;
let places = [];
let knownIds = new Set();

// ---- 小さな道具 ----
function element(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined) node.textContent = text;
  return node;
}

// 変えた値を元に戻すボタン。下の部品には知らせない
function resetButton(run) {
  const button = element("button", "undo");
  button.type = "button";
  button.title = t("value.reset");
  button.append(icon("reset"));
  for (const type of ["pointerdown", "dblclick"]) button.addEventListener(type, (event) => event.stopPropagation());
  button.addEventListener("click", (event) => { event.preventDefault(); event.stopPropagation(); run(); });
  return button;
}

function icon(name) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  const use = document.createElementNS("http://www.w3.org/2000/svg", "use");
  use.setAttribute("href", `#i-${name}`);
  svg.append(use);
  return svg;
}

function appIcon() {
  const image = element("img", "app-icon");
  image.src = "icon.svg";
  image.alt = "";
  return image;
}

function row(iconName, label, onClick, className = "") {
  const button = element("button", `row ${className}`);
  button.type = "button";
  button.title = label;
  // Dropa のアイコンはグラデーションと影を持つので、画像として表示する
  const mark = iconName === "dropa" || iconName === "song" ? appIcon() : icon(iconName);
  button.append(mark, element("span", "", label));
  button.addEventListener("click", onClick);
  return button;
}

