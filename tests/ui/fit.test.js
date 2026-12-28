"use strict";
// トラックの行は、欄の幅をどこまで変えても部品が重ならない
const test = require("node:test");
const assert = require("node:assert/strict");
const { start } = require("./harness");

let app;
test.before(async () => { app = await start(); });
test.after(async () => { await app.stop(); });

const overlaps = () => [...document.querySelectorAll("#tracks .track-head")].flatMap((head, row) => {
  const box = (n) => n.getBoundingClientRect();
  const parts = [...head.querySelectorAll(".ms, .vol, .sound-switch button")];
  const found = [];
  parts.forEach((a, i) => {
    if (box(a).right > box(head).right + 0.5) found.push(`row ${row}: ${a.className} sticks out`);
    for (const b of parts.slice(i + 1)) {
      const x = Math.min(box(a).right, box(b).right) - Math.max(box(a).left, box(b).left);
      const y = Math.min(box(a).bottom, box(b).bottom) - Math.max(box(a).top, box(b).top);
      if (x > 0.5 && y > 0.5) found.push(`row ${row}: ${a.className || a.dataset.mode} / ${b.className || b.dataset.mode}`);
    }
  });
  return found;
});

test("track rows never overlap at any column width", async () => {
  for (const size of [{ width: 1920, height: 1080 }, { width: 1280, height: 720 }, { width: 480, height: 700 }]) {
    const page = await app.open(size);
    await page.evaluate(() => {
      project.tracks[0].drum = true;
      project.tracks[1].bass808 = true;
      for (const track of project.tracks) track.volume = -48.5;
      renderTracks();
      for (const item of document.querySelectorAll(".track")) {
        const track = trackOf(Number(item.dataset.id));
        item.showSound(track);
        item.showVolume(track.volume);
      }
    });
    for (const style of ["studio", "kawaii"]) {
      await page.evaluate((name) => applyStyle(name), style);
      for (let width = 9; width <= 24; width += 0.5) {
        await page.evaluate((w) => { headWidth = Math.max(kMinHead, w); applyPanels(); }, width);
        const found = await page.evaluate(overlaps);
        assert.deepEqual(found, [], `${size.width} ${style} ${width}rem`);
      }
    }
  }
});
