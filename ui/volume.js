"use strict";

// トラックリストの音量。数字を長押し(またはそのまま上下に引く)と、縦のスライダーがその場に出る。
// つまみがマウスの位置に出るので、開いた瞬間に音量は変わらない。離すと確定する
const kHoldMs = 220, kRailRem = 11, kEdge = 14, kBelowRem = 2.2;

function volumeButton(read, write) {
  const button = element("button", "vol", gainText(read()));
  button.type = "button";
  button.title = t("track.volume");
  const show = (gain) => { button.textContent = gainText(gain); };
  button.addEventListener("dblclick", () => { show(1); write(1, true); });  // +0.0 に戻す
  button.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.preventDefault();
    button.setPointerCapture(event.pointerId);
    const start = fromGain(read());
    let value = start, last = event.clientY, popup = null, fader = null, output = null, height = 0, speed = 1;
    const paint = () => {
      fader.style.setProperty("--v", value);
      output.textContent = gainText(toGain(value));
      show(toGain(value));
    };
    const open = () => {
      if (popup) return;
      popup = element("div", "volume-popup");
      fader = element("div", "fader held");
      fader.append(element("i", "rail"), element("i", "knob"));
      output = element("output", "db");
      popup.append(fader, output);
      document.body.append(popup);
      // 画面の端で入り切らない時は、つまみの位置は変えずに目盛りを詰める
      const rem = parseFloat(getComputedStyle(document.documentElement).fontSize);
      const full = kRailRem * rem;
      const above = (last - kEdge) / Math.max(0.001, 1 - start);
      const below = (window.innerHeight - kBelowRem * rem - last) / Math.max(0.001, start);
      height = Math.min(full, above, below);
      // 一番下(マスター)のように詰めきれない所では、上へずらして収める。
      // 下へ引ける距離が短いので、その分少ない動きで大きく変わるようにする
      const cramped = height < full / 3;
      if (cramped) {
        height = full;
        speed = Math.min(3, Math.max(1, (start * full) / Math.max(1, window.innerHeight - last)));
      }
      fader.style.height = `${height}px`;
      paint();  // 数字を入れてから、全体の高さを測る
      const box = button.getBoundingClientRect();
      popup.style.left = `${box.x + box.width / 2}px`;
      const top = last - (1 - start) * height - fader.offsetTop;
      popup.style.top = `${Math.max(4, Math.min(top, window.innerHeight - popup.offsetHeight - 4))}px`;
      animate(popup, [{ opacity: 0 }, { opacity: 1 }], 120);
    };
    const hold = setTimeout(open, kHoldMs);
    const move = (next) => {
      if (!popup && Math.abs(next.clientY - event.clientY) <= 3) return;
      open();
      // Shift中は細かく
      value = Math.min(1, Math.max(0, value - ((next.clientY - last) / height) * (next.shiftKey ? 0.25 : speed)));
      last = next.clientY;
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
  renderMaster();  // 横のつまみとミキサーの数字も合わせる
  send({ type: "setMaster", volume, commit });
});
masterStrip.rowDb.replaceWith(masterStrip.rowDb = masterVolume.node);
