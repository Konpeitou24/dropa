"use strict";
// オートメーショントラック: 追加の画面の「オートメーション」タブ、線の編集、出力先の切り替え
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

const strip = { volume: 1, pan: 0, mute: false, solo: false, column: -1, row: -1, drum: false, clips: [], inserts: [], sends: {} };
const song = (points) => ({ name: "a", path: "a", bpm: 120, master: 1, inserts: [], sends: [], transpose: [],
  tracks: [{ ...strip, id: 1, name: "lead", number: 1, notes: [[60, 0, 4, 0, 100]], automation: false, points: [], output: 2 },
    { ...strip, id: 2, name: "", number: 1, notes: [], automation: true, points, output: 0 }] });
const sent = (page) => page.evaluate(() => window.sent.filter((m) => m[0] === "{").map((m) => JSON.parse(m)));

test("an automation track is chosen, drawn and used as an output", async () => {
  for (const size of [{ width: 1366, height: 768 }, { width: 1280, height: 720 }, { width: 1920, height: 1080 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate((state) => renderState(state), song([[0, 1], [4, 1], [16, 0]]));
    const rows = page.locator("#tracks .track");
    assert.equal(await rows.nth(1).locator(".auto-point").count(), 3);
    assert.equal(await rows.nth(1).locator(".vol").isVisible(), false);
    assert.equal(await rows.nth(1).locator(".output").isVisible(), false);

    // 出力先をマスターへ戻す
    await rows.nth(0).locator(".output.routed").click();
    await page.getByRole("menuitem", { name: "マスター" }).click();
    assert.deepEqual((await sent(page)).filter((m) => m.type === "setOutput").at(-1), { type: "setOutput", id: 1, target: 0 });

    // 追加の画面のタブから選ぶ
    await rows.nth(0).locator(".sound-switch button").first().click();
    await page.locator('#sources-tabs [data-mode="automation"]').click();
    await page.screenshot({ path: `/tmp/automation-tab-${size.width}.png` });
    await page.getByRole("button", { name: "ボリュームオートメーション", exact: true }).dblclick();
    assert.deepEqual((await sent(page)).filter((m) => m.type === "setAutomationTrack").at(-1), { type: "setAutomationTrack", id: 1 });
    await page.locator("#sources-close").click();

    // 空いた所を押すと点が増え、右クリックで消える
    const box = await rows.nth(1).locator(".automation").boundingBox();
    await page.mouse.click(box.x + box.width * 0.75, box.y + box.height * 0.6);
    let last = (await sent(page)).filter((m) => m.type === "setAutomation").at(-1);
    assert.equal(last.points.length, 4);
    assert.equal(last.commit, true);
    await page.screenshot({ path: `/tmp/automation-${size.width}.png` });
    const added = last.points.findIndex((p) => ![0, 4, 16].includes(p[0]));
    await rows.nth(1).locator(".auto-point").nth(added).click({ button: "right" });
    last = (await sent(page)).filter((m) => m.type === "setAutomation").at(-1);
    assert.equal(last.points.length, 3);

    // 点を引くと動く
    const dot = await rows.nth(1).locator(".auto-point").nth(1).boundingBox();
    await page.mouse.move(dot.x + dot.width / 2, dot.y + dot.height / 2);
    await page.mouse.down();
    await page.mouse.move(dot.x + dot.width / 2 + 40, dot.y + dot.height / 2 + 6, { steps: 4 });
    await page.mouse.up();
    last = (await sent(page)).filter((m) => m.type === "setAutomation").at(-1);
    assert.ok(last.points[1][0] > 4 && last.points[1][1] < 1, `${size.width} ${JSON.stringify(last.points)}`);

    const extra = await page.evaluate(() => [document.documentElement, $("tracks"), ...$("tracks").querySelectorAll(".track-head")]
      .map((node) => [node.scrollWidth - node.clientWidth, node.scrollHeight - node.clientHeight]));
    for (const [x, y] of extra) assert.ok(x <= 0 && y <= 0, JSON.stringify(extra));
    assert.deepEqual(page.errors, []);
  }
});

test("the three tabs of the source pane stay on one line", async () => {
  const page = await app.open({ width: 1366, height: 768 });
  await page.evaluate((state) => renderState(state), song([]));
  await page.locator("#tracks .track").nth(1).locator(".sound-switch button").first().click();
  await page.waitForTimeout(400);
  const [heights, extra] = await page.evaluate(() => [[...$("sources-tabs").children].map((tab) => tab.offsetHeight),
    $("sources-tabs").scrollWidth - $("sources-tabs").clientWidth]);
  assert.equal(new Set(heights).size, 1);
  assert.ok(heights[0] < 40 && extra <= 0, `${heights} ${extra}`);
  await page.screenshot({ path: "/tmp/automation-tabs.png" });
});

test("a long track name is cut off instead of widening the row", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1366, height: 768 }, { width: 1280, height: 720 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    const state = song([]);
    state.tracks[0].name = "とても長いバッキングピアノ伴奏のトラック名前 Long Track Name";
    await page.evaluate((value) => renderState(value), state);
    await page.waitForTimeout(100);
    const extra = await page.evaluate(() => [...document.querySelectorAll("#tracks .track-head")].map((head) => head.scrollWidth - head.clientWidth));
    assert.deepEqual(extra, [0, 0], `${size.width}`);
  }
});
