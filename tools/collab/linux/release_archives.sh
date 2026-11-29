#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
#
# The two plain archives a release carries next to the AppImage, for people who package Ploq
# themselves (Flatpak, distributions):
#
#   Ploq-<version>-source.tar.gz        builds with no git checkout and no network:
#       - the committed files at HEAD minus .public-exclude (what tools/collab/publish-public.mjs leaves out),
#       - local_build_revision.env: the commit, which a build otherwise asks git for,
#       - offline-deps/: the third-party sources CMake would download while configuring (HarfBuzz,
#         mnxdom, nlohmann_json, json-schema-validator), exactly the ones this build used;
#         tools/collab/PloqOfflineDeps.cmake points the build at them.
#   Ploq-<version>-linux-x86_64.tar.gz  the AppDir that went into the AppImage (bundled Qt and libraries),
#       as a folder: run Ploq-<version>-linux-x86_64/AppRun.
#
# Run after tools/collab/linux/build_appimage.sh, in the same checkout:
#   tools/collab/linux/release_archives.sh [--build-dir <dir>] [--out <dir>]
# Defaults: --build-dir build-appimage, --out the build dir.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
BUILD_DIR="${ROOT}/build-appimage"
OUT=""

while [[ "$#" -gt 0 ]]; do
    case $1 in
        --build-dir) BUILD_DIR="$2"; shift ;;
        --out) OUT="$2"; shift ;;
        *) echo "Unknown parameter: $1"; exit 1 ;;
    esac
    shift
done
BUILD_DIR="$(cd "${BUILD_DIR}" && pwd)"
OUT="${OUT:-${BUILD_DIR}}"
mkdir -p "${OUT}"
OUT="$(cd "${OUT}" && pwd)"
cd "${ROOT}"

VERSION="$(git show HEAD:src/collab/PLOQ_VERSION | head -n1 | tr -d '[:space:]')"
COMMIT="$(git rev-parse HEAD)"
REVISION="$(git rev-parse --short=7 HEAD)"
EPOCH="$(git log -1 --format=%ct HEAD)" # every file gets the commit's time: same input, same archive
APPDIR_NAME="Ploq-${VERSION}-x86_64.AppDir"
DEPS="${BUILD_DIR}/_deps"
[[ -d "${BUILD_DIR}/${APPDIR_NAME}" ]] || { echo "${BUILD_DIR}/${APPDIR_NAME} is missing: run build_appimage.sh first"; exit 1; }
[[ -d "${DEPS}" ]] || { echo "${DEPS} is missing: run build_appimage.sh first"; exit 1; }

# gzip -n: no name or time in the gzip header either.
pack() { # <dir to run tar in> <output> <tar arguments...>
    local dir="$1" out="$2"; shift 2
    tar --sort=name --owner=0 --group=0 --numeric-owner --mtime="@${EPOCH}" -C "${dir}" -cf - "$@" | gzip -n -9 > "${out}.part"
    mv "${out}.part" "${out}"
    ls -l "${out}"
}

STAGE="$(mktemp -d "${OUT}/.source-XXXXXX")"
trap 'rm -rf "${STAGE}"' EXIT
SRC_NAME="Ploq-${VERSION}"
SRC="${STAGE}/${SRC_NAME}"
mkdir -p "${SRC}"

# 1. HEAD's files minus .public-exclude, the way publish-public.mjs builds the public tree: a throwaway
#    index (the real one is untouched), each excluded path removed from it. In the public repo
#    .public-exclude itself isn't there (it excludes itself) and neither is anything it lists.
INDEX="${STAGE}/index"
GIT_INDEX_FILE="${INDEX}" git read-tree HEAD
if [[ -f .public-exclude ]]; then
    while IFS= read -r path || [[ -n "${path}" ]]; do
        path="$(printf '%s' "${path}" | tr -d '\r' | sed 's/^[[:space:]]*//; s/[[:space:]]*$//')"
        [[ -z "${path}" || "${path}" == \#* ]] && continue
        GIT_INDEX_FILE="${INDEX}" git rm -r --cached -q --ignore-unmatch -- "${path}"
    done < .public-exclude
fi
TREE="$(GIT_INDEX_FILE="${INDEX}" git write-tree)"
rm -f "${INDEX}"
git archive --format=tar "${TREE}" | tar -x -C "${SRC}"

# 2. What the build asks git for. CMake reads local_build_revision.env (buildscripts/cmake/TryUseLocalRevision.cmake),
#    build_appimage.sh too when there is no .git.
printf '%s\n' "${REVISION}" > "${SRC}/local_build_revision.env"

# 3. What CMake downloads while configuring, from this build's _deps (so the versions are the ones this
#    release was built with). FetchContent sources are <name>-src; HarfBuzz comes from musescore/muse_deps
#    (src/framework/draw/cmake/SetupHarfBuzz.cmake). Anything else there is a download this script
#    doesn't know about yet: stop rather than ship an archive that needs the network.
mkdir -p "${SRC}/offline-deps"
for entry in "${DEPS}"/*; do
    name="$(basename "${entry}")"
    case "${name}" in
        *-build|*-subbuild|*-tmp) ;;
        *-src) cp -a "${entry}" "${SRC}/offline-deps/${name%-src}" ;;
        harfbuzz)
            [[ -f "${entry}/harfbuzz/CMakeLists.txt" ]] || { echo "${entry}/harfbuzz has no CMakeLists.txt"; exit 1; }
            mkdir -p "${SRC}/offline-deps/harfbuzz"
            cp -a "${entry}/harfbuzz" "${SRC}/offline-deps/harfbuzz/harfbuzz" ;;
        *) echo "Unknown download in ${DEPS}: ${name}. Add it to tools/collab/linux/release_archives.sh and tools/collab/PloqOfflineDeps.cmake."; exit 1 ;;
    esac
done
# Their git metadata (FetchContent clones, mnxdom's submodule) isn't source.
find "${SRC}/offline-deps" -name .git -prune -exec rm -rf {} +
DEP_LIST="$(cd "${SRC}/offline-deps" && ls -1)"
cat > "${SRC}/offline-deps/README.md" <<EOF
# Third-party sources for an offline build

Ploq ${VERSION}, commit ${COMMIT}.

A build from a git checkout downloads these while CMake configures. This source archive carries the
copies the release build used, and \`tools/collab/PloqOfflineDeps.cmake\` points CMake at them
whenever this folder exists, so nothing is downloaded (FetchContent runs fully disconnected).
Each folder keeps its project's own license file.

$(printf '%s\n' "${DEP_LIST}" | sed 's/^/- /')

To use your own copy of one instead (for example a system library), pass the usual option, e.g.
\`-DMUE_COMPILE_USE_SYSTEM_HARFBUZZ=ON\`, or \`-DFETCHCONTENT_SOURCE_DIR_MNXDOM=<path>\`.

The build revision comes from \`local_build_revision.env\` (no git needed).
EOF
echo "offline-deps: $(printf '%s ' ${DEP_LIST})"

pack "${STAGE}" "${OUT}/Ploq-${VERSION}-source.tar.gz" "${SRC_NAME}"

# 4. The built app: the AppDir make_appimage.sh packed into the AppImage, under a plain name.
pack "${BUILD_DIR}" "${OUT}/Ploq-${VERSION}-linux-x86_64.tar.gz" \
    --transform "s,^${APPDIR_NAME},Ploq-${VERSION}-linux-x86_64," "${APPDIR_NAME}"
