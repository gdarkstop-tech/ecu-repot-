// Turns the SVG files that shots.cpp wrote into PNG pictures (960 x 640).
// Usage: node render.js <folder with the .svg files> <folder for the .png files>
const { chromium } = require('playwright');
const fs = require('fs');
const path = require('path');
(async () => {
  const [src, dst] = process.argv.slice(2).map(p => path.resolve(p));
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 960, height: 640 }, deviceScaleFactor: 1 });
  for (const f of fs.readdirSync(src).filter(n => n.endsWith('.svg'))) {
    await p.goto('file://' + path.join(src, f));
    await p.screenshot({ path: path.join(dst, f.replace('.svg', '.png')), clip: { x: 0, y: 0, width: 960, height: 640 } });
  }
  await b.close();
})();
