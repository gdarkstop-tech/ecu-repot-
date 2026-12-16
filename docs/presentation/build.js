// BMO project presentation (pptxgenjs, structured deck): writes BMO_Presentation.pptx.
// Needs: npm install pptxgenjs react react-dom react-icons sharp
// Run: node build.js [output.pptx]. Set BMO_APPLY_THEME to the path of an apply_theme.js
// (pptx skill) to write the BMO colours into the theme; without it the slides still use them.
const path = require("path");
const pptxgen = require("pptxgenjs");
const React = require("react");
const RDS = require("react-dom/server");
const sharp = require("sharp");
const fa = require("react-icons/fa");
const applyTheme = process.env.BMO_APPLY_THEME ? require(process.env.BMO_APPLY_THEME).applyTheme : null;

const REPO = path.join(__dirname, "..", "images");
const GIF = path.join(REPO, "screens", "anim");
const OUT = process.argv[2] || "BMO_Presentation.pptx";

// BMO's own screen colours (Display.h palette)
const HEX = { ink: "14242A", navy: "182D3A", white: "FFFFFF", tint: "EEF7F2", mint: "6ED7A7", yellow: "FFCD51",
  coral: "EF5E6B", pink: "F48D9E", soft: "36505F", softink: "346858", bezel: "0C171D", line: "C9DDD4" };
const THEME = {
  name: "BMO", headFontFace: "Calibri", bodyFontFace: "Calibri",
  colors: { dk1: HEX.ink, lt1: HEX.white, dk2: HEX.navy, lt2: HEX.tint, accent1: HEX.mint, accent2: HEX.yellow,
    accent3: HEX.coral, accent4: HEX.pink, accent5: HEX.soft, accent6: HEX.softink, hlink: "2E8B6A", folHlink: HEX.soft },
};

const pres = new pptxgen();
pres.layout = "LAYOUT_WIDE"; // 13.333 x 7.5 in
pres.theme = { headFontFace: THEME.headFontFace, bodyFontFace: THEME.bodyFontFace };
pres.title = "BMO: an AI robot friend";
pres.subject = "ESP32-S3 educational robot, firmware V20.0: hardware, software and project report";
pres.author = "BMO project";
const C = pres.SchemeColor;
const W = 13.333;

// ------------------------------------------------------------------ layouts
const kicker = (dark) => ({ placeholder: { options: { name: "kicker", type: "body", x: 0.6, y: 0.3, w: 9, h: 0.36,
  fontSize: 12, bold: true, charSpacing: 3, color: dark ? C.accent1 : C.accent6, margin: 0, valign: "middle" }, text: "" } });
const titlePh = (dark) => ({ placeholder: { options: { name: "title", type: "title", x: 0.6, y: 0.66, w: 12.1, h: 0.8,
  fontSize: 36, bold: true, color: dark ? C.background1 : C.text1, margin: 0, valign: "top", align: "left", fontFace: THEME.headFontFace }, text: "" } });
const footer = (dark) => ({ text: { text: "BMO  ·  ESP32-S3 AI robot  ·  project report", options: { x: 0.6, y: 7.02, w: 7, h: 0.3,
  fontSize: 10, color: dark ? C.accent1 : C.accent5, margin: 0 } } });
pres.defineSlideMaster({ title: "TITLE", background: { color: C.text2 }, objects: [
  { placeholder: { options: { name: "title", type: "title", x: 0.7, y: 1.55, w: 6.4, h: 1.5, fontSize: 72, bold: true,
    color: C.background1, margin: 0, valign: "bottom", align: "left" }, text: "" } },
  { placeholder: { options: { name: "body", type: "body", x: 0.7, y: 3.15, w: 6.2, h: 1.3, fontSize: 26,
    color: C.accent1, margin: 0, valign: "top", align: "left" }, text: "" } },
] });
pres.defineSlideMaster({ title: "CONTENT", background: { color: C.background1 }, objects: [kicker(false), titlePh(false), footer(false)],
  slideNumber: { x: 12.2, y: 7.02, w: 0.6, h: 0.3, fontSize: 10, color: C.accent5, align: "right" } });
pres.defineSlideMaster({ title: "CONTENT_DARK", background: { color: C.text2 }, objects: [kicker(true), titlePh(true), footer(true)],
  slideNumber: { x: 12.2, y: 7.02, w: 0.6, h: 0.3, fontSize: 10, color: C.accent1, align: "right" } });
pres.defineSlideMaster({ title: "CLOSING", background: { color: C.text2 }, objects: [
  { placeholder: { options: { name: "title", type: "title", x: 0.7, y: 2.0, w: 6.4, h: 1.3, fontSize: 60, bold: true,
    color: C.background1, margin: 0, valign: "bottom", align: "left" }, text: "" } },
  { placeholder: { options: { name: "body", type: "body", x: 0.7, y: 3.45, w: 6.2, h: 1.6, fontSize: 22,
    color: C.accent1, margin: 0, valign: "top", align: "left" }, text: "" } },
] });

// ------------------------------------------------------------------ helpers
const iconCache = {};
async function icon(name, color) {
  const k = name + color;
  if (!iconCache[k]) {
    const svg = RDS.renderToStaticMarkup(React.createElement(fa[name], { color: "#" + color, size: "256" }));
    iconCache[k] = "image/png;base64," + (await sharp(Buffer.from(svg)).resize(256, 256).png().toBuffer()).toString("base64");
  }
  return iconCache[k];
}
// an icon on a coloured disc
async function badge(s, name, x, y, d, disc, fg, id) {
  s.addShape(pres.shapes.OVAL, { x, y, w: d, h: d, fill: { color: disc }, line: { type: "none" }, objectName: id + " disc" });
  const p = d * 0.25;
  s.addImage({ data: await icon(name, fg), x: x + p, y: y + p, w: d - 2 * p, h: d - 2 * p, objectName: id + " icon", altText: id + " icon" });
}
// a picture of BMO's screen (3:2) inside a dark bezel: the deck's motif
function screen(s, path, x, y, w, id, dark) {
  const h = (w * 2) / 3, p = Math.max(0.1, w * 0.035);
  s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x: x - p, y: y - p, w: w + 2 * p, h: h + 2 * p, rectRadius: p * 1.4,
    fill: { color: HEX.bezel }, line: dark ? { color: HEX.soft, width: 1 } : { type: "none" },
    shadow: dark ? undefined : { type: "outer", color: "000000", opacity: 0.22, blur: 8, offset: 3, angle: 90 }, objectName: id + " bezel" });
  s.addImage({ path, x, y, w, h, objectName: id, altText: id });
  return h;
}
// a picture keeping its aspect ratio inside a box
function picture(s, path, ratio, x, y, maxW, maxH, id, align = "center") {
  let w = maxW, h = w / ratio;
  if (h > maxH) { h = maxH; w = h * ratio; }
  const px = align === "left" ? x : x + (maxW - w) / 2; // "center" and "middle" centre it across
  if (align === "middle") y += (maxH - h) / 2;
  s.addImage({ path, x: px, y, w, h, objectName: id, altText: id });
  return { x: px, y, w, h };
}
function text(s, t, o) { s.addText(t, Object.assign({ isTextBox: true, margin: 0, color: C.text1, fontSize: 16, valign: "top" }, o)); }
function card(s, x, y, w, h, id, color) {
  s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x, y, w, h, rectRadius: 0.12, fill: { color: color || C.background2 }, line: { type: "none" }, objectName: id });
}
function arrow(s, x1, y1, x2, y2, color, id) {
  s.addShape(pres.shapes.LINE, { x: Math.min(x1, x2), y: Math.min(y1, y2), w: Math.abs(x2 - x1), h: Math.abs(y2 - y1),
    flipH: x2 < x1, flipV: y2 < y1, line: { color: color || C.accent5, width: 2, endArrowType: "triangle" }, objectName: id });
}
// the robot, drawn with shapes; its screen plays a GIF made by BMO's own face code
function robot(s, x, y, sz, gif, id) {
  const wd = sz * 0.26;
  [[x + sz * 0.07, y + sz * 0.86], [x + sz * 0.67, y + sz * 0.86]].forEach(([wx, wy], i) => {
    s.addShape(pres.shapes.OVAL, { x: wx, y: wy, w: wd, h: wd, fill: { color: C.text1 }, line: { color: C.accent5, width: 2 }, objectName: `${id} wheel ${i + 1}` });
    s.addShape(pres.shapes.OVAL, { x: wx + wd * 0.33, y: wy + wd * 0.33, w: wd * 0.34, h: wd * 0.34, fill: { color: C.accent5 }, line: { type: "none" }, objectName: `${id} hub ${i + 1}` });
  });
  s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x, y, w: sz, h: sz * 1.0, rectRadius: sz * 0.07, fill: { color: C.accent1 },
    line: { type: "none" }, shadow: { type: "outer", color: "000000", opacity: 0.35, blur: 14, offset: 6, angle: 90 }, objectName: id + " body" });
  const sw = sz * 0.8, sx = x + sz * 0.1, sy = y + sz * 0.09;
  s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x: sx - sz * 0.03, y: sy - sz * 0.03, w: sw + sz * 0.06, h: (sw * 2) / 3 + sz * 0.06,
    rectRadius: sz * 0.035, fill: { color: HEX.bezel }, line: { type: "none" }, objectName: id + " screen bezel" });
  s.addImage({ path: gif, x: sx, y: sy, w: sw, h: (sw * 2) / 3, objectName: id + " screen", altText: "BMO's screen, animated by its own face code" });
  const by = sy + (sw * 2) / 3 + sz * 0.08, bd = sz * 0.12;
  for (let i = 0; i < 3; i++)
    s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x: x + sz * 0.12, y: by + sz * 0.025 + i * sz * 0.045, w: sz * 0.26, h: sz * 0.02,
      rectRadius: sz * 0.01, fill: { color: C.accent6 }, line: { type: "none" }, objectName: `${id} speaker ${i + 1}` });
  [["Talk", C.accent2, 0.58], ["Stop", C.accent3, 0.76]].forEach(([n, col, fx]) => {
    s.addShape(pres.shapes.OVAL, { x: x + sz * fx, y: by, w: bd, h: bd, fill: { color: col }, line: { color: C.text1, width: 1.5 }, objectName: `${id} ${n} button` });
  });
}
const notes = (s, t) => s.addNotes(t);
let section = "";
function slide(layout, kick, title, sec) {
  if (sec && sec !== section) { pres.addSection({ title: sec }); section = sec; }
  const s = pres.addSlide({ masterName: layout, sectionTitle: section });
  if (kick) s.addText(kick, { placeholder: "kicker" });
  if (title) s.addText(title, { placeholder: "title" });
  return s;
}

(async () => {
  // =================================================================== 1. Title
  {
    const s = slide("TITLE", null, null, "Introduction");
    s.addText("BMO", { placeholder: "title" });
    s.addText("An AI robot friend that talks, plays and drives", { placeholder: "body" });
    text(s, "ESP32-S3 educational robot  ·  firmware V20.0  ·  project report, December 2026", { x: 0.7, y: 4.75, w: 6.2, h: 0.7, fontSize: 16, color: C.background2 });
    text(s, "Arabic + English voice  ·  31 faces  ·  3 games  ·  Xbox driving  ·  camera", { x: 0.7, y: 5.5, w: 6.2, h: 0.4, fontSize: 14, color: C.accent1 });
    robot(s, 7.7, 1.15, 4.6, `${GIF}/bmo-face-talk.gif`, "BMO robot");
    notes(s, "ده مشروع BMO: روبوت تعليمي مبني على ESP32-S3.\n" +
      "بيسمع الطفل وبيرد عليه بالعربي والإنجليزي بصوت، وليه وش بيعبّر عن مشاعره، وبيلعب 3 ألعاب، وبيتحرك بذراع Xbox، وبياخد صور بكاميرا.\n" +
      "الوش اللي على الشاشة في الصورة دي متحرك: اترسم بنفس كود الروبوت الحقيقي (مش رسمة من برّه).\n" +
      "الإصدار الحالي من الكود: V20.0.");
  }

  // =================================================================== 2. What BMO does
  {
    const s = slide("CONTENT", "OVERVIEW", "What BMO can do", "Introduction");
    const tiles = [
      { img: `${REPO}/screens/face-listening.png`, t: "Talks and answers", d: "Just talk: BMO listens and answers" },
      { icon: "FaLanguage", t: "Arabic and English", d: "Hears, speaks and writes both" },
      { img: `${REPO}/screens/face-love.png`, t: "31 face expressions", d: "The face shows how BMO feels" },
      { img: `${REPO}/screens/game-connect4.png`, t: "3 games against BMO", d: "XO, 4 in a Row, Ping Pong" },
      { icon: "FaGamepad", t: "Drives with a controller", d: "Xbox controller over Bluetooth" },
      { icon: "FaCamera", t: "Takes photos", d: "ESP32-CAM photo on BMO's screen" },
    ];
    const tw = 3.75, th = 2.45, gx = 0.4, gy = 0.3, x0 = (W - 3 * tw - 2 * gx) / 2, y0 = 1.75;
    for (let i = 0; i < 6; i++) {
      const t = tiles[i], x = x0 + (i % 3) * (tw + gx), y = y0 + Math.floor(i / 3) * (th + gy);
      card(s, x, y, tw, th, `tile ${i + 1}`);
      if (t.img) screen(s, t.img, x + 0.3, y + 0.28, 1.95, `tile ${i + 1} picture`);
      else await badge(s, t.icon, x + 0.62, y + 0.25, 1.35, C.accent1, HEX.ink, `tile ${i + 1}`);
      text(s, t.t, { x: x + 0.3, y: y + 1.73, w: tw - 0.5, h: 0.32, fontSize: 18, bold: true });
      text(s, t.d, { x: x + 0.3, y: y + 2.05, w: tw - 0.5, h: 0.3, fontSize: 14, color: C.accent5 });
    }
    notes(s, "دي الحاجات الأساسية اللي BMO بيعملها، وكل واحدة ليها شريحة لوحدها بعد كده:\n" +
      "1) بيتكلم: الطفل يدوس Talk ويسأل، وBMO يرد بصوت.\n2) عربي وإنجليزي: بيفهم ويتكلم ويكتب الاتنين.\n" +
      "3) 31 تعبير للوش.\n4) 3 ألعاب ضد BMO نفسه.\n5) بيتحرك بذراع Xbox عن طريق البلوتوث.\n6) بياخد صورة بكاميرا ESP32-CAM ويعرضها على شاشته.\n" +
      "الصور اللي على الشاشات هنا متصورة من كود الروبوت نفسه.");
  }

  // =================================================================== 3. System diagram
  {
    const s = slide("CONTENT", "OVERVIEW", "How the pieces fit together", "Introduction");
    // nodes
    const node = async (ic, title, sub, x, y, w, id, disc, fg) => {
      card(s, x, y, w, 1.6, id);
      await badge(s, ic, x + 0.22, y + 0.35, 0.9, disc, fg, id);
      text(s, title, { x: x + 1.27, y: y + 0.28, w: w - 1.4, h: 0.4, fontSize: 18, bold: true });
      text(s, sub, { x: x + 1.27, y: y + 0.7, w: w - 1.4, h: 0.8, fontSize: 14, color: C.accent5 });
    };
    await node("FaChild", "The child", "talks, plays, drives", 0.6, 1.85, 3.3, "child", C.accent2, HEX.ink);
    await node("FaRobot", "BMO robot", "ESP32-S3: screen, mic, speaker, wheels, sensor", 4.9, 3.05, 3.5, "robot", C.accent1, HEX.ink);
    await node("FaCloud", "AI gateway", "on Vercel: speech to text, answer, voice", 9.4, 1.85, 3.3, "gateway", C.text2, HEX.mint);
    await node("FaGamepad", "Xbox controller", "Bluetooth LE", 0.6, 4.75, 3.3, "controller", C.accent4, HEX.ink);
    await node("FaCamera", "ESP32-CAM", "home Wi-Fi only", 9.4, 4.75, 3.3, "camera", C.accent6, HEX.white);
    arrow(s, 3.9, 2.65, 4.9, 3.45, C.accent5, "voice arrow");
    text(s, "voice", { x: 4.45, y: 2.7, w: 1.0, h: 0.3, fontSize: 12, color: C.accent5, italic: true });
    arrow(s, 8.4, 3.45, 9.4, 2.65, C.accent5, "https arrow");
    text(s, "HTTPS over Wi-Fi", { x: 7.6, y: 2.35, w: 1.6, h: 0.3, fontSize: 12, color: C.accent5, italic: true, align: "right" });
    arrow(s, 3.9, 5.55, 4.9, 4.65, C.accent5, "bluetooth arrow");
    text(s, "Bluetooth", { x: 4.55, y: 5.25, w: 1.2, h: 0.3, fontSize: 12, color: C.accent5, italic: true });
    arrow(s, 9.4, 5.55, 8.4, 4.65, C.accent5, "photo arrow");
    text(s, "photo", { x: 7.95, y: 5.25, w: 0.9, h: 0.3, fontSize: 12, color: C.accent5, italic: true, align: "right" });
    text(s, "The AI never controls the hardware: only the controller can move the wheels.",
      { x: 0.6, y: 6.5, w: 12.1, h: 0.35, fontSize: 14, bold: true, color: C.accent6 });
    notes(s, "الصورة الكبيرة للنظام:\n" +
      "- الطفل بيكلم BMO بصوته.\n- BMO بيبعت الصوت عن طريق الواي فاي (HTTPS مشفّر) لسيرفر صغير اسمه AI gateway شغال على Vercel.\n" +
      "- السيرفر بيحوّل الكلام لنص، ويطلع الإجابة، ويحوّلها صوت، ويرجّعها لـ BMO.\n" +
      "- ذراع Xbox بيتوصل بالبلوتوث للعب والحركة.\n- الكاميرا ESP32-CAM بتبعت الصورة على شبكة البيت بس، مش على الإنترنت.\n" +
      "نقطة أمان مهمة: الذكاء الاصطناعي بيتكلم بس، ومستحيل يحرّك العجل. الحركة بالذراع وبس.");
  }

  // =================================================================== 4. Hardware overview
  {
    const s = slide("CONTENT", "HARDWARE", "The hardware at a glance", "Hardware");
    const r = picture(s, `${REPO}/wiring/bmo-overview.png`, 2376 / 1426, 0.6, 1.6, 9.0, 5.25, "overview diagram", "left");
    const stats = [["20", "GPIO pins in use"], ["3", "bus types: SPI, I2S, I2C"], ["2", "power sources"]];
    stats.forEach(([n, l], i) => {
      const y = 1.75 + i * 1.6;
      text(s, n, { x: 10.1, y, w: 2.6, h: 0.9, fontSize: 54, bold: true, color: C.accent6 });
      text(s, l, { x: 10.1, y: y + 0.88, w: 2.6, h: 0.4, fontSize: 16, color: C.accent5 });
    });
    text(s, "GPIO4 (Mute) is no longer used: the Talk button mutes BMO.", { x: 10.1, y: 6.45, w: 2.7, h: 0.5, fontSize: 11, color: C.accent5, italic: true });
    notes(s, "دي صورة كل القطع متوصلة بالـ ESP32-S3 ومكتوب جنب كل سلك رقم الـ GPIO بتاعه.\n" +
      "عندنا 20 pin مستخدمة، و3 أنواع توصيل (SPI للشاشة، I2S للميكروفون والسماعة، I2C لحساس المسافة)، ومصدرين كهربا: باور بانك وبطارية ليثيوم.\n" +
      "ملاحظة: زرار Mute على GPIO4 باظ، فبطّلنا نستخدمه خالص. ومن V20.0 زرار Talk هو اللي بيعمل Mute وبيرجّعه، وBMO بيبدأ وهو بيسمع.");
  }

  // =================================================================== 5. Parts
  {
    const s = slide("CONTENT", "HARDWARE", "Every part has one job", "Hardware");
    picture(s, `${REPO}/wiring/bmo-board-pinout.png`, 2376 / 2072, 0.5, 1.6, 5.4, 5.3, "board pinout", "left");
    const parts = [
      ["FaMicrochip", "ESP32-S3 N16R8", "the brain: 2 cores, Wi-Fi, Bluetooth"],
      ["FaDesktop", '3.5" ILI9488 screen', "face, menus, games, photos"],
      ["FaMicrophone", "INMP441 microphone", "hears the child (I2S)"],
      ["FaVolumeUp", "MAX98357A + speaker", "BMO's voice (I2S)"],
      ["FaRulerHorizontal", "VL53L0X laser", "distance in front (I2C)"],
      ["FaCar", "DRV8833 + 2 motors", "the wheels"],
      ["FaHandPaper", "Talk and Stop buttons", "GPIO13 and GPIO14"],
      ["FaBatteryFull", "2S Li-ion + LM2596", "5.1 V for screen, amp, motors"],
    ];
    for (let i = 0; i < parts.length; i++) {
      const [ic, n, d] = parts[i], col = i % 2, row = Math.floor(i / 2);
      const x = 6.35 + col * 3.35, y = 1.7 + row * 1.3;
      await badge(s, ic, x, y, 0.75, C.accent1, HEX.ink, `part ${i + 1}`);
      text(s, n, { x: x + 0.9, y: y + 0.02, w: 2.4, h: 0.35, fontSize: 15, bold: true });
      text(s, d, { x: x + 0.9, y: y + 0.38, w: 2.4, h: 0.6, fontSize: 13, color: C.accent5 });
    }
    notes(s, "على الشمال: كل pin في الـ ESP32-S3 والقطعة اللي متوصلة بيها.\nعلى اليمين: كل قطعة ووظيفتها:\n" +
      "- ESP32-S3 N16R8 هو العقل: فيه 2 core و16 ميجا flash و8 ميجا PSRAM وواي فاي وبلوتوث.\n" +
      "- شاشة 3.5 بوصة ILI9488 للوش والقوايم والألعاب والصور.\n- ميكروفون INMP441 ومكبر صوت MAX98357A الاتنين بـ I2S.\n" +
      "- حساس ليزر VL53L0X بيقيس المسافة قدام الروبوت.\n- DRV8833 بيشغّل الموتورين.\n- زرارين: Talk على 13 وStop على 14.\n" +
      "- البطارية 7.4 فولت والـ LM2596 بيطلع 5.1 فولت للشاشة والسماعة والموتورات.\n(ملاحظة: الصورة لسه مكتوب فيها Mute على GPIO4، بس مبقاش مستخدم.)");
  }

  // =================================================================== 6. Power
  {
    const s = slide("CONTENT", "HARDWARE", "Power: two sources, one ground", "Hardware");
    picture(s, `${REPO}/wiring/bmo-power.png`, 2376 / 1272, 0.5, 1.7, 8.3, 5.2, "power diagram", "left");
    const pts = [
      ["FaBatteryFull", "7.4 V battery → 5.1 V rail", "LM2596 feeds the screen, amplifier and motor driver"],
      ["FaBolt", "Power bank → USB", "feeds the ESP32-S3 and the ESP32-CAM"],
      ["FaShieldAlt", "One ground + 1000 µF", "steady voltage when the motors start"],
    ];
    for (let i = 0; i < 3; i++) {
      const y = 1.95 + i * 1.6;
      await badge(s, pts[i][0], 9.1, y, 0.8, C.accent1, HEX.ink, `power point ${i + 1}`);
      text(s, pts[i][1], { x: 10.05, y: y + 0.02, w: 2.8, h: 0.36, fontSize: 15, bold: true });
      text(s, pts[i][2], { x: 10.05, y: y + 0.4, w: 2.8, h: 0.7, fontSize: 13, color: C.accent5 });
    }
    notes(s, "الكهربا جاية من مصدرين:\n1) بطارية ليثيوم 7.4 فولت داخلة على LM2596 مظبوط على 5.1 فولت، وده بيغذّي الشاشة والسماعة ودرايفر الموتور.\n" +
      "2) باور بانك بالـ USB للـ ESP32-S3 والكاميرا.\nلازم يبقى فيه أرضي واحد مشترك لكل حاجة، ومكثف 1000 ميكروفاراد عشان الجهد ميقعش لما الموتور يبدأ.\n" +
      "والخط الأحمر المتقطع في الصورة هو التوصيلة الممنوعة: متوصلش خرج الـ LM2596 على رجل 5V بتاعة الـ ESP32 وهو على USB.");
  }

  // =================================================================== 7-8. Wiring part by part
  const wiring = [
    [["wire-screen.png", 3200 / 2160, "Screen: SPI on GPIO47, 1, 2, 11, 12"], ["wire-mic.png", 3200 / 1920, "Microphone: I2S on GPIO5, 6, 7"]],
    [["wire-amp.png", 3200 / 2240, "Amplifier: I2S on GPIO15, 16, 17, 18"], ["wire-laser.png", 3200 / 1800, "Distance laser: I2C on GPIO8, 9"]],
    [["wire-buttons.png", 3200 / 2000, "Buttons: Talk 13, Stop 14 (GPIO4 no longer used)"], ["wire-motors.png", 3200 / 1920, "Motor driver: GPIO39, 40 (left), 41, 42 (right)"]],
  ];
  const wiringNotes = [
    "دي صور التوصيل سلك بسلك (موجودة كاملة بجودة عالية في docs/images/wiring/real).\n- الشاشة على SPI: CS 47، RESET 1، DC 2، MOSI 11، SCK 12، والـ VCC من 5.1 فولت (مبتشتغلش على 3.3).\n- الميكروفون INMP441 على I2S: SCK 5 وWS 6 وSD 7.",
    "- مكبر الصوت MAX98357A على I2S: BCLK 15 وLRC 16 وDIN 17، والـ SD على 18 عشان الكود يشغّل السماعة بس وهو بيتكلم (مفيش زنّة).\n- حساس المسافة VL53L0X على I2C: SDA 8 وSCL 9.",
    "- الزراير: Talk على 13 وStop على 14 والرجل التانية على الأرضي. زرار Mute على 4 باظ ومبقاش مستخدم.\n- درايفر الموتور DRV8833: 39 و40 للعجلة الشمال و41 و42 لليمين. لو عجلة لفّت بالعكس بنكتب FLIPA أو FLIPB.",
  ];
  wiring.forEach((group, gi) => {
    const s = slide("CONTENT", "HARDWARE", `Wiring, part by part (${gi + 1}/3)`, "Hardware");
    group.forEach(([f, ratio, cap], i) => {
      const x = 0.6 + i * 6.15, w = 5.95;
      card(s, x, 1.7, w, 5.15, `wiring card ${i + 1}`, C.background2);
      picture(s, `${REPO}/wiring/real/${f}`, ratio, x + 0.15, 1.85, w - 0.3, 4.2, f, "middle");
      text(s, cap, { x: x + 0.15, y: 6.17, w: w - 0.3, h: 0.5, fontSize: 16, bold: true, align: "center", valign: "middle" });
    });
    notes(s, wiringNotes[gi]);
  });

  // =================================================================== 9. Tasks
  {
    const s = slide("CONTENT", "SOFTWARE", "Five jobs run at the same time", "Software");
    card(s, 0.6, 1.7, 12.1, 4.55, "chip outline", C.background2);
    text(s, "ESP32-S3  ·  2 cores  ·  FreeRTOS tasks", { x: 0.9, y: 1.85, w: 8, h: 0.4, fontSize: 15, bold: true, color: C.accent6 });
    const tasks = [
      ["FaHandPaper", "Buttons", "checked every 5 ms: a press is never missed", C.accent2],
      ["FaCar", "Motors", "each drive command lasts 150 ms; reads Stop directly", C.accent3],
      ["FaBluetoothB", "Bluetooth", "the Xbox controller; reconnects by itself", C.accent4],
      ["FaWifi", "Network", "Wi-Fi, AI gateway, camera (core 0)", C.accent1],
      ["FaDesktop", "Main loop", "screen, face, menus, games, sound", C.accent5],
    ];
    for (let i = 0; i < 5; i++) {
      const [ic, n, d, col] = tasks[i], x = 0.9 + i * 2.37;
      s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x, y: 2.45, w: 2.2, h: 3.55, rectRadius: 0.12, fill: { color: C.background1 },
        line: { color: HEX.line, width: 1 }, objectName: `task ${n}` });
      await badge(s, ic, x + 0.6, 2.7, 1.0, col, i === 4 ? HEX.white : HEX.ink, `task ${n}`);
      text(s, n, { x: x + 0.15, y: 3.9, w: 1.9, h: 0.4, fontSize: 18, bold: true, align: "center" });
      text(s, d, { x: x + 0.15, y: 4.35, w: 1.9, h: 1.5, fontSize: 14, color: C.accent5, align: "center" });
    }
    text(s, "Slow work (talking to the internet, drawing the screen) can never block the buttons, Stop or the wheels.",
      { x: 0.6, y: 6.45, w: 12.1, h: 0.4, fontSize: 15, bold: true, color: C.accent6 });
    notes(s, "البرنامج متقسم لـ 5 شغلانات شغالين مع بعض في نفس الوقت (tasks) على الـ 2 core:\n" +
      "1) الزراير: بتتقري كل 5 مللي ثانية، فمفيش ضغطة بتضيع. (في V18.1 الضغطات كانت بتضيع لأن الزراير كانت بتتقري بين رسم الشاشة البطيء.)\n" +
      "2) الموتورات: أي أمر حركة بيعيش 150 مللي ثانية بس، ولازم يتجدد، وزرار Stop بيتقري هنا مباشرة.\n3) البلوتوث للذراع.\n" +
      "4) الشبكة: الواي فاي والسيرفر والكاميرا على core 0.\n5) اللوب الرئيسي: الشاشة والوش والقوايم والألعاب والصوت.\n" +
      "الفكرة: أي حاجة بطيئة زي الإنترنت أو الرسم متقدرش توقف الزراير أو Stop أو العجل.");
  }

  // =================================================================== 10. Files
  {
    const s = slide("CONTENT", "SOFTWARE", "14 files, each with one job", "Software");
    const files = [
      ["Interface.h", 726, "pages, menus, photo"], ["BMO_Network.h", 388, "Wi-Fi, AI, camera"], ["Controller.h", 306, "Xbox, motors, driving"],
      ["BmoLogic.h", 293, "pure logic, PC-tested"], ["Audio.h", 279, "mic, speaker, listening"], ["BMO.ino", 275, "start-up and main loop"],
      ["Games.h", 213, "XO, 4 in a Row, Pong"], ["Face.h", 157, "31 faces, messages"], ["Display.h", 143, "screen driver, repair"],
      ["Range.h", 66, "distance laser"], ["Settings.h", 43, "saved settings"], ["Buttons.h", 43, "button task"],
      ["LocalConfig.h", 13, "Wi-Fi, keys (local only)"], ["BoardLogic.h", 4, "game winner, XO search"],
    ];
    const cw = 2.9, ch = 1.0, gx = 0.17, gy = 0.17, x0 = 0.6, y0 = 1.75;
    files.forEach(([f, n, d], i) => {
      const x = x0 + (i % 4) * (cw + gx), y = y0 + Math.floor(i / 4) * (ch + gy);
      if (i >= 12) return;
      card(s, x, y, cw, ch, `file ${f}`);
      text(s, f, { x: x + 0.2, y: y + 0.12, w: 1.9, h: 0.35, fontSize: 15, bold: true, fontFace: "Courier New" });
      text(s, String(n), { x: x + 1.9, y: y + 0.12, w: 0.8, h: 0.35, fontSize: 15, bold: true, color: C.accent6, align: "right" });
      text(s, d, { x: x + 0.2, y: y + 0.52, w: cw - 0.4, h: 0.35, fontSize: 13, color: C.accent5 });
    });
    // last row: the two small files + the totals
    [[12, 0], [13, 1]].forEach(([i, k]) => {
      const [f, n, d] = files[i], x = x0 + k * (cw + gx), y = y0 + 3 * (ch + gy);
      card(s, x, y, cw, ch, `file ${f}`);
      text(s, f, { x: x + 0.2, y: y + 0.12, w: 1.9, h: 0.35, fontSize: 15, bold: true, fontFace: "Courier New" });
      text(s, String(n), { x: x + 1.9, y: y + 0.12, w: 0.8, h: 0.35, fontSize: 15, bold: true, color: C.accent6, align: "right" });
      text(s, d, { x: x + 0.2, y: y + 0.52, w: cw - 0.4, h: 0.35, fontSize: 13, color: C.accent5 });
    });
    const tx = x0 + 2 * (cw + gx), ty = y0 + 3 * (ch + gy);
    s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x: tx, y: ty, w: 2 * cw + gx, h: ch, rectRadius: 0.12, fill: { color: C.text2 }, line: { type: "none" }, objectName: "totals" });
    text(s, [{ text: "2,949 lines of C++", options: { bold: true, fontSize: 18, color: C.background1, breakLine: true } },
      { text: "compiles to 1.54 MB: 48 % of the app space", options: { fontSize: 13, color: C.accent1 } }],
      { x: tx + 0.25, y: ty + 0.14, w: 2 * cw - 0.3, h: ch - 0.2 });
    text(s, "Numbers = lines of code in V20.0. The camera has its own sketch: BMO_Camera.ino.", { x: 0.6, y: 6.55, w: 12, h: 0.3, fontSize: 12, color: C.accent5, italic: true });
    notes(s, "الكود كله 14 ملف، كل ملف ليه شغلانة واحدة، والرقم جنب كل ملف هو عدد السطور.\n" +
      "أكبر ملف Interface.h: الصفحات والقوايم وعرض الصورة.\nBmoLogic.h فيه المنطق الصافي اللي بنختبره على الكمبيوتر من غير الروبوت (76 اختبار).\n" +
      "LocalConfig.h فيه باسورد الواي فاي والتوكن، وده بيفضل على جهازنا بس، مبيترفعش على GitHub.\n" +
      "الإجمالي 2,949 سطر، والبرنامج بعد الـ compile حجمه 1.54 ميجا (48% من المساحة).\nالكاميرا ليها برنامج لوحده: BMO_Camera.ino.");
  }

  // =================================================================== 11. Faces (dark)
  {
    const s = slide("CONTENT_DARK", "FUNCTIONS  ·  THE FACE", "31 face expressions", "Functions");
    screen(s, `${GIF}/bmo-faces.gif`, 0.8, 1.85, 6.9, "faces animation", true);
    const pts = [
      ["FaRegSmile", "The AI chooses the emotion", "every answer comes with a feeling: happy, surprised, love…"],
      ["FaEye", "BMO blinks every 4–7 s", "only the eyes are redrawn, so a blink takes about 0.1 s"],
      ["FaSyncAlt", "Only changed pixels are sent", "the screen link is slow (1 MHz), so nothing is drawn twice"],
    ];
    for (let i = 0; i < 3; i++) {
      const y = 1.9 + i * 1.5;
      await badge(s, pts[i][0], 8.3, y, 0.85, C.accent1, HEX.ink, `face point ${i + 1}`);
      text(s, pts[i][1], { x: 9.35, y, w: 3.4, h: 0.4, fontSize: 17, bold: true, color: C.background1 });
      text(s, pts[i][2], { x: 9.35, y: y + 0.42, w: 3.4, h: 0.8, fontSize: 14, color: C.accent1 });
    }
    text(s, "Animated: drawn frame by frame by BMO's own Face.h code", { x: 0.8, y: 6.65, w: 6.9, h: 0.3, fontSize: 11, color: C.accent1, italic: true, align: "center" });
    notes(s, "الوش عنده 31 تعبير (فرحان، متفاجئ، بيحب، زعلان، نعسان...).\nالصورة المتحركة دي متعملة من كود Face.h بتاع الروبوت نفسه، فريم بفريم، يعني ده بالظبط اللي بيظهر على الشاشة.\n" +
      "- الذكاء الاصطناعي بيبعت مع كل إجابة إحساس، وBMO بيغيّر وشه على حسبه.\n- بيرمش كل 4 لـ 7 ثواني، وبيرسم العينين بس عشان الرمشة تبقى سريعة.\n" +
      "- الشاشة متوصلة بسرعة 1 ميجاهرتز عشان تبقى مستقرة، فبنبعت البكسلات اللي اتغيرت بس.");
  }

  // =================================================================== 12. Conversation (dark)
  {
    const s = slide("CONTENT_DARK", "FUNCTIONS  ·  TALKING", "A conversation, step by step", "Functions");
    screen(s, `${GIF}/bmo-face-talk.gif`, 0.8, 1.85, 6.9, "conversation animation", true);
    const steps = [
      ["Just talk", "BMO listens by itself: no button"],
      ["Stop talking", "BMO sends what you said 1.2 s later"],
      ["Thinking", "the question goes to the AI gateway"],
      ["Speaking", "the answer on the screen and the speaker"],
      ["Emotion, then listens again", "a matching face; listening 0.7 s after it stops"],
    ];
    steps.forEach(([t, d], i) => {
      const y = 1.85 + i * 0.98;
      s.addShape(pres.shapes.OVAL, { x: 8.3, y, w: 0.62, h: 0.62, fill: { color: C.accent1 }, line: { type: "none" }, objectName: `step ${i + 1} disc` });
      text(s, String(i + 1), { x: 8.3, y, w: 0.62, h: 0.62, fontSize: 20, bold: true, align: "center", valign: "middle", color: C.text1 });
      if (i < 4) s.addShape(pres.shapes.LINE, { x: 8.61, y: y + 0.62, w: 0, h: 0.36, line: { color: C.accent1, width: 2 }, objectName: `step ${i + 1} link` });
      text(s, t, { x: 9.15, y: y - 0.02, w: 3.6, h: 0.36, fontSize: 17, bold: true, color: C.background1 });
      text(s, d, { x: 9.15, y: y + 0.33, w: 3.6, h: 0.6, fontSize: 14, color: C.accent1 });
    });
    text(s, "Talk button = mute / unmute  ·  muting also stops BMO talking", { x: 0.8, y: 6.65, w: 6.9, h: 0.3, fontSize: 11, color: C.accent1, italic: true, align: "center" });
    notes(s, "دي محادثة كاملة على الشاشة (الصورة متحركة):\n1) الطفل بيتكلم على طول، من غير ما يدوس أي زرار: BMO بيسمع لوحده.\n" +
      "2) لما يسكت، BMO بيبعت الكلام لوحده بعد حوالي 1.2 ثانية. أقصى تسجيل 8 ثواني، والأصوات القصيرة زي التصفيق مبتتبعتش.\n" +
      "3) Thinking: السؤال راح للسيرفر.\n4) Speaking: الإجابة مكتوبة على الشاشة ومسموعة من السماعة.\n5) بعدها الوش بياخد الإحساس اللي الذكاء الاصطناعي اختاره، وبعد ما يخلص كلام بـ 0.7 ثانية يرجع يسمع تاني (عشان ميسمعش صوته هو).\n" +
      "زرار Talk بيعمل Mute أو بيرجّعه، وآخر صورة في الحركة هي وش الـ Mute.");
  }

  // =================================================================== 13. AI pipeline
  {
    const s = slide("CONTENT", "FUNCTIONS  ·  THE AI", "How BMO understands and answers", "Functions");
    const steps = [
      ["FaMicrophone", "Microphone", "16 kHz audio", C.accent2, HEX.ink],
      ["FaRobot", "BMO", "sends it over HTTPS", C.accent1, HEX.ink],
      ["FaComments", "Whisper", "speech → text", C.text2, HEX.mint],
      ["FaBrain", "GPT-OSS-120B", "answer + emotion", C.text2, HEX.mint],
      ["FaVolumeUp", "Orpheus voice", "text → speech", C.text2, HEX.mint],
      ["FaSmile", "Speaker", "24 kHz, natural voice", C.accent2, HEX.ink],
    ];
    const bw = 1.75, gap = 0.32, x0 = (W - 6 * bw - 5 * gap) / 2, y = 2.15;
    s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x: x0 + 2 * (bw + gap) - 0.15, y: y - 0.3, w: 3 * bw + 2 * gap + 0.3, h: 3.45, rectRadius: 0.15,
      fill: { color: C.background2 }, line: { color: HEX.line, width: 1, dashType: "dash" }, objectName: "gateway group" });
    text(s, "AI gateway on Vercel (FastAPI)  ·  Groq free plan", { x: x0 + 2 * (bw + gap), y: y + 2.75, w: 3 * bw + 2 * gap, h: 0.35, fontSize: 13, bold: true, color: C.accent6, align: "center" });
    for (let i = 0; i < 6; i++) {
      const [ic, n, d, disc, fg] = steps[i], x = x0 + i * (bw + gap);
      await badge(s, ic, x + (bw - 1.1) / 2, y, 1.1, disc, fg, `ai step ${i + 1}`);
      text(s, n, { x, y: y + 1.25, w: bw, h: 0.38, fontSize: 16, bold: true, align: "center" });
      text(s, d, { x, y: y + 1.65, w: bw, h: 0.6, fontSize: 14, color: C.accent5, align: "center" });
      if (i < 5) arrow(s, x + bw - 0.05, y + 0.55, x + bw + gap + 0.05, y + 0.55, C.accent5, `ai arrow ${i + 1}`);
    }
    const facts = [
      ["FaKey", "Keys stay on the gateway", "the robot holds only its own device token"],
      ["FaLock", "Encrypted", "HTTPS with real certificate checks"],
      ["FaClock", "Free plan limits respected", "a kind “take a break” answer, never a crash"],
    ];
    for (let i = 0; i < 3; i++) {
      const x = 0.7 + i * 4.1;
      await badge(s, facts[i][0], x, 5.75, 0.7, C.accent1, HEX.ink, `ai fact ${i + 1}`);
      text(s, facts[i][1], { x: x + 0.85, y: 5.72, w: 3.1, h: 0.36, fontSize: 15, bold: true });
      text(s, facts[i][2], { x: x + 0.85, y: 6.08, w: 3.1, h: 0.6, fontSize: 13, color: C.accent5 });
    }
    notes(s, "إزاي BMO بيفهم ويرد:\n1) الميكروفون بيسجل صوت 16 كيلوهرتز.\n2) BMO بيبعته بـ HTTPS للسيرفر.\n" +
      "3) Whisper large-v3-turbo بيحوّل الكلام لنص.\n4) نموذج GPT-OSS-120B بيكتب الإجابة ويختار الإحساس.\n5) Orpheus بيحوّل الإجابة لصوت طبيعي.\n6) الصوت بيرجع 24 كيلوهرتز ويتشغل على السماعة.\n" +
      "كل ده على Groq بالخطة المجانية. مفاتيح الـ API موجودة على السيرفر بس، والروبوت معاه توكن خاص بيه بس، فلو حد فتح الروبوت مش هيلاقي مفاتيح.");
  }

  // =================================================================== 14. Arabic + English
  {
    const s = slide("CONTENT", "FUNCTIONS  ·  LANGUAGES", "Arabic and English, by voice and on screen", "Functions");
    s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x: 0.6, y: 1.85, w: 6.0, h: 3.2, rectRadius: 0.3, fill: { color: C.accent1 }, line: { type: "none" }, objectName: "speech bubble" });
    s.addShape(pres.shapes.RIGHT_TRIANGLE, { x: 1.3, y: 5.0, w: 0.6, h: 0.5, fill: { color: C.accent1 }, line: { type: "none" }, flipV: true, objectName: "bubble tail" });
    text(s, [{ text: "مرحبا! أنا بيمو.", options: { breakLine: true } }, { text: "هل تسمعني؟" }],
      { x: 0.9, y: 2.05, w: 5.4, h: 1.45, fontSize: 32, bold: true, align: "right", rtlMode: true, lang: "ar-EG", fontFace: "Arial" });
    text(s, "Hello! I'm BMO. Can you hear me?", { x: 0.9, y: 3.65, w: 5.4, h: 0.5, fontSize: 22, color: C.accent6 });
    text(s, "BMO's Arabic test sentence: SPEECHTEST AR plays it on the speaker (2.9 s)", { x: 0.9, y: 4.3, w: 5.4, h: 0.6, fontSize: 13, color: C.text1, italic: true });
    const pts = [
      ["FaLanguage", "Finds the language by itself", "or set it: LANG AR / LANG EN / LANG AUTO"],
      ["FaDesktop", "Arabic written right to left", "the answer is drawn with an Arabic font"],
      ["FaVolumeUp", "Three Arabic voices", "Fahad, Sultan, Lulwa (English: Troy)"],
      ["FaVial", "Checked on the live gateway", "all four Arabic voices answer with audio"],
    ];
    for (let i = 0; i < 4; i++) {
      const y = 1.85 + i * 1.22;
      await badge(s, pts[i][0], 7.2, y, 0.8, C.accent1, HEX.ink, `lang point ${i + 1}`);
      text(s, pts[i][1], { x: 8.2, y: y - 0.02, w: 4.5, h: 0.38, fontSize: 17, bold: true });
      text(s, pts[i][2], { x: 8.2, y: y + 0.38, w: 4.5, h: 0.5, fontSize: 14, color: C.accent5 });
    }
    notes(s, "BMO بيتكلم عربي وإنجليزي:\n- بيعرف اللغة لوحده من كلام الطفل، أو نحددها بأمر LANG AR أو LANG EN.\n" +
      "- الإجابة العربي بتتكتب على الشاشة من اليمين للشمال بخط عربي.\n- فيه 3 أصوات عربي: فهد وسلطان ولولوة، والإنجليزي صوته Troy.\n" +
      "- جربنا السيرفر الحقيقي: كل الأصوات العربي بترجع صوت.\nأمر SPEECHTEST AR بيشغّل جملة الاختبار دي على سماعة الروبوت عشان نتأكد إن الصوت العربي واصل.");
  }

  // =================================================================== 15. Games (dark)
  {
    const s = slide("CONTENT_DARK", "FUNCTIONS  ·  GAMES", "Three games against BMO", "Functions");
    const games = [
      ["bmo-xo.gif", "XO", "On Hard BMO never loses (all 569 game branches checked)"],
      ["bmo-connect4.gif", "4 in a Row", "BMO blocks your winning drops"],
      ["bmo-pong.gif", "Ping Pong", "your left stick against BMO's paddle"],
    ];
    games.forEach(([g, n, d], i) => {
      const x = 0.8 + i * 4.1, w = 3.65;
      screen(s, `${GIF}/${g}`, x, 1.95, w, `${n} animation`, true);
      text(s, n, { x, y: 4.75, w, h: 0.45, fontSize: 22, bold: true, color: C.background1, align: "center" });
      text(s, d, { x, y: 5.25, w, h: 0.75, fontSize: 14, color: C.accent1, align: "center" });
    });
    text(s, "All three games are animated, played by BMO's own Games.h code", { x: 0.8, y: 6.55, w: 11.75, h: 0.3, fontSize: 11, color: C.accent1, italic: true, align: "center" });
    notes(s, "3 ألعاب الطفل بيلعبها ضد BMO بالذراع (والصور متحركة ومتعملة من كود الألعاب نفسه):\n" +
      "1) XO: في مستوى Hard الروبوت مستحيل يخسر، واختبرنا كل الـ 569 طريقة لعب ممكنة على الكمبيوتر. هنا الطفل لعب صح فطلعت تعادل.\n" +
      "2) 4 in a Row: الروبوت بيقفل أي عمود ممكن الطفل يكسب منه.\n3) Ping Pong: الطفل بيحرك المضرب بالـ stick والروبوت بيلعب المضرب التاني.\n" +
      "كان فيه ألعاب تانية (شطرنج، Snake، Memory، Tank) واتشالت بناءً على طلبنا عشان الكود يبقى أصغر وأسرع.");
  }

  // =================================================================== 16. Controller
  {
    const s = slide("CONTENT", "FUNCTIONS  ·  CONTROLLER", "One Xbox controller for everything", "Functions");
    s.addShape(pres.shapes.OVAL, { x: 0.9, y: 1.95, w: 3.9, h: 3.9, fill: { color: C.background2 }, line: { type: "none" }, objectName: "controller disc" });
    s.addImage({ data: await icon("FaGamepad", HEX.soft), x: 1.45, y: 2.5, w: 2.8, h: 2.8, objectName: "controller icon", altText: "game controller" });
    text(s, "Bluetooth LE  ·  pairs once, reconnects by itself", { x: 0.6, y: 6.05, w: 4.5, h: 0.4, fontSize: 14, color: C.accent5, align: "center" });
    const hdr = (t) => ({ text: t, options: { bold: true, color: C.background1, fill: { color: C.text2 } } });
    const rows = [
      [hdr("Button"), hdr("What it does")],
      ["A", "open, select, serve, place a piece"], ["B", "back to the menu"], ["D-pad", "move in menus and games"],
      ["Y", "change the game level"], ["X", "arm the motors for driving"], ["LB (hold) + left stick", "drive (let go of LB = stop)"],
      ["Pairing", "Settings → “Pair the controller” (or PAIR)"],
    ];
    s.addTable(rows, { x: 5.4, y: 1.85, w: 7.3, colW: [2.4, 4.9], fontSize: 15, color: C.text1, fontFace: THEME.bodyFontFace,
      border: { type: "solid", pt: 0.75, color: HEX.line }, rowH: 0.52, valign: "middle", margin: [0, 0.12, 0, 0.12], objectName: "button table" });
    notes(s, "كل حاجة بتتعمل بذراع Xbox واحد (البلوتوث):\nA للفتح والاختيار ولعب الدور، B للرجوع، الـ D-pad للتحريك، Y لمستوى اللعبة.\n" +
      "X بيجهّز الموتورات للحركة، وعشان تسوق لازم تمسك LB وتحرك الـ stick الشمال. أول ما تسيب LB الروبوت يقف.\n" +
      "التوصيل مرة واحدة من Settings، وبعد كده بيرجع يتوصل لوحده.\nكان فيه مشكلة إن الذراع متوصل بس مفيش أي ضغطة بتوصل (reports=0)، واتحلت في V19.4.");
  }

  // =================================================================== 17. Driving safety
  {
    const s = slide("CONTENT", "FUNCTIONS  ·  DRIVING", "Driving safely: seven layers of protection", "Functions");
    const layers = [
      ["Motors off at power-on", "no movement while BMO starts"],
      ["Must be armed first", "X on the controller, or ARM"],
      ["Hold LB to drive", "let go and the wheels stop"],
      ["Each command lives 150 ms", "no new command = stop"],
      ["Stop button always wins", "read directly by the motor task"],
      ["Obstacle closer than 20 cm", "forward stops at once (laser)"],
      ["Controller lost or sensor error", "BMO disarms itself"],
    ];
    layers.forEach(([t, d], i) => {
      const col = i < 4 ? 0 : 1, row = i < 4 ? i : i - 4;
      const x = 0.6 + col * 6.2, y = 1.8 + row * 1.15;
      card(s, x, y, 5.9, 0.98, `layer ${i + 1}`);
      s.addShape(pres.shapes.OVAL, { x: x + 0.2, y: y + 0.17, w: 0.64, h: 0.64, fill: { color: i === 4 ? C.accent3 : C.accent1 }, line: { type: "none" }, objectName: `layer ${i + 1} disc` });
      text(s, String(i + 1), { x: x + 0.2, y: y + 0.17, w: 0.64, h: 0.64, fontSize: 20, bold: true, align: "center", valign: "middle", color: C.text1 });
      text(s, t, { x: x + 1.05, y: y + 0.12, w: 4.7, h: 0.38, fontSize: 17, bold: true });
      text(s, d, { x: x + 1.05, y: y + 0.5, w: 4.7, h: 0.38, fontSize: 14, color: C.accent5 });
    });
    const bx = 6.8, by = 1.8 + 3 * 1.15;
    s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x: bx, y: by, w: 5.9, h: 0.98, rectRadius: 0.12, fill: { color: C.text2 }, line: { type: "none" }, objectName: "ai rule" });
    await badge(s, "FaShieldAlt", bx + 0.2, by + 0.14, 0.7, C.accent1, HEX.ink, "ai rule");
    text(s, [{ text: "The AI can never move the robot", options: { bold: true, fontSize: 17, color: C.background1, breakLine: true } },
      { text: "speed limit: SPEED 20–100 %  ·  wheel test: WHEELS", options: { fontSize: 14, color: C.accent1 } }], { x: bx + 1.05, y: by + 0.12, w: 4.7, h: 0.8 });
    notes(s, "الأمان في الحركة على 7 طبقات:\n1) الموتورات مقفولة أول ما الروبوت يشتغل.\n2) لازم نعمل ARM الأول.\n3) لازم تمسك LB عشان تسوق (dead-man).\n" +
      "4) كل أمر حركة بيعيش 150 مللي ثانية بس؛ لو الأوامر وقفت الروبوت يقف.\n5) زرار Stop بيكسب أي حاجة، والـ motor task بيقراه بنفسه.\n" +
      "6) لو فيه حاجة أقرب من 20 سم قدامه، الحركة لقدام بتقف فورًا (الرجوع لورا مسموح).\n7) لو الذراع فصل أو الحساس باظ، الروبوت يعمل DISARM لوحده.\n" +
      "وأهم قاعدة: الذكاء الاصطناعي مستحيل يحرّك الروبوت. وأي تجربة حركة بنعملها والعجل مرفوع عن الأرض.");
  }

  // =================================================================== 18. Camera
  {
    const s = slide("CONTENT", "FUNCTIONS  ·  CAMERA", "Taking a photo", "Functions");
    const steps = [
      ["FaComments", "Ask", "say “take a picture” or “صورني”, or type PHOTO"],
      ["FaWifi", "BMO asks the camera", "ESP32-CAM on the home Wi-Fi, with a password"],
      ["FaCheckCircle", "Only whole photos", "the JPEG must start FFD8 and end FFD9 (4 tries)"],
      ["FaImage", "On BMO's screen", "the photo stays 10 s; any button closes it"],
    ];
    const bw = 2.6, gap = 0.55, x0 = (W - 4 * bw - 3 * gap) / 2, y = 1.95;
    for (let i = 0; i < 4; i++) {
      const [ic, t, d] = steps[i], x = x0 + i * (bw + gap);
      card(s, x, y, bw, 3.5, `camera step ${i + 1}`);
      await badge(s, ic, x + (bw - 1.2) / 2, y + 0.3, 1.2, i === 3 ? C.accent2 : C.accent1, HEX.ink, `camera step ${i + 1}`);
      text(s, t, { x: x + 0.2, y: y + 1.75, w: bw - 0.4, h: 0.4, fontSize: 17, bold: true, align: "center" });
      text(s, d, { x: x + 0.2, y: y + 2.2, w: bw - 0.4, h: 1.2, fontSize: 14, color: C.accent5, align: "center" });
      if (i < 3) arrow(s, x + bw + 0.05, y + 0.9, x + bw + gap - 0.05, y + 0.9, C.accent5, `camera arrow ${i + 1}`);
    }
    s.addShape(pres.shapes.ROUNDED_RECTANGLE, { x: 0.7, y: 5.8, w: 11.9, h: 0.8, rectRadius: 0.12, fill: { color: C.text2 }, line: { type: "none" }, objectName: "camera privacy" });
    await badge(s, "FaLock", 0.9, 5.88, 0.64, C.accent1, HEX.ink, "camera privacy");
    text(s, "The camera stays on the local network: it is never reachable from the internet.", { x: 1.75, y: 5.93, w: 10.6, h: 0.5, fontSize: 16, bold: true, color: C.background1, valign: "middle" });
    notes(s, "الكاميرا:\n1) الطفل يقول take a picture أو صوّرني (أو نكتب PHOTO).\n2) BMO بيطلب الصورة من ESP32-CAM على واي فاي البيت بباسورد.\n" +
      "3) الكاميرا بتتأكد إن الصورة كاملة: ملف JPEG لازم يبدأ بـ FFD8 ويخلص بـ FFD9، وبتحاول لحد 4 مرات. (كانت المشكلة إن نص الصورة بيطلع رمادي: في V19.7 الكاميرا بقت تصوّر صورة كاملة، وفي V19.8 قفلنا توفير الطاقة في الواي فاي عشان إرسالها ميقفش في النص.)\n" +
      "4) الصورة بتفضل على شاشة BMO 10 ثواني.\nالكاميرا مش متاحة على الإنترنت خالص، على الشبكة المحلية بس، عشان الخصوصية.");
  }

  // =================================================================== 19. Screen robustness
  {
    const s = slide("CONTENT", "FUNCTIONS  ·  SCREEN", "A screen that repairs itself", "Functions");
    screen(s, `${REPO}/screens/face-happy.png`, 0.85, 1.95, 4.9, "screen picture");
    const pts = [
      ["FaMicrochip", "Slow but steady: 1 MHz", "the speed that stayed stable on this wiring"],
      ["FaSyncAlt", "Every drawing window sent twice", "and all screen settings re-sent every 0.5 s"],
      ["FaTools", "Rows repaired from a hidden copy", "stray pixels disappear by themselves"],
      ["FaClock", "Automatic restart", "the screen restarts itself (AUTORESET, 60 s)"],
    ];
    for (let i = 0; i < 4; i++) {
      const y = 1.85 + i * 1.18;
      await badge(s, pts[i][0], 6.6, y, 0.8, C.accent1, HEX.ink, `screen point ${i + 1}`);
      text(s, pts[i][1], { x: 7.6, y: y - 0.02, w: 5.1, h: 0.38, fontSize: 17, bold: true });
      text(s, pts[i][2], { x: 7.6, y: y + 0.38, w: 5.1, h: 0.5, fontSize: 14, color: C.accent5 });
    }
    text(s, "Getting this screen stable took 33 test versions (1–13 December).", { x: 0.6, y: 6.5, w: 12, h: 0.35, fontSize: 15, bold: true, color: C.accent6 });
    notes(s, "الشاشة كانت أصعب جزء في المشروع: كانت بتقلب بالعرض أو تبقى بيضا أو يطلع فيها خطوط.\nعملنا 33 نسخة تجربة من 1 لـ 13 ديسمبر لحد ما استقرت.\nالحل:\n" +
      "- سرعة 1 ميجاهرتز (دي اللي ثبتت على التوصيل ده).\n- كل منطقة رسم بتتبعت مرتين، وكل إعدادات الشاشة بتتبعت تاني كل نص ثانية.\n" +
      "- فيه نسخة مخفية من الصورة في الذاكرة بنصلّح منها الصفوف واحد واحد.\n- والشاشة بتعمل restart لوحدها (AUTORESET) لو حصل أي حاجة.");
  }

  // =================================================================== 20. Uses
  {
    const s = slide("CONTENT", "USES", "What BMO can be used for", "Uses");
    const uses = [
      ["FaCalculator", "Homework helper", "maths and science questions, answered by voice"],
      ["FaLanguage", "Language practice", "talk in Arabic or English and hear a natural reply"],
      ["FaChessKnight", "Thinking games", "strategy against an AI that does not make mistakes"],
      ["FaCogs", "Robotics lab", "sensors, motors, Bluetooth and safety rules in one robot"],
      ["FaCamera", "Photo helper", "a photo on request, shown on the robot"],
      ["FaUserGraduate", "AI in the classroom", "shows speech → text → answer → voice, step by step"],
    ];
    const tw = 3.75, th = 2.35, gx = 0.4, gy = 0.3, x0 = (W - 3 * tw - 2 * gx) / 2, y0 = 1.8;
    for (let i = 0; i < 6; i++) {
      const [ic, t, d] = uses[i], x = x0 + (i % 3) * (tw + gx), y = y0 + Math.floor(i / 3) * (th + gy);
      card(s, x, y, tw, th, `use ${i + 1}`);
      await badge(s, ic, x + 0.3, y + 0.3, 1.0, i % 2 ? C.accent2 : C.accent1, HEX.ink, `use ${i + 1}`);
      text(s, t, { x: x + 0.3, y: y + 1.45, w: tw - 0.6, h: 0.38, fontSize: 18, bold: true });
      text(s, d, { x: x + 0.3, y: y + 1.83, w: tw - 0.6, h: 0.5, fontSize: 14, color: C.accent5 });
    }
    notes(s, "استخدامات BMO:\n1) مساعد في الواجب: يسأل في الرياضيات والعلوم ويسمع الإجابة.\n2) يتمرن على العربي والإنجليزي بالكلام.\n" +
      "3) ألعاب تفكير ضد ذكاء اصطناعي.\n4) معمل روبوتات: حساسات وموتورات وبلوتوث وقواعد أمان في روبوت واحد.\n5) ياخد صورة لما نطلب.\n" +
      "6) نشرح بيه الذكاء الاصطناعي في الفصل: الكلام بيتحول نص، والنص لإجابة، والإجابة لصوت.");
  }

  // =================================================================== 21. Commands
  {
    const s = slide("CONTENT", "USES", "Everything can also be tested from a PC", "Uses");
    const groups = [
      ["FaComments", "Voice", ["MUTE  ·  UNMUTE  ·  TALK  ·  ASK <text>", "LANG AR / EN / AUTO  ·  SPEECHTEST AR", "VOICE FAHAD / SULTAN / LULWA  ·  VOLUME"]],
      ["FaDesktop", "Screen and pages", ["HOME  ·  FACE  ·  FACES  ·  GAMES", "SETTINGS  ·  CAMERA", "SCREEN  ·  AUTORESET <seconds>"]],
      ["FaGamepad", "Games and controller", ["GAME 1..3 [EASY / HARD]", "UP  ·  DOWN  ·  LEFT  ·  RIGHT  ·  A  ·  B  ·  X  ·  Y", "PAIR  ·  PADSTATUS"]],
      ["FaCar", "Driving", ["DRIVE  ·  ARM  ·  DISARM  ·  STOP", "DIST  ·  SPEED <20-100>  ·  WHEELS", "FLIPA  ·  FLIPB"]],
      ["FaCamera", "Camera", ["PHOTO"]],
      ["FaVial", "Checks", ["STATUS  ·  WIFI  ·  HEALTH", "TONE  ·  MIC  ·  PLAY"]],
    ];
    for (let i = 0; i < 6; i++) {
      const [ic, t, d] = groups[i], col = i % 2, row = Math.floor(i / 2);
      const x = 0.6 + col * 6.15, y = 1.8 + row * 1.6;
      card(s, x, y, 5.95, 1.4, `command group ${i + 1}`);
      await badge(s, ic, x + 0.22, y + 0.3, 0.8, C.accent1, HEX.ink, `command group ${i + 1}`);
      text(s, t, { x: x + 1.2, y: y + 0.18, w: 4.6, h: 0.36, fontSize: 17, bold: true });
      text(s, d.map((l, k) => ({ text: l, options: { breakLine: k < d.length - 1 } })), { x: x + 1.2, y: y + 0.52, w: 4.6, h: 0.82, fontSize: 13, color: C.accent5 });
    }
    text(s, "Arduino Serial Monitor, 115200 baud, line ending “Newline”", { x: 0.6, y: 6.6, w: 12, h: 0.3, fontSize: 12, color: C.accent5, italic: true });
    notes(s, "أي حاجة الروبوت بيعملها نقدر نجربها من الكمبيوتر بالـ Serial Monitor (115200، Newline):\n" +
      "- الصوت: TALK، ASK وبعدها سؤال مكتوب، LANG، VOICE، VOLUME، SPEECHTEST AR.\n- الشاشة: HOME، FACES، GAMES، SCREEN، AUTORESET.\n" +
      "- الألعاب والذراع: GAME 1 لـ 3، والأزرار، PAIR، PADSTATUS.\n- الحركة: DRIVE، ARM، DIST، SPEED، WHEELS، FLIPA وFLIPB.\n- الكاميرا: PHOTO.\n- الفحص: STATUS، WIFI، HEALTH، TONE، MIC.\nده بيسهّل نعرف أي جزء فيه مشكلة.");
  }

  // =================================================================== 22. Timeline
  {
    const s = slide("CONTENT", "REPORT", "Project timeline", "Report");
    const ev = [
      ["Nov 23–24", "The face", "BMO's own face design, colour, 11 new faces"],
      ["Nov 29", "Safety core", "distance sensor, Xbox controller, Arabic voice"],
      ["Nov 30", "Colour + games", "3.5\" colour screen, games, voice choice"],
      ["Dec 1–13", "Screen bring-up", "33 test versions until the screen was stable"],
      ["Dec 15", "V18.1 → V19", "audit: voice, language, buttons fixed; V19.1–19.6 from robot tests"],
      ["Dec 16", "V19.7–20.0", "22 % less code, whole camera photo, hands-free"],
    ];
    const y = 3.35, x0 = 1.65, x1 = 11.68, step = (x1 - x0) / (ev.length - 1);
    s.addShape(pres.shapes.LINE, { x: x0, y, w: x1 - x0, h: 0, line: { color: C.accent1, width: 4 }, objectName: "timeline line" });
    ev.forEach(([d, t, e], i) => {
      const cx = x0 + i * step;
      s.addShape(pres.shapes.OVAL, { x: cx - 0.22, y: y - 0.22, w: 0.44, h: 0.44, fill: { color: i === ev.length - 1 ? C.accent2 : C.accent1 }, line: { color: C.background1, width: 3 }, objectName: `event ${i + 1} dot` });
      text(s, d, { x: cx - 1.0, y: y - 1.15, w: 2.0, h: 0.4, fontSize: 16, bold: true, color: C.accent6, align: "center" });
      text(s, t, { x: cx - 1.0, y: y + 0.45, w: 2.0, h: 0.4, fontSize: 16, bold: true, align: "center" });
      text(s, e, { x: cx - 1.0, y: y + 0.88, w: 2.0, h: 1.4, fontSize: 13, color: C.accent5, align: "center" });
    });
    const st = [["69", "commits in the project history"], ["33", "screen test versions"], ["11", "firmware versions in 2 days (V19–V20.0)"]];
    st.forEach(([n, l], i) => {
      const x = 0.6 + i * 4.1;
      text(s, n, { x, y: 5.7, w: 1.1, h: 0.8, fontSize: 40, bold: true, color: C.accent6, align: "right", valign: "middle" });
      text(s, l, { x: x + 1.25, y: 5.8, w: 2.6, h: 0.6, fontSize: 14, color: C.accent5, valign: "middle" });
    });
    notes(s, "التسلسل الزمني:\n- 23 نوفمبر: صممنا وش BMO.\n- 29 نوفمبر: الأمان وحساس المسافة وذراع Xbox والصوت العربي.\n- 30 نوفمبر: الشاشة الملونة والألعاب واختيار الصوت.\n" +
      "- 1 لـ 13 ديسمبر: تشغيل الشاشة: 33 نسخة تجربة لحد ما بقت مستقرة.\n- 15 ديسمبر: راجعنا نسخة V18.1 كلها وعملنا V19، وبعدها V19.1 لـ V19.6 من تجارب الروبوت الحقيقي.\n" +
      "- 16 ديسمبر: V19.7: الكود أصغر 22% وصورة الكاميرا بتطلع كاملة، وبعدها V19.8 (الصورة بتوصل كاملة على الواي فاي) وV20.0 (BMO بيسمع لوحده، وزرار Talk بيعمل Mute).\nكل خطوة متسجلة في GitHub (69 commit).");
  }

  // =================================================================== 23. Problems solved
  {
    const s = slide("CONTENT", "REPORT", "Problems found and fixed", "Report");
    const hdr = (t) => ({ text: t, options: { bold: true, color: C.background1, fill: { color: C.text2 } } });
    const rows = [
      [hdr("Problem on the robot"), hdr("Cause"), hdr("Fix")],
      ["Every voice question failed", "wrong audio format (HTTP 415)", "sends audio/L16 16 kHz: checked live"],
      ["Arabic / English switch did nothing", "wrong header name", "X-Robot-Lang header"],
      ["Buttons missed presses", "read only between slow screen draws", "own button task, every 5 ms"],
      ["Robotic, harsh voice", "24 kHz audio squeezed to 16 kHz", "plays at 24 kHz"],
      ["Screen sideways or white", "screen loses its settings", "settings re-sent every 0.5 s, auto restart"],
      ["Controller connected, no input", "Xbox reports not subscribed", "reads every report channel"],
      ["Games froze the screen", "whole screen redrawn at 1 MHz", "only changed pixels are drawn"],
      ["Photo half grey", "frame cut; Wi-Fi send stalled", "whole-JPEG check, Wi-Fi power saving off"],
    ];
    s.addTable(rows, { x: 0.6, y: 1.75, w: 12.1, colW: [3.7, 3.9, 4.5], fontSize: 14, color: C.text1, fontFace: THEME.bodyFontFace,
      border: { type: "solid", pt: 0.75, color: HEX.line }, rowH: 0.52, valign: "middle", margin: [0, 0.12, 0, 0.12], objectName: "problems table" });
    notes(s, "دي أهم المشاكل اللي لقيناها على الروبوت الحقيقي وحلّيناها:\n1) كل الأسئلة بالصوت كانت بتفشل لأن نوع الصوت المبعوت غلط، ودلوقتي بيبعت النوع الصح واتجرب على السيرفر الحقيقي.\n" +
      "2) تغيير اللغة مكانش بيأثر لأن اسم الـ header غلط.\n3) الزراير كانت بتضيع ضغطات، فعملنالها task لوحدها.\n4) الصوت كان خشن لأننا كنا بنضغط 24 كيلوهرتز لـ 16، دلوقتي بيشتغل على 24.\n" +
      "5) الشاشة كانت بتقلب أو تبيض، فبقينا نبعت إعداداتها كل نص ثانية.\n6) الذراع متوصل بس مفيش ضغطات، فبقينا نسمع لكل قنوات الـ reports.\n" +
      "7) الألعاب كانت بتهنّج لأنها بترسم الشاشة كلها، دلوقتي بترسم اللي اتغير بس.\n8) الصورة كانت نصها رمادي: الكاميرا كانت بتقطع الصورة، والإرسال على الواي فاي كان بيقف بعد 3 كيلوبايت. اتحلت بفحص إن الـ JPEG كامل وقفل توفير الطاقة في الواي فاي.");
  }

  // =================================================================== 24. Tests
  {
    const s = slide("CONTENT", "REPORT", "Tested on a PC before every upload", "Report");
    const st = [
      ["76", "logic checks", "drive rules, Xbox reports, speech start and end, text wrap…"],
      ["569", "XO game branches", "on Hard BMO never loses"],
      ["54,000", "game frames compared", "3 games × 12 runs × 1,500 frames, pixel by pixel"],
      ["230", "gateway tests", "AI server: speech, safety, tutor, voices"],
    ];
    st.forEach(([n, l, d], i) => {
      const x = 0.6 + i * 3.08;
      card(s, x, 1.85, 2.9, 2.9, `stat ${i + 1}`);
      text(s, n, { x: x + 0.2, y: 2.05, w: 2.5, h: 1.0, fontSize: 46, bold: true, color: C.accent6, align: "center" });
      text(s, l, { x: x + 0.2, y: 3.1, w: 2.5, h: 0.4, fontSize: 17, bold: true, align: "center" });
      text(s, d, { x: x + 0.2, y: 3.55, w: 2.5, h: 1.0, fontSize: 13, color: C.accent5, align: "center" });
    });
    const checks = [
      ["FaCheckCircle", "Compiles with no warnings from BMO's code", "Arduino ESP32 core 4.0.0, all warnings on: 1.54 MB robot, 443 KB camera"],
      ["FaCheckCircle", "Same pictures after every change", "the 13 screen pictures drawn by the code are compared byte by byte"],
    ];
    for (let i = 0; i < 2; i++) {
      const x = 0.6 + i * 6.15;
      await badge(s, checks[i][0], x, 5.15, 0.7, C.accent1, HEX.ink, `check ${i + 1}`);
      text(s, checks[i][1], { x: x + 0.85, y: 5.1, w: 5.2, h: 0.38, fontSize: 16, bold: true });
      text(s, checks[i][2], { x: x + 0.85, y: 5.48, w: 5.2, h: 0.7, fontSize: 13, color: C.accent5 });
    }
    text(s, "All of these pass today (16 December 2026).", { x: 0.6, y: 6.5, w: 12, h: 0.35, fontSize: 14, bold: true, color: C.accent6 });
    notes(s, "قبل ما نرفع أي نسخة على الروبوت بنختبرها على الكمبيوتر:\n- 76 اختبار للمنطق: قواعد الحركة، رسايل ذراع Xbox، بداية ونهاية الكلام، تقسيم النص... وكمان اختبار للسماع لوحده بميكروفون وهمي.\n" +
      "- XO: جربنا كل الـ 569 طريقة لعب، والروبوت مبيخسرش في Hard.\n- 54,000 فريم من الألعاب اتقارنوا بكسل ببكسل مع رسمة كاملة للشاشة.\n- 230 اختبار للسيرفر.\n" +
      "- الكود بيتعمله compile على نفس إصدار Arduino اللي بنستخدمه من غير أي warnings من كودنا.\nكل ده ناجح النهاردة.");
  }

  // =================================================================== 25. Status on the robot
  {
    const s = slide("CONTENT", "REPORT", "Status on the real robot", "Report");
    const cols = [
      ["Reported working on the robot", C.accent1, HEX.ink, "FaCheckCircle", [
        "Wi-Fi and the AI gateway (HEALTH)", "English questions answered out loud", "The Xbox controller: menus and games", "4 in a Row and Ping Pong", "Camera: whole photos, BMO reaches it"]],
      ["Fixed in code, waiting for a robot test", C.accent2, HEX.ink, "FaClock", [
        "Arabic voice on the speaker: SPEECHTEST AR", "Photo download to BMO (V19.8 Wi-Fi fix)", "Driving: WHEELS and SPEED, wheels lifted", "XO game", "Hands-free listening (V20.0)"]],
    ];
    for (let c = 0; c < 2; c++) {
      const [h, disc, fg, ic, items] = cols[c], x = 0.6 + c * 6.15;
      card(s, x, 1.8, 5.95, 4.6, `status column ${c + 1}`);
      await badge(s, ic, x + 0.3, 2.0, 0.8, disc, fg, `status column ${c + 1}`);
      text(s, h, { x: x + 1.25, y: 2.05, w: 4.5, h: 0.7, fontSize: 19, bold: true, valign: "middle" });
      items.forEach((t, i) => {
        const y = 3.1 + i * (items.length > 4 ? 0.62 : 0.78);
        s.addShape(pres.shapes.OVAL, { x: x + 0.45, y: y + 0.1, w: 0.22, h: 0.22, fill: { color: disc }, line: { type: "none" }, objectName: `status ${c + 1}.${i + 1} dot` });
        text(s, t, { x: x + 0.9, y, w: 4.85, h: 0.5, fontSize: 16 });
      });
    }
    text(s, "Honest status: a feature counts as done only after it works on the robot itself.", { x: 0.6, y: 6.55, w: 12, h: 0.35, fontSize: 14, bold: true, color: C.accent6 });
    notes(s, "الحالة على الروبوت الحقيقي بأمانة:\nاشتغل وجربناه: الواي فاي والسيرفر، الأسئلة الإنجليزي بالصوت، ذراع Xbox في القوايم والألعاب، و4 in a Row وPing Pong، والكاميرا بتاخد صورة كاملة وBMO بيوصلها.\n" +
      "اتصلح في الكود ومستني تجربة على الروبوت: الصوت العربي على السماعة (السيرفر نفسه شغال ومتجرب)، وصول الصورة لـ BMO (تصليح الواي فاي في V19.8)، الحركة (WHEELS وSPEED والعجل مرفوع)، لعبة XO، والسماع لوحده من غير زرار (V20.0).\n" +
      "مبنقولش على حاجة إنها خلصت غير لما تشتغل على الروبوت نفسه.");
  }

  // =================================================================== 26. Code size chart
  {
    const s = slide("CONTENT", "REPORT", "V19.7: the same robot with 22 % less code", "Report");
    const f = [["Interface.h", 966, 712], ["BMO_Network.h", 518, 380], ["Controller.h", 413, 306], ["BMO.ino", 305, 271], ["BmoLogic.h", 301, 290],
      ["Games.h", 293, 213], ["Audio.h", 286, 239], ["Display.h", 221, 143], ["Face.h", 171, 157], ["Range.h", 80, 66], ["Buttons.h", 66, 56], ["Settings.h", 59, 45]];
    s.addChart(pres.charts.BAR, [
      { name: "V19.6", labels: f.map((r) => r[0]), values: f.map((r) => r[1]) },
      { name: "V19.7", labels: f.map((r) => r[0]), values: f.map((r) => r[2]) },
    ], { x: 0.5, y: 1.6, w: 8.4, h: 5.3, barDir: "bar", barGrouping: "clustered", chartColors: [HEX.line, HEX.softink],
      catAxisOrientation: "maxMin", catAxisLabelColor: HEX.ink, catAxisLabelFontSize: 12, catAxisLabelFontFace: "+mn-lt",
      valAxisHidden: true, valGridLine: { style: "none" }, catGridLine: { style: "none" },
      showValue: true, dataLabelPosition: "outEnd", dataLabelFontSize: 10, dataLabelColor: HEX.soft, dataLabelFontFace: "+mn-lt",
      showLegend: true, legendPos: "b", legendFontSize: 12, legendFontFace: "+mn-lt", legendColor: HEX.soft, barGapWidthPct: 40,
      showTitle: true, title: "Lines of code per file", titleFontSize: 14, titleColor: HEX.ink, titleFontFace: "+mn-lt", objectName: "code size chart" });
    const st = [["3,701 → 2,895", "lines of code"], ["143 → 120 KB", "of source"], ["0", "features lost: all tests and pictures unchanged"]];
    st.forEach(([n, l], i) => {
      const y = 1.9 + i * 1.6;
      text(s, n, { x: 9.3, y, w: 3.5, h: 0.7, fontSize: 30, bold: true, color: C.accent6 });
      text(s, l, { x: 9.3, y: y + 0.7, w: 3.5, h: 0.6, fontSize: 15, color: C.accent5 });
    });
    notes(s, "طلبنا نصغّر الكود على قد ما نقدر من غير ما حاجة تبوظ، وده اللي حصل في V19.7:\nالسطور نزلت من 3,701 لـ 2,895 (أقل 22%)، والحجم من 143 لـ 120 كيلوبايت.\n" +
      "شيلنا أوامر الاختبار اللي مبقاش ليها لازمة والألعاب اللي اتشالت وتكرار الكود.\nواتأكدنا إن مفيش حاجة اتغيرت: كل الاختبارات ناجحة، وكل صور الشاشة طالعة بالظبط زي الأول بكسل ببكسل.");
  }

  // =================================================================== 27. Next steps
  {
    const s = slide("CONTENT", "REPORT", "Next steps", "Report");
    const nx = [
      ["FaVial", "Finish the robot tests", "Arabic voice, camera, driving with the wheels lifted, then on the floor"],
      ["FaMicrochip", "Try a faster screen", "2–4 MHz with the 1000 µF capacitor in place: every change 2–4× faster"],
      ["FaLanguage", "Arabic maths phrases", "gateway fix: “ما حاصل جمع سبعة وخمسة؟” should answer 12"],
      ["FaBatteryFull", "Measure battery life", "how long BMO talks, plays and drives on one charge"],
      ["FaRobot", "A body for BMO", "a case that holds the screen, buttons, speaker and wheels"],
    ];
    for (let i = 0; i < 5; i++) {
      const y = 1.75 + i * 1.0;
      card(s, 0.6, y, 12.1, 0.86, `next ${i + 1}`);
      await badge(s, nx[i][0], 0.8, y + 0.11, 0.64, i === 0 ? C.accent2 : C.accent1, HEX.ink, `next ${i + 1}`);
      text(s, nx[i][1], { x: 1.7, y: y + 0.24, w: 3.6, h: 0.4, fontSize: 17, bold: true });
      text(s, nx[i][2], { x: 5.3, y: y + 0.24, w: 7.2, h: 0.4, fontSize: 15, color: C.accent5 });
    }
    notes(s, "الخطوات الجاية:\n1) نكمّل تجارب الروبوت: الصوت العربي والكاميرا والحركة (العجل مرفوع الأول وبعدين على الأرض).\n" +
      "2) نجرب الشاشة أسرع (2 لـ 4 ميجاهرتز) بعد ما المكثف يتركب، وده هيخلي كل حاجة على الشاشة أسرع.\n" +
      "3) تعديل في السيرفر: سؤال زي \"ما حاصل جمع سبعة وخمسة\" لازم يرد 12.\n4) نقيس البطارية بتقعد قد إيه.\n5) نعمل جسم للروبوت يشيل الشاشة والزراير والسماعة والعجل.");
  }

  // =================================================================== 28. Closing
  {
    const s = slide("CLOSING", null, null, "Report");
    s.addText("Thank you", { placeholder: "title" });
    s.addText("Questions? Ask BMO too.", { placeholder: "body" });
    text(s, "Code, wiring guide and test reports: GitHub repository ecu-repot-, firmware/arduino/BMO", { x: 0.7, y: 5.1, w: 6.2, h: 0.7, fontSize: 14, color: C.background2 });
    robot(s, 7.7, 1.15, 4.6, `${GIF}/bmo-faces.gif`, "BMO robot");
    notes(s, "شكرًا. لو فيه أسئلة نقدر نجاوب، ونقدر كمان نسأل BMO نفسه قدام الدكتورة.\nالكود وشرح التوصيل وتقارير الاختبار كلها على GitHub.");
  }

  await pres.writeFile({ fileName: OUT });
  if (applyTheme) await applyTheme(OUT, THEME);
  console.log("wrote", OUT);
})().catch((e) => { console.error(e); process.exit(1); });
