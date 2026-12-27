"use strict";

// ライセンスの画面: licenses.txt(「@@ 名前 | 種類」で区切る)を並べる。GPL の全文は build.bat が gpl.txt として置く
function licenseEntry(name, kind, body) {
  const entry = element("details"), head = element("summary"), text = element("pre", "", body);
  head.append(element("span", "", name), element("small", "", kind));
  entry.append(head, text);
  return entry;
}

const readText = async (file) => {
  const response = await fetch(file);
  return response.ok ? response.text() : "";
};

let licensesLoaded = false;
async function showLicenses() {
  if (licensesLoaded) return;
  licensesLoaded = true;
  const [notices, gpl] = await Promise.all([readText("licenses.txt"), readText("gpl.txt")]);
  const entries = notices.split(/^@@ /m).filter(Boolean).map((block) => {
    const [title, ...lines] = block.split("\n");
    const [name, kind] = title.split("|").map((part) => part.trim());
    return licenseEntry(name, kind, lines.join("\n").trim());
  });
  if (gpl) entries.splice(1, 0, licenseEntry("GNU General Public License", "v3", gpl));
  $("licenses").replaceChildren(...entries);
}

document.querySelector('#settings-tabs [data-section="license"]').addEventListener("click", showLicenses);
