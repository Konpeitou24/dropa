"use strict";
// ドラムサンプラーの画面(別ウィンドウ)
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("the drum sampler has its own window: it opens without the MIDI editor, pads play", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => { project.tracks[1].drum = true; renderTracks(); });
  await page.locator(".track").nth(1).locator(".sound-switch button[data-sound]").click();
  await page.evaluate(() => { window.sent.length = 0; });
  await page.locator("#sources .card-open").click();
  const sent = () => page.evaluate(() => window.sent.join("\n"));
  assert.match(await sent(), /panel show \{"type":"state","kind":"drum"/);
  assert.ok(await page.locator("#roll").isHidden(), "the MIDI editor stays closed");
  assert.equal(await page.locator('.track .sound-open[aria-pressed="true"]').count(), 1);
  await page.evaluate(() => { window.sent.length = 0; window.deliver({ type: "panel", action: "hit", id: project.tracks[1].id, pitch: 36 }); });
  await page.waitForFunction(() => window.sent.some((m) => m.includes('"audition"')));
  // つまみを回した後の試し鳴らしは、PREVIEW を押すまでは鳴らない
  const turned = () => page.evaluate(() => { window.sent.length = 0; window.deliver({ type: "panel", action: "shape", id: project.tracks[1].id, pitch: 36, values: [0.5, 0.5, 0, 1, 1, 0, 0, 0.5] }); });
  await turned();
  await page.waitForFunction(() => window.sent.some((m) => m.includes('"padWave"')));
  assert.doesNotMatch(await sent(), /"audition"/);
  await page.evaluate(() => window.deliver({ type: "panel", action: "monitor", id: project.tracks[1].id }));
  await turned();
  await page.waitForFunction(() => window.sent.some((m) => m.includes('"audition"')));
  // 編集欄が閉じたままでも段を足せる。編集欄を開いて閉じても画面は残り、開くボタンは行にだけある
  await page.evaluate(() => window.deliver({ type: "panel", action: "add", id: project.tracks[1].id }));
  await page.waitForFunction(() => window.sent.some((m) => m.includes('"setRows"')));
  await page.evaluate(() => { window.sent.length = 0; setFocus(project.tracks[1].id, 0, 8); openRoll(); });
  assert.equal(await page.locator("#roll-bar .sound-switch button").count(), 1);
  assert.equal(await page.locator("#roll-bar .sound-open").count(), 0);
  await page.evaluate(() => closeRoll());
  assert.doesNotMatch(await sent(), /panel hide/);
  await page.evaluate(() => window.deliver({ type: "panel", action: "close", id: project.tracks[1].id }));
  await page.waitForFunction(() => window.sent.includes("panel hide"));
  assert.deepEqual(page.errors, []);
  for (const size of [{ width: 1080, height: 842 }, { width: 1400, height: 1092 }, { width: 640, height: 499 }]) {
    const panel = await app.open(size, "panel.html");
    const pads = [[36, "kick", "Kick"], [38, "snare", "Snare"], [39, "clap", "Clap"], [42, "closedHat", "Closed Hat"], [45, "lowTom", "Floor Tom"], [46, "openHat", "Open Hat"], [49, "crash", "Crash"], [51, "ride", "Ride"]].map(([pitch, key, name]) => ({ pitch, key, name }));
    const peaks = Array.from({ length: 400 }, (_, i) => (i % 2 ? 1 : -1) * Math.exp(-i / 90) * Math.abs(Math.sin(i * 1.7)));
    const state = { type: "state", kind: "drum", id: 2, mute: false, volume: 0.89, bpm: 120, preset: { number: 1, name: "BASIC" }, pads,
      wave: { id: 2, pitch: 36, peaks }, midi: { list: [{ id: "a", name: "USB MIDI Keyboard" }], selected: "" }, text: { add: "段を足す", close: "閉じる", none: "機器なし" } };
    const deliver = (data) => panel.evaluate((d) => window.deliver(d), data);
    const sent = () => panel.evaluate(() => window.sent.join("\n"));
    await deliver(state);
    await panel.waitForTimeout(800); if (panel.errors.length) throw new Error(panel.errors.join("\n"));
    await panel.waitForFunction(() => window.sent.includes("drawn"));
    assert.equal(await panel.locator(".drum-pad").count(), 8);
    assert.equal(await panel.locator("#drum-panel.gl > canvas").count(), 1, "the face is drawn on the GPU");
    await panel.waitForTimeout(300);
    await panel.screenshot({ path: `/tmp/drum${size.width}.png` });
    for (const name of [".drum-power", ".drum-prev button", ".drum-next button", ".drum-play button", ".drum-rec button", ".drum-monitor button"]) await panel.locator(name).click();
    for (const action of ["power", "preset", "play", "rec", "monitor", "select"]) assert.match(await sent(), new RegExp(`"action":"${action}"`));
    // 再生ボタンを押した後の Space は、この窓が受けて本体へ渡す(窓を移らない・二重に押さない)
    await panel.locator(".drum-play button").click();
    await panel.evaluate(() => { window.sent.length = 0; });
    await panel.keyboard.press("Space");
    await panel.waitForFunction(() => window.sent.some((m) => m.includes('"code":"Space"')));
    assert.doesNotMatch(await sent(), /"action":"play"|release/);
    await panel.locator(".drum-pk3 .drum-knob").focus();
    await panel.keyboard.press("ArrowDown");
    assert.match(await sent(), /"action":"shape","id":2,"pitch":36,"values":\[0.5,0.5,0,0.96,1,0,0,0.5\]/);
    await panel.locator(".drum-rk2 .drum-knob").focus();
    await panel.keyboard.press("ArrowUp");
    assert.match(await sent(), /"action":"resonator"/);
    // 引いている途中でも、波形の頼み直しが飛ぶ
    const dial = await panel.locator(".drum-pk2 .drum-knob").boundingBox();
    await panel.mouse.move(dial.x + dial.width / 2, dial.y + dial.height / 2);
    await panel.mouse.down();
    await panel.mouse.move(dial.x + dial.width / 2, dial.y - 20, { steps: 4 });
    assert.match(await sent(), /"action":"select","id":2,"pitch":36,"values":\[/);
    await panel.mouse.up();
    await panel.locator(".drum-volume .drum-knob").hover();
    await panel.mouse.wheel(0, 100);
    await panel.waitForFunction(() => window.sent.some((m) => m.includes('"action":"volume"')));
    await panel.locator('.drum-pad[data-pitch="38"]').click();
    assert.match(await sent(), /"action":"hit","id":2,"pitch":38/);
    await panel.locator(".drum-jack").click();
    const inside = await panel.evaluate(() => { const r = document.querySelector(".drum-devices").getBoundingClientRect(); return r.top >= 0 && r.left >= 0 && r.right <= innerWidth && r.bottom <= innerHeight; });
    assert.equal(inside, true, "the device list stays inside the window");
    await panel.locator(".drum-devices button").click();
    assert.match(await sent(), /"action":"midiPick","id":2,"device":"a"/);
    await panel.locator(".drum-screen").click();
    const over = await panel.evaluate(() => [...document.querySelectorAll("#drum-panel, .drum-keys")]
      .flatMap((n) => [n.scrollWidth - n.clientWidth, n.scrollHeight - n.clientHeight]).concat(document.documentElement.scrollHeight - innerHeight));
    assert.deepEqual(over.filter((v) => v > 0), []);
    // 段が増えるとキーは右へ並び、列だけが横に送れる
    // 再生中はノートの所でキーが光り、キーは作り直さない
    await panel.evaluate(() => { window.keyBefore = document.querySelector(".drum-pad"); });
    await deliver({ ...state, playing: true, beat: 0, notes: [[38, 0.1]] });
    await panel.waitForTimeout(150);
    await deliver({ ...state, playing: true, beat: 1, notes: [[38, 0.1]] });
    await panel.waitForTimeout(50);
    assert.equal(await panel.evaluate(() => window.keyBefore === document.querySelector(".drum-pad")), true);
    await deliver(state);
    await panel.locator(".drum-add").click();
    assert.match(await sent(), /"action":"add"/);
    await deliver({ ...state, pads: Array.from({ length: 22 }, (_, i) => ({ pitch: 84 + i, key: "custom", name: `ドラム${i + 1}`, file: i ? undefined : "a.wav" })) });
    await panel.waitForFunction(() => document.querySelectorAll(".drum-pad").length === 22);
    assert.deepEqual(await panel.evaluate(() => { const k = document.querySelector(".drum-keys"); return [k.scrollWidth > k.clientWidth, k.scrollHeight - k.clientHeight]; }), [true, 0]);
    assert.deepEqual(panel.errors, []);
  }
});

test("a file dropped on the dashed plus in the drum window asks for a new pad with that sound", async () => {
  const panel = await app.open({ width: 1080, height: 842 }, "panel.html");
  await panel.evaluate(() => window.deliver({ type: "state", kind: "drum", id: 2, mute: false, volume: 0.89, bpm: 120, preset: { number: 1, name: "BASIC" },
    pads: [{ pitch: 36, key: "kick", name: "Kick" }], midi: { list: [], selected: "" }, text: { add: "add", close: "close", none: "none" } }));
  await panel.locator(".drum-add").waitFor();
  await panel.evaluate(async () => {
    window.decodeSample = async (file) => ({ name: file.name, rate: 44100, channels: 1, pcm: "AAAA" });
    const data = new DataTransfer();
    data.items.add(new File(["x"], "boom.wav", { type: "audio/wav" }));
    document.querySelector(".drum-add").dispatchEvent(new DragEvent("drop", { dataTransfer: data, bubbles: true, cancelable: true }));
  });
  await panel.waitForFunction(() => window.sent.some((m) => m.includes('"action":"add"') && m.includes("boom.wav")));
  await panel.screenshot({ path: "/tmp/i33/add.png" });
  assert.deepEqual(panel.errors, []);
});

test("each pad has its own volume bar and pan knob, without opening anything", async () => {
  const panel = await app.open({ width: 1400, height: 1092 }, "panel.html");
  const pads = [[36, "kick", "Kick"], [38, "snare", "Snare"]].map(([pitch, key, name]) => ({ pitch, key, name, mix: pitch === 38 ? [0.5, -1] : undefined }));
  await panel.evaluate((d) => window.deliver(d), { type: "state", kind: "drum", id: 2, volume: 0.89, bpm: 120, preset: { number: 1, name: "BASIC" }, pads, midi: { list: [], selected: "" }, text: { add: "add", none: "-", close: "x" } });
  const kick = panel.locator('.drum-pad[data-pitch="36"]'), snare = panel.locator('.drum-pad[data-pitch="38"]');
  assert.equal(await snare.locator(".pad-volume").getAttribute("aria-valuenow"), "0.50");
  assert.equal(await snare.locator(".pad-pan").getAttribute("aria-valuenow"), "-1.00");
  // キーには何も載せない。左右のつまみと音量は、そのキーの真下で、掘り込みの中に収まる
  const [key, pan, volume, tray] = await Promise.all([kick, kick.locator(".pad-pan"), kick.locator(".pad-volume"), panel.locator(".drum-tray")].map((part) => part.boundingBox()));
  assert.ok(pan.y >= key.y + key.height && volume.y >= pan.y + pan.height - 1 && volume.y + volume.height <= tray.y + tray.height);
  await panel.evaluate(() => { window.sent.length = 0; });
  const bar = await kick.locator(".pad-volume").boundingBox();
  await panel.mouse.click(bar.x + bar.width * 0.25, bar.y + bar.height / 2);
  const sent = () => panel.evaluate(() => window.sent.join("\n"));
  assert.match(await sent(), /"action":"padMix","id":2,"pitch":36,"volume":0\.[45]\d*,"pan":0,"commit":true/);
  assert.doesNotMatch(await sent(), /"action":"hit"/);
  // かざしている間だけ、キーの名前の場所に数値が出る
  await snare.locator(".pad-pan").hover();
  assert.equal(await snare.locator(".pad-read").textContent(), "PAN L100");
  await snare.locator(".pad-volume").hover();
  assert.equal(await snare.locator(".pad-read").textContent(), "VOL 50%");
  await panel.mouse.move(5, 5);
  assert.equal(await snare.locator(".pad-read").textContent(), "");
  await kick.locator(".pad-pan").focus();
  await panel.keyboard.press("ArrowRight");
  assert.match(await sent(), /"action":"padMix"[^\n]*"pan":0\.08/);
  await kick.locator(".pad-pan").dblclick();
  assert.match(await sent(), /"action":"padMix"[^\n]*"pan":0,"commit":true/);
  await panel.screenshot({ path: "/tmp/padmix.png" });
  assert.deepEqual(panel.errors, []);
});

test("the drum window deletes and renames a pad", async () => {
  const panel = await app.open({ width: 840, height: 655 }, "panel.html");
  const pads = [{ pitch: 36, key: "kick", name: "Kick", notes: 3 }, { pitch: 38, key: "snare", name: "Snare", notes: 0 }];
  await panel.evaluate((d) => window.deliver(d), { type: "state", kind: "drum", id: 2, volume: 0.89, bpm: 120, preset: { number: 1, name: "BASIC" }, pads, midi: { list: [], selected: "" }, text: { add: "add", none: "-", close: "x" } });
  await panel.evaluate(() => { window.sent.length = 0; });
  const sent = () => panel.evaluate(() => window.sent.join("\n"));
  const del = panel.locator(".drum-del button");
  await panel.locator('.drum-pad[data-pitch="38"]').click();
  await del.click();
  assert.match(await sent(), /"action":"remove","id":2,"pitch":38/);
  await panel.locator('.drum-pad[data-pitch="36"]').click();
  await del.click();
  assert.doesNotMatch(await sent(), /"action":"remove","id":2,"pitch":36/);
  await panel.screenshot({ path: "/tmp/i39/del.png" });
  await del.click();
  assert.match(await sent(), /"action":"remove","id":2,"pitch":36/);
  await panel.locator('.drum-pad[data-pitch="38"] > span:not([role])').dblclick();
  await panel.keyboard.type("Rim");
  await panel.screenshot({ path: "/tmp/i39/ren.png" });
  await panel.keyboard.press("Enter");
  assert.match(await sent(), /"action":"rename","id":2,"pitch":38,"name":"Rim"/);
  assert.doesNotMatch(await sent(), /"type":"panel","action":"key"/);
  assert.deepEqual(panel.errors, []);
});

test("redrawing only what changed gives the same picture as drawing it all", async () => {
  const state = (pan) => ({ type: "state", kind: "drum", id: 2, volume: 0.89, bpm: 120, preset: { number: 1, name: "BASIC" }, pads: [{ pitch: 36, key: "kick", name: "Kick", mix: [1, pan] }], midi: { list: [], selected: "" }, text: { add: "add", none: "-", close: "x" } });
  const shot = async (pans) => {
    const panel = await app.open({ width: 1000, height: 780 }, "panel.html");
    for (const pan of pans) {
      await panel.evaluate((d) => window.deliver(d), state(pan));
      await panel.waitForTimeout(900);
    }
    return panel.evaluate(() => document.querySelector("canvas.drum-face").toDataURL());
  };
  assert.ok((await shot([0, -0.8])) === (await shot([-0.8])), "partial redraw left something stale");
});
