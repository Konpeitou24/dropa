const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(() => app.stop());

const settle = (page) => page.waitForTimeout(500);  // animations are short

async function openRoll(page, lane) {
  await page.locator(".lane").nth(lane).click({ position: { x: 8, y: 8 } });
  await settle(page);
}

// How many bars fit in the visible width of the piano roll
const visibleBars = (page) => page.evaluate(() => {
  const view = document.querySelector("#roll-scroll").clientWidth - document.querySelector("#keys").offsetWidth;
  return view / (document.querySelector("#grid").offsetWidth / ((focus.to - focus.from) / 4));
});

for (const [width, height] of [[800, 500], [1280, 720], [1366, 768], [1920, 1080]]) {
  test(`no stray scrolling at ${width}x${height}`, async () => {
    const page = await app.open({ width, height });
    await openRoll(page, 1);
    const overflow = await page.evaluate(() => [document.body, document.querySelector("#roll")]
      .map((node) => [node.scrollWidth - node.clientWidth, node.scrollHeight - node.clientHeight]));
    assert.deepEqual(overflow, [[0, 0], [0, 0]]);
    assert.deepEqual(page.errors, []);
  });
}

test("a long range starts with 8 bars in view, and the setting changes it", async () => {
  const page = await app.open();
  await openRoll(page, 1);
  await page.evaluate(() => { setFocus(focus.track, 0, 96); openRoll(); });
  await settle(page);
  assert.ok(Math.abs((await visibleBars(page)) - 8) < 0.2);
  await page.click('[data-area="env"]');
  await page.click('[data-page="look"]');
  await page.click('[data-section="roll"]');
  await page.click('[data-bars="16"]');
  assert.ok(Math.abs((await visibleBars(page)) - 16) < 0.3);
});

test("a one-bar range is not stretched into huge drum cells", async () => {
  const page = await app.open({ width: 1920, height: 1080 });
  await openRoll(page, 0);
  await page.evaluate(() => { project.tracks[0].drum = true; project.tracks[0].pads = {}; setFocus(focus.track, 4, 8); openRoll(); });
  await settle(page);
  const size = await page.evaluate(() => ({
    bar: document.querySelector("#grid").offsetWidth / document.querySelector("#roll-scroll").clientWidth,
    row: parseFloat(getComputedStyle(document.querySelector("#keys").firstElementChild).height) / parseFloat(getComputedStyle(document.documentElement).fontSize),
    scroll: document.querySelector("#roll-scroll").scrollHeight - document.querySelector("#roll-scroll").clientHeight,
  }));
  assert.ok(size.bar < 0.55 && size.row <= 2.21 && size.scroll === 0, JSON.stringify(size));
  assert.deepEqual(page.errors, []);
});

test("+ adds a numbered drum row at once; double-click and right-click rename or change it", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await openRoll(page, 0);
  await page.evaluate(() => { project.tracks[0].drum = true; project.tracks[0].pads = {}; setFocus(focus.track, 4, 8); openRoll(); });
  await settle(page);
  const count = () => page.locator("#keys > .pad").count();
  assert.equal(await count(), 8);
  const last = () => page.evaluate(() => JSON.parse(window.sent.at(-1)));
  await page.click("#add-row");
  assert.equal(await page.locator(".menu").count(), 0);
  const added = await last();
  assert.deepEqual([added.type, added.rows.at(-1)], ["setRows", 84]);
  await page.evaluate((rows) => { project.tracks[0].rows = rows; openRoll(); }, added.rows);
  assert.equal(await page.locator("#keys > .pad").last().locator(".pad-name").textContent(), "Drum 1");
  assert.equal(await page.locator(".pad-load.wanted").count(), 1);
  await page.locator('#keys > .pad[data-pitch="84"] .pad-name').dblclick();
  await page.locator("#keys .name-input").fill("手拍子");
  await page.keyboard.press("Enter");
  assert.deepEqual([(await last()).type, (await last()).name], ["renamePad", "手拍子"]);
  await page.locator('#keys > .pad[data-pitch="84"]').click({ button: "right" });
  await page.getByRole("menuitem", { name: "内蔵の楽器を並べる…" }).click();
  await page.getByRole("menuitem", { name: "Tambourine" }).click();
  assert.ok((await last()).rows.includes(54));
  assert.deepEqual(page.errors, []);
});

test("a cymbal rings as a tail until you drag where it stops", async () => {
  const page = await app.open();
  await openRoll(page, 0);
  await page.evaluate(() => {
    Object.assign(project.tracks[0], { drum: true, pads: {}, ring: { 49: 2.2 }, notes: [[49, 0, 0.25, 0]] });
    openRoll();
  });
  await settle(page);
  const grid = await page.locator("#grid").boundingBox();
  const grip = await page.locator(".note.cymbal > .grip:not(.start)").boundingBox();
  await page.mouse.move(grip.x + grip.width / 2, grip.y + grip.height / 2);
  await page.mouse.down();
  await page.mouse.move(grid.x + grid.width * (1.5 / 4), grip.y + grip.height / 2, { steps: 5 });
  await page.mouse.up();
  assert.deepEqual(await page.evaluate(() => notes[0]), [49, 0, 1.5, 1, 100]);
  assert.deepEqual(page.errors, []);
});

test("right drag selects bars, and a right click on them opens the menu", async () => {
  const page = await app.open();
  const lane = await page.locator(".lane").nth(1).boundingBox();
  await page.mouse.move(lane.x + 10, lane.y + 10);
  await page.mouse.down({ button: "right" });
  await page.mouse.move(lane.x + 200, lane.y + 10, { steps: 5 });
  await page.mouse.up({ button: "right" });
  assert.equal(await page.locator(".menu").count(), 0);
  await page.mouse.click(lane.x + 100, lane.y + 10, { button: "right" });
  await page.locator(".menu").waitFor();
  assert.deepEqual(page.errors, []);
});

test("Tab opens and closes the mixer", async () => {
  const page = await app.open();
  await page.keyboard.press("Tab");
  assert.ok(await page.evaluate(() => mixerOpen()));
  await page.keyboard.press("Tab");
  assert.ok(!(await page.evaluate(() => mixerOpen())));
});

test("tabs keep their last page, and Tab moves between the pages of a tab", async () => {
  const page = await app.open();
  const current = () => page.evaluate(() => currentPage);
  await page.keyboard.press("Tab");
  await page.click('[data-area="env"]');
  await page.keyboard.press("Tab");
  assert.equal(await current(), "look");
  await page.click('[data-area="work"]');
  assert.equal(await current(), "mixer");
  await page.click('[data-area="env"]');
  assert.equal(await current(), "look");
  await page.keyboard.press("Space");
  assert.ok(await page.evaluate(() => window.sent.some((m) => m.includes("togglePlay"))));
  await page.keyboard.press("Escape");
  assert.equal(await current(), "mixer");
  assert.deepEqual(page.errors, []);
});

for (const [width, height] of [[480, 700], [800, 500], [1280, 720], [1366, 768], [1920, 1080]]) {
  test(`the header and the pages fit at ${width}x${height}`, async () => {
    const page = await app.open({ width, height });
    for (const [style, size] of [["studio", "medium"], ["studio", "large"], ["kawaii", "medium"], ["kawaii", "large"]]) {
      for (const name of ["edit", "mixer", "plugins", "look"]) {
        const bad = await page.evaluate(({ style, size, name }) => {
          applyStyle(style);
          applySize(size);
          $("title").textContent = "A very long project name for the header";
          openPage(name);
          const boxes = [...document.querySelectorAll("header > *, #island")].map((node) => [node.id || node.className || node.tagName, node, node.getBoundingClientRect()])
            .filter(([, , box]) => box.width);
          const found = [];
          for (const [a, na, x] of boxes) {
            if (x.right > innerWidth + 0.5) found.push(`${a} outside`);
            for (const [b, nb, y] of boxes) {
              if (a < b && !na.contains(nb) && !nb.contains(na) && x.left < y.right - 0.5 && y.left < x.right - 0.5) found.push(`${a} overlaps ${b}`);
            }
          }
          if (document.body.scrollWidth > innerWidth) found.push("body scrolls");
          return found;
        }, { style, size, name });
        assert.deepEqual(bad, [], `${style} ${size} ${name}`);
      }
    }
    assert.deepEqual(page.errors, []);
  });
}

test("the settings tabs show one group of settings at a time", async () => {
  const page = await app.open();
  await page.click('[data-area="env"]');
  await page.click('[data-page="look"]');
  const shown = () => page.locator("#settings [role=group]:visible h3").allInnerTexts();
  assert.deepEqual(await shown(), ["スタイル", "大きさ", "4カウント", "レベルメーター"]);
  await page.click('[data-section="roll"]');
  assert.deepEqual(await shown(), ["横幅の初期値", "キーの表示", "主音の色分け", "中ボタンで引く感度"]);
  await page.click('[data-section="chord"]');
  assert.deepEqual(await shown(), ["コードの予想"]);
  assert.deepEqual(page.errors, []);
});

test("the mark under the selected tab follows the selection", async () => {
  const page = await app.open();
  await page.click('[data-area="env"]');
  for (const [click, list] of [['[data-page="look"]', "#nav-pages"], ['[data-section="chord"]', "#settings-tabs"], ['[data-area="work"]', "#nav-areas"]]) {
    await page.click(click);
    await settle(page);
    const gap = await page.evaluate((id) => {
      const node = document.querySelector(id), tab = node.querySelector('[aria-selected="true"]');
      const mark = getComputedStyle(node, "::after");
      return [parseFloat(mark.width) - tab.offsetWidth, parseFloat(mark.translate) - tab.offsetLeft];
    }, list);
    assert.ok(gap.every((value) => Math.abs(value) < 1.5), `${list} ${gap}`);
  }
  assert.deepEqual(page.errors, []);
});

test("the plug-in manager lists, filters, stars and closes", async () => {
  const page = await app.open();
  await page.click('[data-area="env"]');
  await page.locator("#plugin-list li").first().waitFor();
  await page.locator("#plugin-list .star").first().click();
  assert.equal(await page.locator('[data-tab="favorite"] small').innerText(), "1");
  await page.fill("#plugins-search", "syn");
  assert.equal(await page.locator("#plugin-list li").count(), 1);
  await page.keyboard.press("Escape");
  await page.locator("#plugins").waitFor({ state: "hidden" });  // it slides away first
  assert.deepEqual(page.errors, []);
});

test("no source file grows past 600 lines", () => {
  const fs = require("node:fs"), path = require("node:path");
  const root = path.join(__dirname, "..", "..");
  const long = ["ui", "src", "tests"].flatMap((folder) => fs.readdirSync(path.join(root, folder), { recursive: true })
    .map((name) => path.join(folder, name)))
    .filter((name) => !name.includes("node_modules") && /\.(cpp|h|js|css|html)$/.test(name))
    .filter((name) => fs.readFileSync(path.join(root, name), "utf8").split("\n").length > 600);
  assert.deepEqual(long, []);
});

test("the tempo changes by wheel and drag, committing once", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await openRoll(page, 0);
  await page.evaluate(() => { window.commits = 0; document.querySelector("#bpm").addEventListener("change", () => window.commits++); });
  const box = await page.locator("#bpm").boundingBox();
  const before = Number(await page.inputValue("#bpm"));
  await page.mouse.move(box.x + box.width / 2, box.y + box.height / 2);
  await page.mouse.down();
  await page.mouse.move(box.x + box.width / 2, box.y + box.height / 2 - 40, { steps: 8 });
  assert.equal(Number(await page.inputValue("#bpm")), before + 10);
  await page.mouse.up();
  assert.equal(await page.evaluate(() => window.commits), 1);
  assert.deepEqual(page.errors, []);
});

test("tracks are reordered by dragging, swapping rows as you go", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await openRoll(page, 0);
  const order = () => page.locator("#tracks .track:not(.leaving)").evaluateAll((rows) => rows.map((r) => r.dataset.id).join());
  const before = await order();
  const name = await page.locator("#tracks .track .track-grip").first().boundingBox();
  const second = await page.locator("#tracks .track").nth(1).boundingBox();
  const x = name.x + name.width / 2;
  await page.mouse.move(x, name.y + name.height / 2);
  await page.mouse.down();
  await page.mouse.move(x + 500, second.y + second.height / 2 + 4, { steps: 6 });
  const lefts = await page.locator("#tracks .track").evaluateAll((rows) => rows.map((r) => r.getBoundingClientRect().x));
  assert.equal(new Set(lefts).size, 1, "rows never move sideways");
  await page.waitForTimeout(300);
  const tops = await page.locator("#tracks .track").evaluateAll((rows) => rows.map((r) => r.getBoundingClientRect().y));
  assert.ok(tops[0] > tops[1], "the rows have swapped before the button is released");
  await page.screenshot({ path: "/tmp/reorder.png" });
  await page.mouse.up();
  assert.equal(await order(), before.split(",").reverse().join());
  assert.equal(await page.locator(".carried").count(), 0);
  await page.locator("#tracks .track .name").first().dblclick();
  assert.equal(await page.locator("#tracks .name-input").count(), 1);
  assert.deepEqual(page.errors, []);
});

test("note size stays put when panels resize, and Ctrl+wheel zooms both ways", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await openRoll(page, 0);
  await page.evaluate(() => { project.tracks[0].drum = true; project.tracks[0].pads = {}; setFocus(focus.track, 4, 8); openRoll(); });
  await settle(page);
  const size = () => page.evaluate(() => [document.querySelector("#keys > .pad").offsetHeight, document.querySelector("#grid").offsetWidth]);
  const before = await size();
  await page.evaluate(() => { rollShare = 0.8; applyPanels(); });
  await settle(page);
  assert.deepEqual(await size(), before);
  const grid = await page.locator("#grid").boundingBox();
  await page.mouse.move(grid.x + 40, grid.y + 40);
  const zoom = async (delta, shift) => {
    await page.keyboard.down("Control");
    if (shift) await page.keyboard.down("Shift");
    await page.mouse.wheel(0, delta);
    if (shift) await page.keyboard.up("Shift");
    await page.keyboard.up("Control");
    await settle(page);
    return size();
  };
  assert.ok((await zoom(100))[0] < before[0], "rows shrink");
  assert.ok((await zoom(-100, false))[0] >= before[0] - 1, "rows grow back");
  assert.ok((await zoom(100, true))[1] < before[1], "a short range can be narrowed");
  assert.ok((await zoom(-100, true))[1] > before[1] - 2, "and widened");
  assert.deepEqual(page.errors, []);
});

test("text uses only the four sizes of the type scale", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await openRoll(page, 0);
  const odd = await page.evaluate(() => {
    const root = parseFloat(getComputedStyle(document.documentElement).fontSize);
    const steps = [0.75, 0.85, 1, 1.3].map((step) => step * root);
    return [...document.querySelectorAll("body *")]
      .filter((el) => [...el.childNodes].some((node) => node.nodeType === 3 && node.textContent.trim()))
      // hidden pages too: their computed size is already what they will show
      .filter((el) => !el.closest("svg, script, style"))
      .map((el) => [el.id || el.className || el.tagName, parseFloat(getComputedStyle(el).fontSize)])
      .filter(([, size]) => !steps.some((step) => Math.abs(step - size) < 0.05));
  });
  assert.deepEqual(odd, []);
});

test("meter colors stay at fixed levels instead of stretching with the sound", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const bar = await page.evaluate(() => {
    renderMeters({ tracks: [[0.1, 0.1], [0.1, 0.1]], master: [0.1, 0.1] });
    return new Promise((done) => requestAnimationFrame(() => requestAnimationFrame(() => {
      const style = getComputedStyle(document.querySelector("#master-track .meter i"));
      done({ transform: style.transform, clip: style.clipPath });
    })));
  });
  assert.equal(bar.transform, "none");
  assert.match(bar.clip, /inset/);
});

test("hints use the app's own tooltip, never the system one", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await openRoll(page, 0);
  await page.locator("#metronome").hover();
  await page.locator("#tooltip").waitFor({ state: "visible" });
  assert.equal(await page.locator("#metronome").getAttribute("title"), null);
  assert.ok((await page.locator("#tooltip").textContent()).length > 0);
  // the tooltip hugs the cursor: just above it, or just below it at the top edge
  const near = async (selector, fx, fy) => {
    await page.mouse.move(0, 400);
    const box = await page.locator(selector).boundingBox();
    const x = box.x + box.width * fx, y = box.y + box.height * fy;
    await page.mouse.move(x, y);
    await page.locator("#tooltip").waitFor({ state: "visible" });
    return { y, shown: await page.locator("#tooltip").boundingBox() };
  };
  const low = await near("#roll-close", 0.5, 0.8);
  // shortcut keys sit apart from the text, and follow the current assignment
  assert.deepEqual(await page.locator("#tooltip kbd").allInnerTexts(), ["Esc"]);
  assert.equal(await page.locator("#tooltip > span").first().innerText(), "閉じる");
  await page.evaluate(() => { customKeys = { "transport.toggle": ["KeyP"] }; showShortcutTitles(); });
  await near("#play", 0.5, 0.5);
  assert.deepEqual(await page.locator("#tooltip kbd").allInnerTexts(), ["P"]);
  assert.ok(Math.abs(low.y - (low.shown.y + low.shown.height) - 6) < 2);
  const high = await near("#metronome", 0.5, 0.3);
  assert.ok(Math.abs(high.shown.y - high.y - 22) < 2);
});

test("the peak lamp lights above 0 dB, per side, and goes out by itself shortly after", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const lit = () => page.evaluate(() => [...document.querySelectorAll(".row-lamps .lamp")].map((node) => node.classList.contains("over")));
  const feed = (peak) => page.evaluate((value) => renderMeters({ tracks: [[0, 0], [0, 0]], master: [0.5, 0.5], truePeak: { tracks: [[0, 0], [0, 0]], master: [value, 0] } }), peak);
  await feed(0.99);
  assert.deepEqual(await lit(), [false, false]);
  await feed(1.05);
  await feed(0.2);
  assert.deepEqual(await lit(), [true, false]);  // still held, and only the left side
  await page.waitForTimeout(700);
  assert.deepEqual(await lit(), [false, false]);
});

test("lamp hold and fade times can be changed in the settings", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.click('[data-area="env"]');
  await page.click('[data-page="look"]');
  assert.equal(await page.locator("#meter-hold-value").innerText(), "0.5秒");
  assert.equal(await page.locator("#meter-fade-value").innerText(), "0.0秒");
  await page.waitForTimeout(300);  // the settings are still sliding in
  const box = await page.locator("#meter-hold").boundingBox();
  await page.mouse.click(box.x + box.width * 0.5, box.y + box.height / 2);
  assert.equal(await page.locator("#meter-hold-value").innerText(), "1.5秒");
  await page.locator("#meter-fade").press("ArrowRight");
  assert.equal(await page.locator("#meter-fade-value").innerText(), "0.1秒");
  await page.click("#meter-reset");
  assert.equal(await page.locator("#meter-hold-value").innerText(), "0.5秒");
  assert.deepEqual(page.errors, []);
});

test("shortcuts can be reassigned, swapping with whatever used the same keys", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.click('[data-area="env"]');
  await page.click('[data-page="look"]');
  await page.click('[data-section="keys"]');
  const chip = (command) => page.locator(`[data-command="${command}"]`);
  await chip("edit.copy").click();
  await page.keyboard.press("Control+x");
  assert.equal(await chip("edit.copy").innerText(), "Ctrl+X");
  assert.equal(await chip("edit.cut").innerText(), "Ctrl+C");
  await chip("wheel.scrollX").click();
  await page.keyboard.down("Alt");
  await page.mouse.wheel(0, 100);
  await page.keyboard.up("Alt");
  assert.equal(await chip("wheel.scrollX").innerText(), "Alt+ホイール");
  await chip("transport.toggle").click();
  await page.keyboard.press("KeyP");
  await page.evaluate(() => { window.sent.length = 0; });
  await page.keyboard.press("KeyP");
  assert.match(await page.evaluate(() => JSON.stringify(window.sent)), /togglePlay/);
  await page.click("#keys-reset");
  assert.equal(await chip("edit.copy").innerText(), "Ctrl+C");
  assert.deepEqual(page.errors, []);
});

test("the assigned wheel keys drive the piano roll", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await openRoll(page, 0);
  await page.evaluate(() => { customKeys = { "wheel.scrollX": ["Alt"] }; });
  const box = await page.locator("#roll-scroll").boundingBox();
  await page.mouse.move(box.x + box.width / 2, box.y + box.height / 2);
  const zoom = () => page.evaluate(() => document.querySelector("#grid").getBoundingClientRect().width);
  await page.keyboard.down("Control");
  await page.keyboard.down("Shift");
  for (let i = 0; i < 12; i++) await page.mouse.wheel(0, -100);
  await page.keyboard.up("Shift");
  await page.keyboard.up("Control");
  await settle(page);
  assert.ok(await zoom() > box.width);
  const left = () => page.evaluate(() => document.querySelector("#roll-scroll").scrollLeft);
  const before = await left();
  await page.keyboard.down("Alt");
  await page.mouse.wheel(0, 200);
  await page.keyboard.up("Alt");
  await settle(page);
  assert.ok(await left() > before);
});

// boot.js が「準備完了」を送るので、後ろにスクリプトがあると、定義される前に状態が届く
test("boot.js is the last script, so no state arrives before everything is defined", () => {
  const html = require("node:fs").readFileSync(require("node:path").join(__dirname, "..", "..", "ui", "index.html"), "utf8");
  assert.equal([...html.matchAll(/<script src="([^"]+)"/g)].at(-1)[1], "boot.js");
});

test("switching pages keeps the old page underneath until the new one covers it", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const visible = (id) => page.locator(id).isVisible();
  await page.click('[data-area="env"]');
  await page.click('[data-page="plugins"]');
  await page.waitForTimeout(400);
  await page.evaluate(() => openPage("look"));
  assert.deepEqual([await visible("#plugins"), await visible("#settings")], [true, true]);
  await page.waitForTimeout(400);
  assert.deepEqual([await visible("#plugins"), await visible("#settings")], [false, true]);
  await page.evaluate(() => openPage("edit"));
  await page.waitForTimeout(400);
  await page.evaluate(() => openPage("mixer"));
  assert.deepEqual([await visible("#arrange"), await visible("#mixer")], [true, true]);
  await page.waitForTimeout(400);
  assert.deepEqual([await visible("#arrange"), await visible("#mixer")], [false, true]);
  for (const name of ["edit", "look", "mixer", "plugins", "edit"]) await page.evaluate((to) => openPage(to), name);
  await page.waitForTimeout(400);
  assert.deepEqual([await visible("#arrange"), await visible("#mixer"), await visible("#plugins"), await visible("#settings")], [true, false, false, false]);
  assert.deepEqual(page.errors, []);
});

test("switching over and over never piles up screens or animations", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const count = () => page.evaluate(() => [document.querySelectorAll("*").length,
    document.getAnimations().filter((a) => a.effect.target?.matches("#mixer, #plugins, #settings")).length]);
  const hammer = () => page.evaluate(() => {
    for (let i = 0; i < 200; i++) openPage(["mixer", "look", "plugins", "edit"][i % 4]);
    openPage("mixer");
  });
  await hammer();
  await page.waitForTimeout(600);
  const [nodes] = await count();
  await hammer();
  assert.ok((await count())[1] <= 1);  // only the latest switch is moving
  await page.waitForTimeout(600);
  assert.deepEqual(await count(), [nodes, 0]);
  assert.deepEqual(page.errors, []);
});

test("the source tree opens at the right edge, keeps the roll, and closes with Escape", async () => {
  for (const size of [{ width: 1280, height: 720 }, { width: 800, height: 500 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate(() => { setFocus(project.tracks[1].id, 0, 4); openRoll(); });
    await page.waitForTimeout(400);
    const width = await page.evaluate(() => $("grid").offsetWidth);
    const row = page.locator(".track").nth(1);
    assert.equal(await row.locator(".sound-switch button").count(), 1);
    await row.locator(".sound-switch button").click();
    await page.locator("#sources-list .branch").first().waitFor();
    assert.equal(await page.locator("#grid").isVisible(), true);
    assert.deepEqual(await page.locator("#sources .fold b").allInnerTexts(), ["Synth", "Guitar", "Keyboard", "Bass", "Drums", "Other"]);
    assert.equal(await page.locator("#sources .leaf.picked b").innerText(), "仮音源");
    assert.equal(await page.locator("#sources", { hasText: "808" }).count(), 0);
    await page.locator('#sources .fold[data-category="synth"]').click();
    assert.equal(await page.locator("#sources .leaf.picked").count(), 0);
    await page.locator('#sources .fold[data-category="synth"]').click();
    await page.locator('#sources-tabs [data-mode="sampler"]').click();
    assert.deepEqual(await page.locator("#sources .sampler-card b").allInnerTexts(), ["ドラムサンプラー", "録音"]);
    assert.ok((await page.locator("#sources .sampler-card .art").first().boundingBox()).width > 180);
    await page.evaluate(() => { window.sent.length = 0; });
    await page.locator("#sources .card-pick").first().dblclick();
    assert.match(await page.evaluate(() => window.sent.join()), /"setDrum".*"drum":true/);
    const over = await page.evaluate(() => [...document.querySelectorAll(".track-head, #sources, #sources header, #sources-list")].map((n) => n.scrollWidth - n.clientWidth)
      .concat(document.documentElement.scrollHeight - innerHeight));
    assert.deepEqual(over.filter((v) => v > 0), []);
    await page.keyboard.press("Escape");
    assert.equal(await page.locator("#sources").isVisible(), false);
    assert.equal(await page.evaluate(() => $("grid").offsetWidth), width);
    assert.deepEqual(page.errors, []);
  }
});

test("a press anywhere else closes the source tree without adding a note", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => { setFocus(project.tracks[1].id, 0, 4); openRoll(); });
  await page.waitForTimeout(400);
  const button = page.locator(".track").nth(1).locator(".sound-switch button");
  await button.click();
  await page.locator("#sources-name").click();
  assert.equal(await page.locator("#sources").isVisible(), true);
  await page.evaluate(() => { window.sent.length = 0; });
  const grid = await page.locator("#grid").boundingBox();
  await page.mouse.click(grid.x + 30, grid.y + 30);
  assert.equal(await page.locator("#sources").isVisible(), false);
  assert.doesNotMatch(await page.evaluate(() => window.sent.join()), /Notes|addNote/);
  await button.click();
  await page.locator(".track .name").first().click();
  assert.equal(await page.locator("#sources").isVisible(), false);
  assert.deepEqual(page.errors, []);
});

test("renaming a track shows the old name selected, and typing replaces it visibly", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  for (const style of ["studio", "kawaii"]) {
    await page.evaluate((name) => applyStyle(name), style);
    await page.locator(".track .name").nth(1).dblclick();
    const input = page.locator(".track .name-input");
    assert.equal(await input.evaluate((i) => i.value.slice(i.selectionStart, i.selectionEnd)), "Chords");
    assert.ok((await input.boundingBox()).width > 80, `${style}: the field must be wide enough to read`);
    await page.keyboard.type("Lead");
    assert.equal(await input.inputValue(), "Lead");
    await page.keyboard.press("Escape");
  }
  assert.deepEqual(page.errors, []);
});

test("the 808 track asks for its panel window and applies what is done there", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => { window.sent.length = 0; project.tracks[1].bass808 = true; renderTracks(); });
  const sent = () => page.evaluate(() => window.sent.join("\n"));
  const button = ".track:nth-child(2) .sound-open";
  await page.click(button);
  assert.ok(await page.locator("#roll").isHidden());
  assert.match(await sent(), /panel show \{"type":"state","id":/);
  await page.evaluate(() => { window.sent.length = 0; window.deliver({ type: "panel", action: "knob", id: project.tracks[1].id, index: 3, value: 0.5 }); });
  await page.waitForFunction(() => window.sent.some((m) => m.includes('"set808"')));
  await page.click(button);
  assert.match(await sent(), /panel hide/);
  await page.click(button);
  await page.evaluate(() => { window.sent.length = 0; window.deliver({ type: "panel", action: "close" }); });
  await page.waitForFunction(() => window.sent.includes("panel hide"));
  assert.deepEqual(page.errors, []);
});

test("the panel window draws the 808, turns knobs and hands keys back", async () => {
  for (const size of [{ width: 736, height: 307 }, { width: 1104, height: 460 }, { width: 480, height: 200 }]) {
    const page = await app.open(size, "panel.html");
    await page.evaluate(() => window.deliver({ type: "state", id: 2, values: [0.5, 0.5, 0.5, 0.5, 0.5] }));
    await page.waitForFunction(() => view.state.renderer && !view.state.frame && view.state.lcd === "READY");
    await page.waitForFunction(() => window.sent.includes("drawn"));
    assert.ok(await page.evaluate(() => {  // 立体が実際に描けている(真ん中の画素が塗られている)
      const gl = view.node.querySelector("canvas").getContext("webgl2"), pixel = new Uint8Array(4);
      gl.readPixels(720, 300, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
      return pixel[3] === 255;
    }));
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth - innerWidth + document.documentElement.scrollHeight - innerHeight), 0);
    await page.evaluate(() => { window.sent.length = 0; });
    await page.focus('[data-knob="drive"]');
    await page.keyboard.press("ArrowUp");
    await page.keyboard.press("Space");
    await page.click(".bass-close");
    const sent = await page.evaluate(() => window.sent.join("\n"));
    assert.match(sent, /"action":"knob","id":2,"index":3,"value":0.52/);
    assert.match(sent, /"action":"key".*"code":"Space"/);
    assert.match(sent, /"action":"close"/);
    assert.deepEqual(page.errors, []);
  }
});

test("text selection and caret follow the theme, not the browser default", async () => {
  const page = await app.open({ width: 1280, height: 720 });
  const [selection, caret] = await page.evaluate(() => [
    getComputedStyle(document.getElementById("bpm"), "::selection").backgroundColor,
    getComputedStyle(document.getElementById("bpm")).caretColor,
  ]);
  assert.notEqual(selection, "rgba(0, 0, 0, 0)");
  assert.notEqual(caret, "rgb(233, 235, 255)");
  assert.deepEqual(page.errors, []);
});
