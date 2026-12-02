// Grabs one frame from a running video stream, so overlays are included
// (a plain snapshot is taken before an app has had time to draw).
//
//   node tools/frame.mjs out.webp [seconds] [crop left,top,width,height]
//
// Uses CAM, CAM_USER, CAM_PASS and CAM_SCHEME like cam.sh. Writes WebP only.

import crypto from "node:crypto";
import sharp from "sharp";

const { CAM, CAM_USER, CAM_PASS } = process.env;
const SCHEME = process.env.CAM_SCHEME || "http";
if (process.env.CAM_INSECURE === "1") process.env.NODE_TLS_REJECT_UNAUTHORIZED = "0";

// Basic or Digest authentication, whichever the camera asks for.
export async function authFetch(urlPath, options = {}) {
  const url = `${SCHEME}://${CAM}${urlPath}`;
  const basic = "Basic " + Buffer.from(`${CAM_USER}:${CAM_PASS}`).toString("base64");
  let res = await fetch(url, { ...options, headers: { Authorization: basic } });
  const challenge = res.headers.get("www-authenticate") || "";
  if (res.status === 401 && /^Digest/i.test(challenge)) {
    await res.body?.cancel();
    const field = (n) => (challenge.match(new RegExp(`${n}="?([^",]+)"?`, "i")) || [])[1];
    const md5 = (s) => crypto.createHash("md5").update(s).digest("hex");
    const cnonce = crypto.randomBytes(8).toString("hex");
    const ha1 = md5(`${CAM_USER}:${field("realm")}:${CAM_PASS}`);
    const response = md5(`${ha1}:${field("nonce")}:00000001:${cnonce}:auth:${md5(`GET:${urlPath}`)}`);
    const header =
      `Digest username="${CAM_USER}", realm="${field("realm")}", nonce="${field("nonce")}", uri="${urlPath}", ` +
      `qop=auth, nc=00000001, cnonce="${cnonce}", response="${response}"` +
      (field("opaque") ? `, opaque="${field("opaque")}"` : "");
    res = await fetch(url, { ...options, headers: { Authorization: header } });
  }
  if (!res.ok) throw new Error(`${urlPath}: HTTP ${res.status}`);
  return res;
}

// Reads an MJPEG stream for `seconds` and returns the last whole JPEG frame.
export async function grabFrame(seconds = 4) {
  const ctl = new AbortController();
  const res = await authFetch("/axis-cgi/mjpg/video.cgi?fps=2", { signal: ctl.signal });
  const chunks = [];
  const start = Date.now();
  try {
    for await (const chunk of res.body) {
      chunks.push(chunk);
      if (Date.now() - start > seconds * 1000) break;
    }
  } finally {
    ctl.abort();
  }
  const buf = Buffer.concat(chunks);
  const end = buf.lastIndexOf(Buffer.from([0xff, 0xd9]));
  const begin = buf.lastIndexOf(Buffer.from([0xff, 0xd8]), end);
  if (begin < 0 || end < 0) throw new Error("No frame in the stream");
  return buf.subarray(begin, end + 2);
}

if (import.meta.url === `file://${process.argv[1]}`) {
  const [out, seconds, crop] = process.argv.slice(2);
  if (!out || !out.endsWith(".webp")) {
    console.error("Usage: node tools/frame.mjs out.webp [seconds] [left,top,width,height]");
    process.exit(1);
  }
  let image = sharp(await grabFrame(Number(seconds) || 4));
  if (crop) {
    const [left, top, width, height] = crop.split(",").map(Number);
    image = image.extract({ left, top, width, height });
  }
  await image.webp({ quality: 80 }).toFile(out);
  console.log("saved", out);
}
