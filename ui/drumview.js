"use strict";

// ドラムサンプラーの本体(別ウィンドウ)。実機の面に、電源・液晶・つまみ・ボタン・横1列の平らなキーを置く。
// どれも本物の操作で、本体(DAW)のトラックとつながる。キーは DAW の段の数だけ右へ並ぶ。
// 面の形と影は drumgl.js が GPU で描き、ここは部品の場所と操作を受け持つ
// パッドのつまみ(順番は src/core/Project.h の PadKnobs)と、そのままの値
const kPadKnobs = ["LEVEL", "PITCH", "ATTACK", "DECAY", "RELEASE", "SEND", "AMOUNT", "RATE"];
const kFlatPad = [0.5, 0.5, 0, 1, 1, 0, 0, 0.5];
// 右側: SEND で送った音を響かせる共鳴器(src/core/Project.h の Resonator)
const kResonator = ["DECAY", "BODY", "TUNE"];
const kKeySlots = 13;

function createDrumView(host) {
  const make = (tag, className, text) => {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  };
  const button = (className, run, icon) => {
    const node = make("button", className);
    node.type = "button";
    if (icon) node.append(drumIcon(icon));
    node.addEventListener("click", run);
    return node;
  };
  // 名札の付いた部品の置き場
  const slot = (className, caption, control) => {
    const box = make("div", `drum-slot ${className}`);
    box.append(make("span", "drum-cap", caption), control);
    return box;
  };

  const node = make("div");
  node.id = "drum-panel";
  let state = null, picked = null, face = null, running = 0, heard = 0, asked = "", laid = "";
  const lamps = new Map();  // 光と押し込みが消えていく途中の部品 → 始まった時刻

  // つまみ: 上下に引くか、ホイール。ダブルクリックでそのままの値へ
  function knob(className, caption, flat, change) {
    const control = make("div", "drum-knob");
    control.tabIndex = 0;
    control.setAttribute("role", "slider");
    control.setAttribute("aria-label", caption);
    const part = { node: control, value: flat, dark: false, zero: 0, near: 0.005 };  // zero: 表示が 0 になる位置
    part.set = (value) => {
      part.value = Math.max(0, Math.min(1, value));
      control.setAttribute("aria-valuenow", String(Math.round(part.value * 100)));
      face?.draw();
    };
    const move = (value, done) => { part.set(value); change(part.value, done); showScreen(); };
    control.addEventListener("pointerdown", (event) => {
      if (event.button !== 0) return;
      control.setPointerCapture(event.pointerId);
      control.classList.add("pointed");  // マウスで触った時は枠を出さない(その後にキーを押しても)
      part.held = true;
      const from = part.value, y = event.clientY;
      const drag = (next) => move(from + (y - next.clientY) / (innerWidth * 0.18), false);
      control.addEventListener("pointermove", drag);
      control.addEventListener("lostpointercapture", () => {
        control.removeEventListener("pointermove", drag);
        part.held = false;
        move(part.value, true);
      }, { once: true });
    });
    control.addEventListener("blur", () => control.classList.remove("pointed"));
    control.addEventListener("wheel", (event) => { event.preventDefault(); move(part.value - Math.sign(event.deltaY) * 0.04, true); }, { passive: false });
    control.addEventListener("dblclick", () => move(flat, true));
    control.addEventListener("keydown", (event) => {
      const way = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1 }[event.key];
      if (way) { event.preventDefault(); event.stopPropagation(); move(part.value + way * 0.04, true); }
    });
    part.box = slot(`drum-dial ${className}`, caption, control);
    return part;
  }

  const power = button("drum-power", () => host.tell("power"), "power");
  power.setAttribute("aria-label", "MUTE");
  const lcd = createDrumLcd();
  const screen = make("section", "drum-screen");
  screen.append(lcd.node);
  const midi = createDrumMidi((action, more) => host.tell(action, more));
  const volume = knob("drum-volume", "VOLUME", 0.89, (value, done) => host.tell("volume", { value, commit: done }));
  const swing = knob("drum-swing", "SWING", 0, (value, done) => (done || due()) && host.tell("swing", { value, commit: done }));
  const tempo = knob("drum-tempo", "TEMPO", 0.33, (value, done) => (done || due()) && host.tell("tempo", { value, commit: done }));
  const padKnobs = kPadKnobs.map((caption, i) => knob(`drum-pk${i}`, caption, kFlatPad[i], (value, done) => {
    const pad = padOf(picked);
    if (!pad) return;
    if (!done) return preview();
    pad.knobs = padKnobs.map((other) => other.value);
    host.tell("shape", { pitch: picked, values: pad.knobs });
  }));
  const resonator = kResonator.map((caption, i) => knob(`drum-res drum-rk${i}`, caption, 0.5, (value, done) => {
    if (!done) return preview();
    host.tell("resonator", { pitch: picked, values: resonator.map((part) => part.value) });
  }));
  padKnobs[0].dark = volume.dark = true;
  Object.assign(padKnobs[1], { zero: 0.5, near: 1 / 48 });  // PITCH は半音で 0
  for (const part of resonator) part.zero = 0.5;
  tempo.zero = -1;  // TEMPO に 0 は無い

  // 回している間も、波形を追いかける(本体に作ってもらうのは 1 秒に 30 回まで)
  let previewed = 0;
  function due() {
    if (performance.now() - previewed < 33) return false;
    previewed = performance.now();
    return true;
  }
  function preview() {
    if (!due()) return;
    host.tell("select", { pitch: picked, values: padKnobs.map((part) => part.value), resonator: resonator.map((part) => part.value) });
  }

  const input = make("input");
  input.type = "file";
  input.accept = ".wav,.mp3,.flac,.ogg,audio/*";
  input.hidden = true;
  let target = null;
  const load = button("drum-btn", () => { target = picked; input.value = ""; input.click(); }, "load");
  const reset = button("drum-btn", () => {
    const pad = padOf(picked);
    if (pad?.file) host.reset(picked);
    host.tell("shape", { pitch: picked, values: kFlatPad });
  }, "reset");
  const prev = button("drum-btn", () => host.tell("preset", { step: -1 }), "prev");
  const next = button("drum-btn", () => host.tell("preset", { step: 1 }), "next");
  const play = button("drum-btn", () => host.tell("play"), "play");
  const rec = button("drum-btn", () => host.tell("rec"), "rec");
  const monitor = button("drum-btn", () => host.tell("monitor"), "speaker");
  // 消す。ノートがある段は、ランプが点いて液晶に数が出る。もう一度押すと消える
  let armed = null, disarming = 0;
  const disarm = () => {
    clearTimeout(disarming);
    if (armed === null) return;
    armed = null;
    showScreen();
    face?.draw();
  };
  const remove = button("drum-btn", () => {
    const pad = padOf(picked);
    if (!pad || state.pads.length < 2) return;
    if (pad.notes && armed !== picked) {
      armed = picked;
      clearTimeout(disarming);
      disarming = setTimeout(disarm, 4000);
      showScreen();
      face?.draw();
      return;
    }
    disarm();
    host.tell("remove", { pitch: picked });
  }, "trash");
  const controls = [[monitor, "PREVIEW", "drum-monitor"], [load, "LOAD", "drum-load"], [reset, "INIT", "drum-init"], [remove, "DEL", "drum-del"], [prev, "◀", "drum-prev"], [next, "▶", "drum-next"], [play, "PLAY", "drum-play"], [rec, "REC", "drum-rec"]];
  for (const [control, caption, name] of controls) control.setAttribute("aria-label", name === "drum-prev" ? "PRESET-" : name === "drum-next" ? "PRESET+" : caption);
  const bank = make("div", "drum-bank", "PRESET");  // ◀▶ の2つをまとめる名札
  const header = make("div", "drum-wave", "RESONATOR");  // 逆三角の線が集まる名札

  const close = button("drum-close", () => host.close(), "close");
  const brand = make("div", "drum-brand");
  brand.append(make("b", "", "DROPA"));
  const model = make("div", "drum-model");
  model.append(drumWordmark());
  const keys = make("div", "drum-keys");
  keys.addEventListener("wheel", (event) => { event.preventDefault(); keys.scrollLeft += event.deltaY + event.deltaX; }, { passive: false });
  keys.addEventListener("scroll", () => face?.draw());
  const tray = make("div", "drum-tray");
  tray.append(keys);
  const links = [0, 1, 2, 3, 4, 5, 6].map((i) => make("div", `drum-link drum-l${i}`));  // 回路のつながりを示す線
  node.append(...links, make("div", "drum-eg", "EG"), make("div", "drum-mod", "MOD"), bank, header, ...resonator.map((part) => part.box), power, screen, midi.node, volume.box, swing.box, tempo.box, ...padKnobs.map((part) => part.box),
    ...controls.map(([control, caption, name]) => slot(name, caption, control)), brand, model, tray, close, input);

  const padOf = (pitch) => state?.pads.find((pad) => pad.pitch === pitch);
  const fade = (part, ms) => (lamps.has(part) ? Math.max(0, 1 - (performance.now() - lamps.get(part)) / ms) : 0);
  const partsNow = () => [
    { kind: "screen", node: screen },
    { kind: "power", node: power, state: state?.mute ? 0 : 1 },
    ...controls.map(([control]) => ({ kind: "button", node: control, press: fade(control, 160),
      state: (control === play && state?.playing) || (control === rec && state?.rec) || (control === monitor && state?.monitor) || (control === remove && armed !== null) ? 1 : 0,
      glow: control === load || control === prev || control === next ? 1 : 0 })),
    // 値が 0 でないつまみは、中のランプが点く
    ...[volume, swing, tempo, ...padKnobs, ...resonator].map((part) => ({ kind: part.dark ? "black" : "knob", node: part.node, state: part.value,
      glow: Math.abs(part.value - part.zero) > part.near ? 1 : 0 })),
    { kind: "jack", node: midi.jack, state: midi.connected() ? 1 : 0 },
    { kind: "round", node: close },
    { kind: "tray", node: tray },
    // キーの下の段: 左右のつまみ。真ん中でなければランプが点く
    ...[...keys.querySelectorAll(".pad-pan")].map((knob) => {
      const pan = Number(knob.getAttribute("aria-valuenow"));
      return { kind: "knob", node: knob, state: (pan + 1) / 2, glow: Math.abs(pan) > 0.01 ? 1 : 0 };
    }),
    ...[...keys.children].map((key) => (key.classList.contains("drum-pad")
      ? { kind: key.classList.contains("black") ? "darkKey" : "key", node: key, state: key.classList.contains("picked") ? 1 : 0, glow: fade(key, 420), press: fade(key, 140) }
      : { kind: key.classList.contains("drum-add") ? "key" : "slot", node: key,
        state: key.classList.contains("dropping") ? 1 : 0, glow: fade(key, 420), press: fade(key, 140) })),
  ];
  // 光っている間だけ描き続ける
  function run() {
    running = 0;
    if (!face) return;
    face.paint();
    for (const [part, at] of lamps) if (performance.now() - at > 450) lamps.delete(part);
    if (lamps.size) running = requestAnimationFrame(run);
    else face.draw();
  }
  const light = (part) => { if (part) lamps.set(part, performance.now()); running ||= requestAnimationFrame(run); };
  for (const [control] of controls) control.addEventListener("pointerdown", () => light(control));

  // 液晶の中身。波形は本体が作った「いま鳴る音」
  function showScreen() {
    const pad = padOf(picked);
    if (!pad) return;
    const index = [...keys.children].findIndex((key) => Number(key.dataset.pitch) === picked);
    const [level, pitch, attack, decay, release, sent, amount, speed] = padKnobs.map((part) => part.value);
    const signed = (value) => `${value > 0 ? "+" : ""}${value}`;
    lcd.draw({
      preset: `PRESET ${state.preset?.number ?? 0}:${state.preset?.name ?? "USER"}`,
      status: state.mute ? "MUTE" : state.rec ? "REC" : state.playing ? "PLAY" : `BPM ${Math.round(40 + tempo.value * 200)}`,
      title: armed === picked ? `DELETE ${pad.notes} NOTES?` : `${String(index + 1).padStart(2, "0")} ${pad.name}`,
      source: pad.file ? pad.file : "PRESET SOUND",
      peaks: state.wave?.pitch === picked ? state.wave.peaks : [],
      values: [["LV", Math.round(level * 99)], ["PT", signed(Math.round((pitch - 0.5) * 24))], ["MA", Math.round(amount * 99)], ["MR", Math.round(speed * 99)],
        ["AT", Math.round(attack * 99)], ["DC", Math.round(decay * 99)], ["RL", Math.round(release * 99)], ["SD", Math.round(sent * 99)]],
    });
  }

  // 選んだパッドのつまみを合わせ、波形を頼む(音が変わった時だけ)
  function select(pitch) {
    if (armed !== pitch) disarm();
    picked = pitch;
    const pad = padOf(picked);
    const values = pad?.knobs ?? kFlatPad;
    padKnobs.forEach((part, i) => { if (!part.held) part.set(values[i]); });
    for (const key of keys.children) key.classList.toggle("picked", Number(key.dataset.pitch) === picked);
    const want = JSON.stringify([state.id, picked, pad?.file, values]);
    if (want !== asked) { asked = want; host.tell("select", { pitch: picked }); }
    showScreen();
    face?.draw();
  }

  // silent: MIDI で鳴らした分は、光るだけ
  function hit(pitch, silent) {
    select(pitch);
    light([...keys.children].find((key) => Number(key.dataset.pitch) === pitch));
    if (!silent) host.hit(pitch);
  }

  async function read(pitch, chosen) {
    try {
      const sample = await decodeSample(chosen);
      if (sample) host.sample(pitch, sample);
      else host.tell("badSample", { long: true });
    } catch { host.tell("badSample", { long: false }); }
  }
  input.addEventListener("change", () => { if (input.files[0]) read(target ?? picked, input.files[0]); });

  const mixes = new Map();  // パッドの高さ → 音量と左右を画面に合わせる
  function makeKey(pad, index) {
    const key = button(`drum-pad${index % 4 ? "" : " black"}`, () => {});
    key.dataset.pitch = pad.pitch;
    key.setAttribute("aria-label", pad.name);
    key.append(make("em", "", String(index + 1)), make("span", "", pad.name));
    key.addEventListener("pointerdown", (event) => { if (event.button === 0) hit(pad.pitch); });
    key.querySelector(":scope > span").addEventListener("dblclick", () => rename(key, pad));
    key.addEventListener("dragover", (event) => { event.preventDefault(); key.classList.add("dropping"); });
    key.addEventListener("dragleave", () => key.classList.remove("dropping"));
    key.addEventListener("drop", (event) => {
      event.preventDefault();
      key.classList.remove("dropping");
      if (event.dataTransfer.files[0]) { select(pad.pitch); read(pad.pitch, event.dataTransfer.files[0]); }
    });
    mixes.set(pad.pitch, createPadMix(key, (mix, done) => host.tell("padMix", { pitch: pad.pitch, ...mix, commit: done }), () => select(pad.pitch), () => face?.draw()));
    return key;
  }
  // キーの名前をダブルクリックすると、その場で書き換えられる(空にすると元の名前)
  function rename(key, pad) {
    const box = key.getBoundingClientRect(), name = key.querySelector(":scope > span:not([role])").getBoundingClientRect(), base = node.getBoundingClientRect();
    const field = make("input", "drum-name");
    field.value = pad.name;
    field.maxLength = 30;
    field.setAttribute("aria-label", "NAME");
    Object.assign(field.style, { left: `${box.x - base.x}px`, top: `${name.y - base.y - 5}px`, width: `${box.width}px`, height: `${name.height + 10}px` });
    let done = false;
    const finish = (commit) => {
      if (done) return;
      done = true;
      field.remove();
      const next = field.value.trim();
      if (commit && next !== pad.name) host.tell("rename", { pitch: pad.pitch, name: next });
    };
    field.addEventListener("pointerdown", (event) => event.stopPropagation());
    field.addEventListener("keydown", (event) => {
      event.stopPropagation();  // 打っている文字を、本体の操作にしない
      if (event.isComposing) return;
      if (event.key === "Enter" || event.key === "Escape") finish(event.key === "Enter");
    });
    field.addEventListener("blur", () => finish(true));
    node.append(field);
    field.focus();
    field.select();
  }

  // ファイルを窓へ持ってきた時と、離れた・落とした時
  const taking = (on) => node.classList.toggle("taking", on);
  node.addEventListener("dragover", (event) => { event.preventDefault(); taking(true); });
  node.addEventListener("dragleave", (event) => { if (!node.contains(event.relatedTarget)) taking(false); });
  node.addEventListener("drop", (event) => { event.preventDefault(); taking(false); });
  new ResizeObserver(() => showScreen()).observe(screen);

  // 再生中は、ノートの始まりでそのキーを光らせる。拍の間は時計で埋める
  const clock = { playing: false, beat: 0, at: 0, done: 0, frame: 0 };
  function follow() {
    clock.frame = 0;
    if (!clock.playing || !state) return;
    const now = clock.beat + Math.min(1.5, ((performance.now() - clock.at) / 60000) * state.bpm);
    for (const [pitch, start] of state.notes ?? []) {
      if (start > clock.done && start <= now) light([...keys.children].find((key) => Number(key.dataset.pitch) === pitch));
    }
    clock.done = Math.max(clock.done, now);
    clock.frame = requestAnimationFrame(follow);
  }
  function keep(data) {
    if (data.playing && (!clock.playing || data.beat !== clock.beat)) {
      // 始まった時と飛んだ時(ループ・頭出し)は、そこから数え直す
      if (!clock.playing || Math.abs(data.beat - clock.done) > 0.9) clock.done = data.beat - 0.001;
      Object.assign(clock, { beat: data.beat, at: performance.now() });
    }
    clock.playing = !!data.playing;
    if (clock.playing) clock.frame ||= requestAnimationFrame(follow);
  }

  function show(data) {
    keep(data);
    const grown = state && state.id === data.id && data.pads.length > state.pads.length;
    state = data;
    // 内蔵の楽器は低い順に左から。足した段はその右に並ぶ
    const pads = [...data.pads].sort((a, b) => (a.key === "custom") - (b.key === "custom") || a.pitch - b.pitch);
    const layout = JSON.stringify([data.id, pads.map((pad) => [pad.pitch, pad.name])]);
    if (layout !== laid) {
      laid = layout;
      const add = button("drum-add", () => host.add(), "add");
      add.append(make("span", "", "ADD"));  // ほかのキーと同じ作り。番号の所に「+」
      add.setAttribute("aria-label", data.text.add);
      // 点線の「+」は、音のファイルの落とし先でもある(新しい段になり、キーにファイル名が出る)
      add.addEventListener("dragover", (event) => { event.preventDefault(); add.classList.add("dropping"); });
      add.addEventListener("dragleave", () => add.classList.remove("dropping"));
      add.addEventListener("drop", async (event) => {
        event.preventDefault();
        add.classList.remove("dropping");
        taking(false);
        event.stopPropagation();
        const chosen = event.dataTransfer.files[0];
        if (!chosen) return;
        try {
          const sample = await decodeSample(chosen);
          if (sample) host.add(sample);
          else host.tell("badSample", { long: true });
        } catch { host.tell("badSample", { long: false }); }
      });
      const empty = Array.from({ length: Math.max(0, kKeySlots - pads.length - 1) }, () => make("span", "drum-empty"));
      const left = keys.scrollLeft;
      keys.replaceChildren(...pads.map(makeKey), add, ...empty);
      keys.scrollLeft = grown ? keys.scrollWidth : left;
    }
    close.setAttribute("aria-label", data.text.close);
    for (const pad of pads) mixes.get(pad.pitch)?.(pad.mix);
    if (!volume.node.matches(":active")) volume.set(data.volume ?? volume.value);
    tempo.set(((data.bpm ?? 120) - 40) / 200);
    if (!swing.held) swing.set(data.swing ?? 0);
    resonator.forEach((part, i) => { if (!part.held) part.set(data.resonator?.[i] ?? 0.5); });
    midi.show(data.midi, data.text);
    face ??= createDrumFace(node, partsNow, tray);
    select(padOf(picked) ? picked : pads[0]?.pitch ?? 36);
    if (data.hit && data.hit.count !== heard) {
      heard = data.hit.count;
      if (padOf(data.hit.pitch)) hit(data.hit.pitch, true);
    }
  }

  // 窓を見せる前に、面と液晶を描き終える
  const flush = (then) => {
    showScreen();
    if (face) face.finish(then);
    else then?.();
  };
  return { node, show, flush };
}
