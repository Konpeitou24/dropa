"use strict";
// 録った音の音程を直す欄
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

const tell = async (page, data) => { await page.evaluate((d) => window.deliver(d), data); await page.waitForTimeout(80); };
const sent = (page) => page.evaluate(() => window.sent.join("\n"));
const clear = (page) => page.evaluate(() => { window.sent.length = 0; });
const pitch = Array.from({ length: 400 }, (_, f) => (f < 180 ? 57.4 + 0.4 * Math.sin(f / 3) : f < 200 ? 0 : 61.6 + 0.2 * Math.sin(f / 2)));
const note = (from, to, center) => ({ from, to, center, shift: 0, correct: 0, flat: 0, key: 0 });

for (const [width, height] of [[1920, 1080], [1366, 768], [1280, 720], [480, 800]]) {
  test(`pitch editor ${width}x${height}`, async () => {
    const page = await app.open({ width, height });
    await page.evaluate(() => {
      project.tracks.push({ id: 3, name: "", number: 1, audio: true, clips: [[0, 8, "r1"]], notes: [], volume: 1, pan: 0, mute: false, solo: false, column: -1, row: -1 });
      renderState({ ...project });
    });
    await clear(page);
    const area = page.locator('.track[data-id="3"] .lane .area');
    await area.click({ position: { x: 5, y: 6 } });
    await page.waitForTimeout(400);
    assert.match(await sent(page), /"pitch","id":3,"index":0/);
    await tell(page, { type: "pitch", id: 3, index: 0, sample: "r1", hop: 0.01, pitch, notes: [note(0, 180, 57.4), note(200, 400, 61.6)] });
    assert.ok(await page.locator("#tune-view").isVisible());
    assert.ok(await page.locator("#grid").isHidden());
    assert.equal(await page.evaluate(() => tuneHead), 0, "線は開いた直後から出る");

    // 選ばなければ、フォーカスしている小節の全部に効く(2小節目の音は変えない)
    await clear(page);
    await page.locator("#tune-correct").fill("100");
    assert.match(await sent(page), /"tunes":\[\{"note":0,"shift":0,"correct":1,"flat":0,"smooth":0\}\]/);

    // 塊を上へ引くと、吸着せずにその分だけ上がる
    const box = await page.locator("#tune-view").boundingBox();
    const first = await page.evaluate(() => tuneView.boxes[0]);
    await clear(page);
    await page.mouse.move(box.x + first.x + 8, box.y + first.y + first.height / 2);
    await page.mouse.down();
    await page.mouse.move(box.x + first.x + 8, box.y + first.y + first.height / 2 - first.height * 1.7, { steps: 4 });
    await page.mouse.up();
    const moved = JSON.parse((await sent(page)).split("\n")[0]).tunes.find((n) => n.note === 0);
    assert.ok(moved.shift > 1 && moved.shift !== Math.round(moved.shift), `shift ${moved.shift}`);
    await page.locator("#tune-flat").fill("60");
    await clear(page);
    await page.locator("#tune-smooth").fill("80");
    assert.match(await sent(page), /"smooth":0\.8/);

    const over = await page.evaluate(() => [document.documentElement.scrollWidth - innerWidth, document.documentElement.scrollHeight - innerHeight]);
    assert.deepEqual(over.map((v) => Math.max(0, v)), [0, 0]);
    const bar = await page.locator("#roll-bar").evaluate((n) => n.scrollWidth - n.clientWidth);
    assert.ok(bar <= 0, `bar overflows ${bar}`);
    const tops = await page.locator("#tune-tools label").evaluateAll((list) => new Set(list.map((n) => Math.round(n.getBoundingClientRect().top))).size);
    assert.ok(width < 1280 ? tops <= 3 : tops === 1, `sliders in ${tops} rows`);
    await page.screenshot({ path: `/tmp/i39/tune-${width}.png` });

    // 初めは4小節ぶん。中ボタンとホイールで動かせて、拡大もできる
    const view = () => page.evaluate(() => ({ from: tuneFrom, span: tuneSpan(), row: tuneView.row }));
    const first0 = await view();
    assert.ok(first0.span === 16 && first0.row <= 24, JSON.stringify(first0));
    await page.mouse.move(box.x + box.width / 2, box.y + box.height / 2);
    await page.mouse.down({ button: "middle" });
    await page.mouse.move(box.x + box.width / 4, box.y + box.height / 2, { steps: 3 });
    await page.mouse.up({ button: "middle" });
    assert.ok((await view()).from > first0.from, "middle drag pans");
    const panned = await view();
    await page.keyboard.down("Shift");
    await page.mouse.wheel(0, 200);
    await page.keyboard.up("Shift");
    await page.waitForTimeout(100);
    assert.ok((await view()).from > panned.from, "Shift+wheel pans");

    // 上の帯を押すと、そこへ再生位置が移る
    await clear(page);
    const ruler = await page.locator("#tune-ruler").boundingBox();
    const at = await view();
    await page.mouse.click(ruler.x + ruler.width / 2, ruler.y + ruler.height / 2);
    assert.equal(JSON.parse(await sent(page)).beat, Math.round(at.from + at.span / 2));

    // 端を押しても、見えている範囲の拍になる
    await clear(page);
    const edge = await view();
    await page.mouse.click(ruler.x + 1, ruler.y + ruler.height / 2);
    assert.equal(JSON.parse(await sent(page)).beat, Math.ceil(edge.from));

    // 外から位置が飛んだら見せに行き、自分で送った画面は引き戻さない
    const seek = (beat, playing = false) => page.evaluate(([b, p]) => renderTransport({ ...transport, beat: b, playing: p }), [beat, playing]);
    const shows = async (beat) => { const v = await view(); return beat >= v.from && beat <= v.from + v.span; };
    await seek(64);
    assert.ok(await shows(64), "飛んだ先が見える " + await page.evaluate(() => JSON.stringify({ tuneFrom, span: tuneSpan(), tuneHead, tuneSeeking, drag: !!tuneDrag, beat: transport.beat, open: tuning() })));
    await page.evaluate(() => panTune(0));
    await seek(64);
    assert.equal((await view()).from, 0);
    await page.evaluate(() => { transport.beat = 64; renderTransport({ ...transport, playing: true }); panTune(0); });
    await seek(65, true);
    assert.equal((await view()).from, 0, "再生中に送った画面は残る");
    await seek(65);

    // 打ち込みのトラックに移れば、鍵盤に戻る
    await page.locator('.track[data-id="2"] .lane .area').click({ position: { x: 5, y: 6 } });
    await page.waitForTimeout(400);
    assert.ok(await page.locator("#grid").isVisible());
    assert.ok(await page.locator("#tune").isHidden());
    assert.deepEqual(page.errors, []);
    await page.close();
  });
}
