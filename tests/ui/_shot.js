const h = require(process.cwd() + "/harness.js");
(async () => {
  const app = await h.start();
  const page = await app.open({ width: 1280, height: 720 });
  await page.evaluate(() => openPage("mixer"));
  await page.waitForTimeout(600);
  await page.locator("#mixer").screenshot({ path: "/tmp/mixer.png" });
  console.log(page.errors);
  await (app.stop || app.close).call(app);
})();
