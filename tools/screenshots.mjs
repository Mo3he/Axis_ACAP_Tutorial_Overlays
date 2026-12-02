#!/usr/bin/env node
// Capture the lesson images: start each overlay app on the camera, take a
// frame from the live video and crop it to what the lesson shows. WebP only.
//
//   export CAM=192.168.0.90 CAM_USER=root CAM_PASS=secret   (CAM_SCHEME=https for HTTPS)
//   npm run screenshots                 # every shot
//   npm run screenshots -- clock        # only shots whose name contains "clock"
//
// The lesson apps must be installed. The images show the camera's view, so
// point it at a neutral test scene first: no people, nothing private.

import path from "node:path";
import { fileURLToPath } from "node:url";
import sharp from "sharp";
import { authFetch, grabFrame } from "./frame.mjs";

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const APPS = ["ov_clock", "ov_values", "ov_graphics", "ov_boxes"];

// Each shot: the app to run, and the part of the picture to keep, as
// fractions (left, top, width, height). null keeps the whole picture.
const SHOTS = [
  { name: "clock", app: "ov_clock", file: "lessons/01-clock/images/clock.webp", crop: [0.75, 0, 0.25, 0.11] },
  { name: "values", app: "ov_values", file: "lessons/02-values/images/values.webp", crop: [0, 0.75, 0.27, 0.25] },
  { name: "graphics", app: "ov_graphics", file: "lessons/03-graphics/images/graphics.webp", crop: [0.63, 0.77, 0.37, 0.23] },
  { name: "boxes", app: "ov_boxes", file: "lessons/04-boxes/images/boxes.webp", crop: null },
];

const control = async (action, app) => (await (await authFetch(`/axis-cgi/applications/control.cgi?action=${action}&package=${app}`)).text()).trim();
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

const filter = process.argv[2] || "";
for (const shot of SHOTS.filter((s) => s.name.includes(filter))) {
  // Only this lesson's overlay on the picture.
  for (const app of APPS) await control("stop", app);
  const started = await control("start", shot.app);
  if (!started.startsWith("OK")) throw new Error(`${shot.app}: ${started}`);
  await sleep(shot.app === "ov_boxes" ? 25000 : 8000);
  const frame = await grabFrame(4);
  let image = sharp(frame);
  if (shot.crop) {
    const { width, height } = await image.metadata();
    const [l, t, w, h] = shot.crop;
    image = sharp(await image.extract({ left: Math.round(l * width), top: Math.round(t * height), width: Math.round(w * width), height: Math.round(h * height) }).toBuffer());
  }
  const { width } = await image.metadata();
  await image.resize(Math.min(width, 960)).webp({ quality: 80 }).toFile(path.join(ROOT, shot.file));
  console.log("saved", shot.file);
  await control("stop", shot.app);
}
