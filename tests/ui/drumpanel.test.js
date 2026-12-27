"use strict";
// ドラムサンプラーの画面(別ウィンドウ)
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

test("the drum sampler has its own window: the card and the roll button open it, pads play", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => { project.tracks[1].drum = true; renderTracks(); });
  await page.locator(".track").nth(1).locator(".sound-switch button").click();
  await page.evaluate(() => { window.sent.length = 0; });
  await page.locator("#sources .card-open").click();
  const sent = () => page.evaluate(() => window.sent.join("\n"));
  assert.match(await sent(), /panel show \{"type":"state","kind":"drum"/);
  assert.equal(await page.locator("#instrument-ui").isVisible(), true);
  await page.evaluate(() => { window.sent.length = 0; window.deliver({ type: "panel", action: "hit", id: project.tracks[1].id, pitch: 36 }); });
  await page.waitForFunction(() => window.sent.some((m) => m.includes('"audition"')));
  await page.evaluate(() => window.deliver({ type: "panel", action: "close", id: project.tracks[1].id }));
  await page.waitForFunction(() => window.sent.includes("panel hide"));
  assert.deepEqual(page.errors, []);
  for (const size of [{ width: 736, height: 307 }, { width: 1104, height: 460 }, { width: 480, height: 200 }]) {
    const panel = await app.open(size, "panel.html");
    await panel.evaluate(() => window.deliver({ type: "state", kind: "drum", id: 2, color: "#d98f6b",
      pads: [[36, "kick", "キック"], [38, "snare", "スネア"], [39, "clap", "クラップ"], [42, "closedHat", "ハット閉"], [45, "lowTom", "フロアタム"], [46, "openHat", "ハット開"], [49, "crash", "クラッシュ"], [51, "ride", "ライド"]].map(([pitch, key, name]) => ({ pitch, key, name })),
      text: { load: "読み込み", reset: "元の音", play: "鳴らす", add: "段を足す", close: "閉じる" } }));
    await panel.waitForFunction(() => window.sent.includes("drawn"));
    assert.equal(await panel.locator(".drum-pad").count(), 8);
    assert.equal(await panel.locator("#drum-panel.gl canvas").count(), 1, "the face is drawn on the GPU");
    await panel.locator(".drum-jack").click();
    assert.match(await panel.evaluate(() => window.sent.join()), /"action":"midi"/);
    await panel.evaluate(() => window.deliver({ type: "state", kind: "drum", id: 2, color: "#d98f6b", midi: { list: [{ id: "a", name: "USB MIDI Keyboard" }], selected: "" },
      pads: [[36, "kick", "キック"], [38, "snare", "スネア"], [39, "clap", "クラップ"], [42, "closedHat", "ハット閉"], [45, "lowTom", "フロアタム"], [46, "openHat", "ハット開"], [49, "crash", "クラッシュ"], [51, "ride", "ライド"]].map(([pitch, key, name]) => ({ pitch, key, name })),
      text: { load: "読み込み", reset: "元の音", play: "鳴らす", add: "段を足す", close: "閉じる", none: "機器なし" } }));
    await panel.waitForTimeout(250);
    const pop = await panel.evaluate(() => { const r = document.querySelector(".drum-devices").getBoundingClientRect(); return r.top >= 0 && r.right <= innerWidth && r.bottom <= document.querySelector(".drum-jack").getBoundingClientRect().top + 2; });
    assert.equal(pop, true, "the device list opens above the jack, inside the window");
    await panel.screenshot({ path: `/tmp/pop${size.width}.png` });
    await panel.locator(".drum-devices button").click();
    assert.match(await panel.evaluate(() => window.sent.join()), /"action":"midiPick","id":2,"device":"a"/);
    await panel.locator(".drum-screen").click();
    await panel.locator('.drum-pad[data-pitch="36"]').click();
    assert.match(await panel.evaluate(() => window.sent.join()), /"action":"hit","id":2,"pitch":36/);
    await panel.waitForTimeout(300);
    const over = await panel.evaluate(() => [...document.querySelectorAll("#drum-panel, .drum-keys, .drum-screen, .drum-tools")]
      .flatMap((n) => [n.scrollWidth - n.clientWidth, n.scrollHeight - n.clientHeight]).concat(document.documentElement.scrollHeight - innerHeight));
    await panel.screenshot({ path: `/tmp/drum${size.width}.png` });
    assert.deepEqual(over.filter((v) => v > 0), []);
    await panel.screenshot({ path: `/tmp/drum${size.width}.png` });
    // 段が増えるとキーは右へ並び、列だけが横に送れる。縦にははみ出さない
    await panel.locator(".drum-add").click();
    assert.match(await panel.evaluate(() => window.sent.join()), /"action":"add"/);
    await panel.evaluate(() => window.deliver({ type: "state", kind: "drum", id: 2, color: "#6fb7d6",
      pads: Array.from({ length: 22 }, (_, i) => ({ pitch: 84 + i, key: "custom", name: `ドラム${i + 1}`, file: i ? undefined : "a.wav" })),
      text: { load: "読み込み", reset: "元の音", play: "鳴らす", add: "段を足す", close: "閉じる" } }));
    await panel.waitForFunction(() => document.querySelectorAll(".drum-pad").length === 22);
    const strip = await panel.evaluate(() => { const k = document.querySelector(".drum-keys"); return [k.scrollWidth > k.clientWidth, k.scrollHeight - k.clientHeight]; });
    assert.deepEqual(strip, [true, 0]);
    await panel.screenshot({ path: `/tmp/many${size.width}.png` });
    assert.deepEqual(panel.errors, []);
  }
});
