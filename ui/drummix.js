"use strict";

// パッドごとの音量(横のつまみ棒)と左右の位置(小さなつまみ)。キーの中に置き、詳細を開かずに直せる
function createPadMix(key, tell, show, redraw) {
  const value = { volume: 1, pan: 0 };
  let held = false, sent = 0, reading = null;  // かざしている方。その間、キーの名前の場所に数値を出す
  const read = document.createElement("b");
  read.className = "pad-read";
  const text = {
    volume: () => `VOL ${Math.round(value.volume * 100)}%`,
    pan: () => { const at = Math.round(value.pan * 100); return `PAN ${at ? (at < 0 ? `L${-at}` : `R${at}`) : "C"}`; },
  };
  const look = (name) => {
    reading = name;
    key.classList.toggle("reading", !!name);
    read.textContent = name ? text[name]() : "";
  };
  const part = (className, label, name, low, high, flat) => {
    const node = document.createElement("span");
    node.className = className;
    node.tabIndex = 0;
    node.setAttribute("role", "slider");
    node.setAttribute("aria-label", label);
    node.setAttribute("aria-valuemin", low);
    node.setAttribute("aria-valuemax", high);
    node.append(document.createElement("i"));
    const leave = () => { if (!held && reading === name && !node.matches(":hover")) look(null); };
    node.addEventListener("pointerenter", () => { if (!held) look(name); });
    node.addEventListener("pointerleave", leave);
    node.addEventListener("focus", () => look(name));
    node.addEventListener("blur", () => look(null));
    const set = (next, done) => {
      value[name] = Math.max(low, Math.min(high, next));
      paint();
      if (done || performance.now() - sent > 33) { sent = performance.now(); tell({ ...value }, done); }
    };
    node.addEventListener("pointerdown", (event) => {
      event.stopPropagation();  // 叩かない
      if (event.button !== 0) return;
      event.preventDefault();
      show();
      held = true;
      look(name);
      node.setPointerCapture(event.pointerId);
      const box = node.getBoundingClientRect(), from = value[name], at = { x: event.clientX, y: event.clientY };
      // 棒は押した位置がそのまま値。つまみは上下に引く
      const follow = name === "volume" ? (e) => set(low + ((e.clientX - box.x) / box.width) * (high - low), false)
        : (e) => set(from + ((at.y - e.clientY + e.clientX - at.x) / (innerWidth * 0.1)), false);
      if (name === "volume") follow(event);
      node.addEventListener("pointermove", follow);
      node.addEventListener("lostpointercapture", () => {
        node.removeEventListener("pointermove", follow);
        held = false;
        leave();
        tell({ ...value }, true);
      }, { once: true });
    });
    node.addEventListener("click", (event) => event.stopPropagation());
    node.addEventListener("dblclick", (event) => { event.stopPropagation(); set(flat, true); });
    node.addEventListener("wheel", (event) => { event.preventDefault(); event.stopPropagation(); set(value[name] - Math.sign(event.deltaY) * (high - low) * 0.04, true); }, { passive: false });
    node.addEventListener("keydown", (event) => {
      const way = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1 }[event.key];
      if (way) { event.preventDefault(); event.stopPropagation(); set(value[name] + way * (high - low) * 0.04, true); }
    });
    return node;
  };
  const pan = part("pad-pan", "PAN", "pan", -1, 1, 0);
  const volume = part("pad-volume", "VOLUME", "volume", 0, 2, 1);
  function paint() {
    pan.style.setProperty("--turn", `${value.pan * 135}deg`);
    volume.style.setProperty("--fill", value.volume / 2);
    pan.setAttribute("aria-valuenow", value.pan.toFixed(2));
    volume.setAttribute("aria-valuenow", value.volume.toFixed(2));
    if (reading) look(reading);
    redraw?.();
  }
  paint();
  key.append(read);
  key.insertBefore(pan, key.querySelector("span:not([role])"));
  key.insertBefore(volume, key.querySelector("span:not([role])"));
  return (mix) => {
    if (held) return;
    Object.assign(value, { volume: mix?.[0] ?? 1, pan: mix?.[1] ?? 0 });
    paint();
  };
}
