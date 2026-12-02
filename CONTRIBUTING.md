# Contributing

Corrections, clearer explanations and new lessons for the Overlays track are all welcome. Lessons that apply to every ACAP belong in the [Foundations repository](https://github.com/Mo3he/Axis_ACAP_Tutorials) instead. If a step didn't work for you, an issue with your camera model, AXIS OS version, operating system and runtime (Docker or Podman) helps the most.

## Lesson layout

Every lesson is a folder under `lessons/` named `NN-short-name`:

```text
lessons/05-example/
├── README.md     the lesson text, with front matter (title, summary, time, needs, code)
├── build.sh      copied unchanged from another lesson
├── Dockerfile    builds the app from this folder (see an existing lesson)
├── app/          manifest.json, LICENSE, Makefile, C code, html/
└── images/       WebP images only
```

Every lesson must build from its own folder, so it can be copied out as a starting point. `build-all.sh` fails if a lesson's `build.sh` differs from the others.

Each README follows the same sections, in this order: *What you'll learn*, *The idea*, *Build, install and run*, *What you should see*, *How the code works*, *Try it yourself*, *If something goes wrong*, *Next*. Show real log output from a camera, not invented output.

## Writing style

- Short sentences, active voice, second person ("you").
- American spelling, sentence-case headings, no em dashes.
- `AXIS OS` for the operating system, `->` for menu paths (**System -> Events**).
- Every code block has a language. Explain each new API the first time it appears.
- Callouts use GitHub syntax (`> [!NOTE]`, `> [!TIP]`, `> [!WARNING]`, `> [!IMPORTANT]`).
- OS or runtime specific steps go in tabs: `<!-- tabs:os -->`, then a `### Windows` / `### macOS` / `### Linux` heading per tab, then `<!-- /tabs -->`.
- Folder layouts use a fenced block with the language `tree`: the usual box-drawing tree, four characters per level, names ending in `/` are folders, and a description after two or more spaces. Start a description with `(built)` for output the build creates. The site draws it with icons; GitHub shows the text.
- Who-talks-to-whom diagrams use a fenced block with the language `sequence`. The first line lists the participants, `Browser | Camera [checks the login] | App` (text in brackets is a subtitle); then one step per line: `A -> B: label` for a request, `B --> A: label` for a reply, `A: label` for a note, `# Title` for a divider. See Foundations lesson 4.

## App conventions

- `appName` is `ov_<name>` in this repository; `friendlyName` uses letters, digits, spaces, `-` and `_` only (a colon breaks the package file name).
- Manifest schema `2.0.0`, non-root (no `user` field), `compatibleOsVersions` from `12.10.68` to `13`.
- Placeholder vendor details (`"vendor": "Your name"`, `"vendorId": "0000000000"`, `"vendorUrl": "https://example.com"`). `build.sh` replaces them from `VENDOR` and `VENDOR_ID`.
- Apps never listen on a network interface; web APIs listen on `127.0.0.1` behind `reverseProxy`.
- Compile with `-Wall -Wextra -Werror`, and log every failure with the reason.
- Overlay apps use Axoverlay 2: the manifest sets `resources.overlay` to `{"enabled": true, "required": true}`, and the app makes one overlay per stream, sized as a fraction of the stream and passed through `axo_get_aligned_size()`. They set `XDG_CACHE_HOME` to their `localdata` folder before using Cairo.
- If `axo_get_buffer()` returns `AXO_ERR_WAIT` or `AXO_ERR_NO_STREAM`, skip that update instead of logging an error.
- Legacy versions in `legacy/` keep the old rules: `com.axis.Graphics2.*` and `com.axis.Overlay2.*` under `resources.dbus.requiredMethods`, and never call `axoverlay_set_overlay_position()` or `axoverlay_create_overlay()` from inside a render or adjustment callback.

## Images

Diagrams are drawn as SVG (`images/name.svg`) and linked in the Markdown as `images/name.webp`: the site embeds the SVG so it follows the light and dark theme, and `npm run site` renders the WebP copy that GitHub shows. All other images are **WebP only**, and never show people or anything private. Camera images come from `tools/screenshots.mjs`, which starts each lesson app, takes a frame from the live video (snapshots are taken before an overlay is drawn) and writes WebP directly. Point the camera at a neutral test scene first:

```sh
npm ci
CAM=... CAM_USER=... CAM_PASS=... npm run screenshots
```

## Before you open a pull request

```sh
./build-all.sh        # every lesson builds, both architectures
npm run site          # regenerate docs/ and commit it with your change
```

Install and run the lessons you changed on a camera, look at the live view, and update `CHANGELOG.md`. `tools/devtest.sh` runs every lesson on real cameras and checks its log.

## Adding a track

Tracks are listed in the [Foundations repository](https://github.com/Mo3he/Axis_ACAP_Tutorials/blob/main/CONTRIBUTING.md#adding-a-track).
