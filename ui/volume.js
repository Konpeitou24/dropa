"use strict";

// トラックリストの音量。数字を長押し(またはそのまま引く)と、スライダーがその場に出る。
// つまみがマウスの位置に出るので、開いた瞬間に音量は変わらない。離すと確定する。
// トラックは縦向き。マスターは画面の一番下にあるので横向き(wide)
const kHoldMs = 220, kRailRem = 11, kEdge = 14;

function volumeButton(read, write, wide = false) {
  // 引く向きの座標。右と上が「大きく」
  const along = (event) => (wide ? event.clientX : -event.clientY);
  const button = element("button", "vol", gainText(read()));
  button.type = "button";
  if (wide) button.classList.add("wide");  // カーソルを、引く向きの矢印にする
  button.title = t("track.volume");
  const show = (gain) => { button.textContent = gainText(gain); };
  button.addEventListener("dblclick", () => { show(1); write(1, true); });  // +0.0 に戻す
  button.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.preventDefault();
    button.setPointerCapture(event.pointerId);
    const start = fromGain(read());
    let value = start, last = along(event), popup = null, fader = null, output = null, length = 0;
    const paint = () => {
      fader.style.setProperty("--v", value);
      output.textContent = gainText(toGain(value));
      show(toGain(value));
    };
    const open = () => {
      if (popup) return;
      popup = element("div", wide ? "volume-popup wide" : "volume-popup");
      fader = element("div", wide ? "fader wide held" : "fader held");
      fader.append(element("i", "rail"), element("i", "knob"));
      output = element("output", "db");
      popup.append(fader, output);
      document.body.append(popup);
      // 画面の端で入り切らない時は、つまみの位置は変えずに目盛りを詰める
      const rem = parseFloat(getComputedStyle(document.documentElement).fontSize);
      const full = kRailRem * rem;
      const at = Math.abs(last);
      const size = wide ? window.innerWidth : window.innerHeight;
      // 縦は上端が最大、横は右端が最大
      const before = wide ? value : 1 - value;
      length = Math.max(full / 3, Math.min(full,
        (at - kEdge) / Math.max(0.001, before), (size - kEdge - at) / Math.max(0.001, 1 - before)));
      fader.style[wide ? "width" : "height"] = `${length}px`;
      paint();  // 数字を入れてから、全体の大きさを測る
      const box = button.getBoundingClientRect();
      const fit = (place, space) => `${Math.max(4, Math.min(place, space - 4))}px`;
      if (wide) {
        popup.style.left = fit(at - before * length - fader.offsetLeft, window.innerWidth - popup.offsetWidth);
        popup.style.top = fit(box.y + box.height / 2 - popup.offsetHeight / 2, window.innerHeight - popup.offsetHeight);
      } else {
        popup.style.left = `${box.x + box.width / 2}px`;
        popup.style.top = fit(at - before * length - fader.offsetTop, window.innerHeight - popup.offsetHeight);
      }
      // つまみの所から、小さい状態でしゅっと広がる。縦は translateX(-50%) の分、横の基準が 0 になる
      const originX = wide ? `${fader.offsetLeft + value * length}px` : "0px";
      const originY = wide ? "50%" : `${fader.offsetTop + (1 - value) * length}px`;
      popup.style.transformOrigin = `${originX} ${originY}`;
      animate(popup, [{ scale: 0.25, opacity: 0 }, { scale: 1, opacity: 1 }], 220);
    };
    const hold = setTimeout(open, kHoldMs);
    const move = (next) => {
      if (!popup && Math.abs(along(next) - along(event)) <= 3) return;
      open();
      // Shift中は細かく
      value = Math.min(1, Math.max(0, value + ((along(next) - last) / length) * (next.shiftKey ? 0.25 : 1)));
      last = along(next);
      paint();
      write(toGain(value), false);
    };
    const end = () => {
      clearTimeout(hold);
      button.removeEventListener("pointermove", move);
      button.removeEventListener("pointerup", end);
      button.removeEventListener("pointercancel", end);
      popup?.remove();
      if (value !== start) write(toGain(value), true);
    };
    button.addEventListener("pointermove", move);
    button.addEventListener("pointerup", end);
    button.addEventListener("pointercancel", end);
  });
  return { node: button, show };
}

function trackVolume(id) {
  const find = () => project.tracks.find((track) => track.id === id);
  return volumeButton(() => find().volume, (volume, commit) => {
    const track = find();
    if (!track) return;
    track.volume = volume;
    const { pan, mute, solo } = track;
    send({ type: "setChannel", id, volume, pan, mute, solo, commit });
  });
}

// マスターの数字も同じ操作にする
const masterVolume = volumeButton(() => project?.master ?? 1, (volume, commit) => {
  if (!project) return;
  project.master = volume;
  renderMaster();  // ミキサーの列も合わせる
  send({ type: "setMaster", volume, commit });
}, true);
masterStrip.rowDb.replaceWith(masterStrip.rowDb = masterVolume.node);
