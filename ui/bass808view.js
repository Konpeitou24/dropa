"use strict";

// 閉じるボタンは、×の溝を切った黒いねじ(ドラムの画面とそろえる)
function drawCloseScrew(g, x, y) {
  const disc = (radius, fill, down = 0) => { g.fillStyle = fill; g.beginPath(); g.arc(x, y + down, radius, 0, Math.PI * 2); g.fill(); };
  disc(14, "#0009", 2);
  disc(13, "#0e0f11");
  const head = g.createLinearGradient(x, y - 12, x, y + 12);
  head.addColorStop(0, "#5a5d64"); head.addColorStop(0.5, "#2b2d31"); head.addColorStop(1, "#17181b");
  disc(11.5, head);
  g.lineCap = "round";
  for (const [color, width, down] of [["#fff5", 3.2, 1], ["#e8e9ec", 2.4, 0]]) {
    g.strokeStyle = color;
    g.lineWidth = width;
    g.beginPath();
    g.moveTo(x - 4.5, y - 4.5 + down); g.lineTo(x + 4.5, y + 4.5 + down); g.moveTo(x + 4.5, y - 4.5 + down); g.lineTo(x - 4.5, y + 4.5 + down);
    g.stroke();
  }
}

// DR-808 の筐体。立体は bass808shader.js が描き、ここは表面の印字と操作を受け持つ。
// 中の表記は、実機と同じく英語。曲のことは知らず、操作は host に伝えるだけ
//   host: change(index, value, commit) / preview() / test() / close()
function createBassView(host) {
  const bassPanel = { node: null, values: bassKnobs.map((knob) => knob.initial),
    renderer: null, print: null, lcd: "", press: 0, led: 0, ledOff: 0, frame: 0, regions: [] };
  const knobX = (index) => -250 + index * 112;
  const kKnobY = -16;

  function svg(tag, attributes = {}, ...children) {
    const node = document.createElementNS("http://www.w3.org/2000/svg", tag);
    for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, value);
    node.append(...children);
    return node;
  }

  // ---- 表面の印字(2倍の解像度の画像にして、立体の面に貼る) ----
  function printBassFace() {
    const g = bassPanel.print.getContext("2d");
    g.setTransform(2, 0, 0, 2, 720, 300);  // 原点を中心に。下が +y
    g.clearRect(-360, -150, 720, 300);
    const words = (text, x, y, font, color, align = "center", spacing = 0) => {
      Object.assign(g, { font, fillStyle: color, textAlign: align, textBaseline: "middle", letterSpacing: `${spacing}px` });
      g.fillText(text, x, y);
    };
    g.fillStyle = "#f47321";
    g.fillRect(-336, -78, 672, 6);
    g.fillStyle = "#d8dade";
    g.fillRect(-336, -68, 672, 1.5);
    // ロゴ: アプリのアイコン(icon.svg)の雫。星は省き、色だけ筐体に合わせる
    g.save();
    g.translate(-295, -130);
    g.scale(0.073, 0.073);
    g.translate(-100, -80);
    g.fillStyle = "#ffc48a";
    g.fill(new Path2D("M300 80L333 172.5L119.6 623.5A177 177 0 0 1 117 466Z"));
    g.fillStyle = "#f47321";
    g.fill(new Path2D("M340.7 194.3L443.7 482.5A177 177 0 0 1 129.7 640Z"));
    g.restore();
    words("Dropa", -256, -105, "italic 900 38px 'Segoe UI', sans-serif", "#f47321", "left", -0.5);
    words("DR-808", -128, -112, "800 17px 'Segoe UI', sans-serif", "#e4e6ea", "left", 2);
    words("BASS SYNTHESIZER", -128, -95, "600 9px 'Segoe UI', sans-serif", "#a3a7b0", "left", 1.6);
    words(bassPanel.lcd, 150, -105, "700 17px Consolas, monospace", "#6dffac", "center", 1);
    drawCloseScrew(g, 309, -106);
    // 目盛りと名前
    bassKnobs.forEach((knob, index) => {
      for (let i = 0; i <= 10; i++) {
        const a = ((-135 + i * 27) * Math.PI) / 180, out = i % 5 ? 53 : 56;
        g.strokeStyle = i % 5 ? "#8c9099" : "#e4e6ea";
        g.lineWidth = i % 5 ? 1.2 : 2;
        g.beginPath();
        g.moveTo(knobX(index) + 48 * Math.sin(a), -kKnobY - 48 * Math.cos(a));
        g.lineTo(knobX(index) + out * Math.sin(a), -kKnobY - out * Math.cos(a));
        g.stroke();
      }
      words(knob.label, knobX(index), 90, "700 14px 'Segoe UI', sans-serif", "#e4e6ea", "center", 2.5);
    });
    words("TEST", 296, 90, "700 13px 'Segoe UI', sans-serif", "#e4e6ea", "center", 2);
    words("LOW END MODULE", 0, 122, "600 9px 'Segoe UI', sans-serif", "#6f737c", "center", 4);
  }

  // 溜まった頼みを描く
  function flush() {
    cancelAnimationFrame(bassPanel.frame);
    bassPanel.frame = 0;
    if (!bassPanel.regions.length) return;
    const state = { knobs: bassPanel.values, press: bassPanel.press, led: bassPanel.led };
    const regions = bassPanel.regions.includes(null) ? [null] : bassPanel.regions;
    for (const part of regions) bassPanel.renderer.draw(state, part);
    bassPanel.regions = [];
  }

  // 次の画面更新で描く。region が無ければ全体。同じ更新の間の頼みは、まとめて描く
  function drawBass(region = null) {
    if (!bassPanel.renderer) return;
    bassPanel.regions.push(region);
    bassPanel.frame ||= requestAnimationFrame(flush);
  }

  function showLcd(text) {
    if (bassPanel.lcd === text) return;
    bassPanel.lcd = text;
    if (!bassPanel.renderer) return;
    printBassFace();
    bassPanel.renderer.upload();
    drawBass([46, 80, 208, 52]);  // 画面の所だけ
  }

  // ---- 操作(立体の上に重ねた、見えない当たり判定) ----
  function bassKnob(knob, index) {
    const y = -(kKnobY + BASS_TILT * 30);  // 胴の中ほどが画面で見える高さ
    const group = svg("g", { class: "bass-knob", transform: `translate(${knobX(index)} ${y})`, tabindex: 0, role: "slider",
      "data-knob": knob.key, "aria-label": knob.label, "aria-valuemin": 0, "aria-valuemax": 100 },
    svg("circle", { r: 46 }));
    const set = (value) => { bassPanel.values[index] = Math.min(1, Math.max(0, value)); showKnob(index, true); };
    const commit = () => host.change(index, bassPanel.values[index]);
    group.addEventListener("pointerdown", (event) => {
      if (event.button !== 0) return;
      event.preventDefault();
      group.focus({ focusVisible: false });
      const from = bassPanel.values[index], y = event.clientY;
      group.setPointerCapture(event.pointerId);
      showKnob(index, true);
      let sent = 0;
      const move = (e) => {
        set(from + (y - e.clientY) / (e.shiftKey ? 900 : 180));
        if (performance.now() - sent < 50) return;  // 再生中の音も追いかける
        sent = performance.now();
        host.change(index, bassPanel.values[index], false);
      };
      group.addEventListener("pointermove", move);
      group.addEventListener("lostpointercapture", () => {
        group.removeEventListener("pointermove", move);
        if (bassPanel.values[index] !== from) { commit(); host.preview(); }
      }, { once: true });
    });
    group.addEventListener("dblclick", () => { set(knob.initial); commit(); host.preview(); });
    group.addEventListener("wheel", (event) => {
      event.preventDefault();
      set(bassPanel.values[index] - Math.sign(event.deltaY) * 0.03);
      commit();
    }, { passive: false });
    group.addEventListener("keydown", (event) => {
      const step = { ArrowUp: .02, ArrowRight: .02, ArrowDown: -.02, ArrowLeft: -.02 }[event.key];
      if (!step) return;
      event.preventDefault();
      event.stopPropagation();
      set(bassPanel.values[index] + step);
      commit();
    });
    return group;
  }

  function showKnob(index, onScreen) {
    const knob = bassKnobs[index], value = bassPanel.values[index];
    const node = bassPanel.node.querySelector(`[data-knob="${knob.key}"]`);
    node.setAttribute("aria-valuenow", Math.round(value * 100));
    node.setAttribute("aria-valuetext", knob.text(value));
    if (!onScreen) return;
    showLcd(`${knob.label}  ${knob.text(value)}`);
    drawBass([knobX(index) - 68, kKnobY - 60, 136, 140]);
  }

  function flash() {
    const light = (led) => { bassPanel.led = led; drawBass([256, 88, 36, 40]); };
    light(1);
    clearTimeout(bassPanel.ledOff);
    bassPanel.ledOff = setTimeout(() => light(0), 220);
  }

  function buildBassPanel() {
    const node = document.createElement("div");
    node.id = "bass-panel";
    const canvas = document.createElement("canvas");
    canvas.width = 1440;
    canvas.height = 600;
    bassPanel.print = document.createElement("canvas");
    bassPanel.print.width = 1440;
    bassPanel.print.height = 600;
    bassPanel.renderer = createBassRenderer(canvas, bassPanel.print);
    node.classList.toggle("flat", !bassPanel.renderer);  // WebGL が無い時は、当たり判定を線で見せる

    const picture = svg("svg", { viewBox: "-360 -150 720 300", role: "group", "aria-label": "DR-808 BASS" });
    picture.append(...bassKnobs.map(bassKnob));
    const pad = svg("g", { class: "bass-pad", role: "button", tabindex: 0, "aria-label": "TEST" },
      svg("rect", { x: 275, y: -36, width: 42, height: 96, rx: 8 }));
    const push = (down) => { bassPanel.press = down; drawBass([262, -80, 70, 130]); };
    pad.addEventListener("pointerdown", () => { push(1); host.test(); });
    for (const type of ["pointerup", "pointerleave"]) pad.addEventListener(type, () => { if (bassPanel.press) push(0); });
    pad.addEventListener("keydown", (event) => {
      if (event.key !== "Enter" && event.key !== " ") return;
      event.preventDefault();
      event.stopPropagation();
      host.test();
    });
    const close = svg("g", { class: "bass-close", role: "button", tabindex: 0, "aria-label": "CLOSE" },
      svg("rect", { x: 296, y: -119, width: 26, height: 26, rx: 4 }));
    close.addEventListener("click", () => host.close());
    picture.append(pad, close);
    node.append(canvas, picture);
    return node;
  }

  bassPanel.node = buildBassPanel();
  return {
    node: bassPanel.node,
    state: bassPanel,  // テストで描画の様子を見る
    flash,
    flush,
    // fresh: 別のトラックに切り替わった時。画面の表示を戻す
    show(values, fresh) {
      bassPanel.values = [...values];
      bassKnobs.forEach((knob, index) => showKnob(index, false));
      if (fresh) { bassPanel.lcd = null; showLcd("READY"); }
      drawBass();
    },
  };
}
