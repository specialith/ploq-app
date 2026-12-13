# Merging MuseScore updates into Ploq

The GitHub repo's history starts with **one commit containing MuseScore Studio v4.7.7** ("MuseScore
Studio v4.7.7 (upstream base)"). MuseScore's full history isn't on GitHub here because its first
commit (2012) contains `test/ntest/core`, a 105 MB file, and GitHub rejects files over 100 MB.
(A public GitHub *fork* of musescore/MuseScore wouldn't have this problem, but forks of public
repos can't be private.)

Releases merged since then, each as one squashed commit named "Merge MuseScore Studio vX.Y.Z (squashed)":

| Release | Merged |
|---|---|
| v4.7.8 | 2026-12-12 (no conflicts) |

To merge a MuseScore release, tell your local git that the base commit really is upstream v4.7.7,
and that each of those merge commits contains its release. Then merge "squashed", so no upstream
history (and no 105 MB file) gets pushed.

## One-time setup in a clone

```sh
git remote add upstream https://github.com/musescore/MuseScore.git   # if not already there
git fetch upstream --tags
# The base commit is the first commit on main:
BASE=$(git rev-list --max-parents=0 main)
git replace --graft "$BASE" v4.7.7
# Each release merge gets its release as a second parent:
git log --format='%H %s' --grep='^Merge MuseScore Studio v[0-9.]* (squashed)$' main |
while read sha _ _ _ tag _; do git replace --graft "$sha" "$sha^" "$tag"; done
```

`git replace` is local only: it isn't pushed, and it only changes how *your* git sees history.

If git says `unable to read <sha>` for an upstream file, an earlier fetch left objects out (seen
2026-12-12: 21 were missing behind `upstream/4.7`). Delete the upstream refs that reach them and fetch
again from a tag that is whole: `git update-ref -d refs/remotes/upstream/4.7`, then
`git fetch --negotiation-tip=v4.7.7 --no-tags upstream "+refs/heads/4.7:refs/remotes/upstream/4.7"`.
`git rev-list --objects --missing=print v4.7.7..upstream/4.7` lists what is missing (lines starting `?`).

## Merging a release (e.g. v4.8.0)

```sh
git fetch upstream --tags
git checkout main
git merge --squash v4.8.0
# Resolve conflicts. Ours should only be the small "COLLAB:" hooks in upstream files
# (git grep -n "COLLAB:" lists them). Rebuild, run both instances, test.
git commit -m "Merge MuseScore Studio v4.8.0 (squashed)"
git --no-replace-objects push
```

Then record that this commit contains v4.8.0, so the *next* merge starts from there:

```sh
MERGED=$(git rev-parse HEAD)
git replace --graft "$MERGED" "$MERGED^" v4.8.0
```

## Pushing

Once the graft is set up, push with **`git --no-replace-objects push`**, so git ignores the local
graft and can't try to upload upstream history. Never use `--follow-tags` (upstream tags point at
upstream history). If a push ever tries to upload hundreds of MB, stop. Something pulled upstream
history in (for example a merge that wasn't `--squash`).

## Upstream commits ported by hand

Changes copied from upstream MuseScore commits that are in no release we've merged (latest: v4.7.8),
so a merge that brings in those commits knows our version of the same change. All came in on branch
`web-experiment` (Nov 2026), all in MuseScore's web build (`src/web`), all from upstream `main`
(none of them is in a 4.7.x release, 4.7.8 included: it doesn't touch `src/web`).

| Upstream commit | What it does upstream | What we took |
|---|---|---|
| `ef1ca8deca` "Updated CMakeLists for web" | `src/web/appshell/CMakeLists.txt` from `declare_module` to `muse_create_module`; `SetupConfigure.cmake` concurrent options for wasm only | The `src/web/appshell/CMakeLists.txt` part, applied as is (`git apply`). Not the `SetupConfigure.cmake` part. |
| `8dde257c0a` "web/appshell: remove obsolete ui actions, exclude unused models from build" | Deletes `applicationuiactions.*`, `applicationactioncontroller.*`; leaves `notationpagemodel` / `notationstatusbarmodel` out of the build | Only leaving the two models out of the build (and their `qmlRegisterType`). We **kept** `applicationuiactions` / `applicationactioncontroller` (4.7.7's menu still uses their actions). |
| `fea88707a3` "web/appshell: use shared appshell interfaces and configuration" | Deletes the web copies of `iappshellconfiguration.h`, `appshelltypes.h`, `appshellconfiguration.*`, `istartupscenario.h`; compiles `src/appshell`'s instead | Same deletions and the same `APPSHELL_SRC_DIR` block, by hand (the patch didn't apply: upstream reformatted the license headers). Different: `StartupScenario::runOnSplashScreen()` returns `void` and `runAfterSplashScreen()` stays `void` (4.7.7's interface); upstream moved the promise to `runAfterSplashScreen`. |

Not ported, on purpose (they depend on other upstream `main` work):
- `b3f167a243` "move qml to qt_add_qml_module": we serve the web QML from `appshell.qrc` under
  `/qt/qml/MuseScore/AppShell/platform/linux/` instead (see the COLLAB: note in its CMakeLists).
  Upstream also renamed the main file to `platform/web/Main.qml` and moved the QML into
  `qml/MuseScore/AppShell/`. Expect conflicts on every file in `src/web/appshell/qml`.
- `9b0b6fcce0` "port app menu to commands", `8a95aad4a4` "shortcuts: set up the scopes in the app
  shells", and upstream's later move of the web page to the dock window layout.

**When a merge brings these in** (the first upstream release with upstream's reworked `src/web`):
take upstream's `src/web` as a whole and drop ours, then check which of our own web fixes are still
needed. `git grep -n "COLLAB:" -- src/web src/framework/*/internal/platform/web src/framework/audio/main/platform/web`
lists them. Most exist only because 4.7.7's web code had drifted from 4.7.7's interfaces
(`WebInteractive`, `WebAudioDriver`, `WebSoundFontController`, `WebApi`, the menu role name); upstream
has probably fixed them its own way. Keep the Ploq-specific ones: no default sound font
(`muapi.js` / `muimpl.js`), and whatever collab adds to the web page.
