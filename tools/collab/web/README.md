# Ploq's web editor

Ploq in the browser: this app built for WebAssembly. A score opens at `https://<your server>/compose/<projectId>`,
and everything (layout, drawing, editing, undo) runs in the browser tab. The server only serves the files, signs
people in with its website's cookie, stores the score and runs the room that keeps everyone in sync, so a browser tab
and a desktop Ploq can edit the same score live.

The editor always talks to the server that served its page (`location.origin`). Nothing is hard-coded: a build
uploaded to a local [ploq-server](https://github.com/specialith/ploq-server) works with that server only.

Not there yet: playback (no sound font is loaded), opening or saving files on your computer (the score comes from and
goes back to the server).

## Build

On Linux or WSL. It's a full build of the app, so give it plenty of disk and time.

Toolchain, once:

- Qt 6.10.2 for WebAssembly (single-threaded) and the matching desktop Qt (for the host tools), e.g. with
  [aqtinstall](https://github.com/miurahr/aqtinstall), with the modules `qt5compat qtshadertools qtwebsockets`,
  in `/root/Qt` (`wasm_singlethread` and `gcc_64`)
- [emsdk](https://emscripten.org/docs/getting_started/downloads.html) 4.0.7 in `/root/wasm_tools/emsdk`
- Node.js in `/root/node` (or on your `PATH`), `cmake`, `ninja`, `rsync`

(Those paths are what `build_wasm.sh` expects. Change them at the top of the script if yours differ.)

Then:

```sh
bash tools/collab/web/build_wasm.sh --collab ON
```

It copies the source to `$WORK` (default `/root/ploq-web`), builds there, and leaves the result in
`$WORK/build.artifacts`: `MuseScoreStudio.js`, `MuseScoreStudio.wasm`, `distr/*.js`, and the page's own
`editor.js` / `editor.css` (from `page/` here). `--collab OFF` builds the plain upstream web app without
collaboration. That one is only for trying the web build, and it can't open scores from a server.

`serve.mjs` serves a build locally (`node tools/collab/web/serve.mjs <dir>`) for looking at the plain build. The
collaborative editor needs a ploq-server around it (below).

## Try it with a local ploq-server

Run [ploq-server](https://github.com/specialith/ploq-server) on your computer (`npm run migrate:local`, then
`npm run dev`: http://127.0.0.1:8799), and from that checkout upload the build to its local `EDITOR` bucket:

```sh
node scripts/editor-upload.mjs <path to build.artifacts> <version> --local --persist-to .wrangler/local
```

`<version>` is any name you like (`2026.12.01-1`). The script compresses each file, uploads it under that version,
then points `editor/current.json` at it, so open pages switch only once every file is there. Uploading a new editor
doesn't need a restart.

After that, `/compose/<projectId>` opens scores in the browser, and invite pages offer "Open in browser". A server
without an uploaded editor answers 404 there and simply doesn't offer it.

## Where the code is

- `src/collab` with `Q_OS_WASM`: sign-in by the site's cookie (`internal/browsersignin_web.cpp`), joining the
  score's room from `/compose/<id>`, no desktop-only parts (updates, crash reports, local sockets)
- `src/web/appshell`: the web app's window (QML), including the phone layout and touch keypad
- `page/`: the page glue the server's `/compose` page loads
- `docs/collab/UPSTREAM.md`: upstream MuseScore web changes we ported by hand, for future merges

The server side (the `/compose` page, the editor's files, rooms joined by cookie) is in ploq-server's `src/editor.js`
and `src/core.js`.
