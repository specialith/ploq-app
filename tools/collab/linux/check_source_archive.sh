#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
#
# Checks that a Ploq source archive (tools/collab/linux/release_archives.sh) builds with no git and no
# network, the way a packager's build (Flatpak, distributions) would run:
#   1. an Ubuntu 22.04 image gets the build dependencies, with network: the setup from the archive's own
#      build_appimage.sh --setup-only (apt packages, PipeWire, Qt) and the AppImage tools,
#   2. a container from it with --network none unpacks the archive, checks there is no .git, puts a git
#      in front that only logs and fails, and runs build_appimage.sh,
#   3. the AppDir it built must hold the same files as Ploq-<version>-linux-x86_64.tar.gz, when given.
#
#   tools/collab/linux/check_source_archive.sh <Ploq-x.y.z-source.tar.gz> [--app <Ploq-x.y.z-linux-x86_64.tar.gz>] [-j <jobs>] [--out <dir>]
#
# Needs docker, or podman: CONTAINER="podman --cgroup-manager=cgroupfs" (e.g. in WSL).
set -euo pipefail

ARCHIVE=""
APP=""
JOBS=4
OUT=""
while [[ "$#" -gt 0 ]]; do
    case $1 in
        --app) APP="$2"; shift ;;
        -j|--jobs) JOBS="$2"; shift ;;
        --out) OUT="$2"; shift ;;
        -*) echo "Unknown parameter: $1"; exit 1 ;;
        *) ARCHIVE="$1" ;;
    esac
    shift
done
[[ -f "${ARCHIVE}" ]] || { echo "usage: $0 <Ploq-x.y.z-source.tar.gz> [--app <Ploq-x.y.z-linux-x86_64.tar.gz>] [-j <jobs>] [--out <dir>]"; exit 2; }
read -r -a CTR <<< "${CONTAINER:-docker}"
ARCHIVE="$(cd "$(dirname "${ARCHIVE}")" && pwd)/$(basename "${ARCHIVE}")"
NAME="$(basename "${ARCHIVE}" -source.tar.gz)" # Ploq-x.y.z
VERSION="${NAME#Ploq-}"
OUT="${OUT:-$(mktemp -d)}"
mkdir -p "${OUT}"
OUT="$(cd "${OUT}" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT

# 1. The dependency image, from the archive's own setup scripts.
mkdir -p "${WORK}/ctx" "${WORK}/in"
tar -xzf "${ARCHIVE}" -C "${WORK}/ctx" "${NAME}/tools/collab/linux/build_appimage.sh" "${NAME}/buildscripts/ci/linux/setup.sh"
cat > "${WORK}/ctx/Dockerfile" <<EOF
FROM docker.io/library/ubuntu:22.04
COPY ${NAME} /tmp/setup
RUN cd /tmp/setup && bash tools/collab/linux/build_appimage.sh --setup-only && rm -rf /tmp/setup
# The AppImage tools buildscripts/ci/linux/tools/make_appimage.sh would download while packaging.
RUN mkdir -p /root/build_tools/appimagetool /root/build_tools/linuxdeploy \\
 && curl -fsSL -o /root/build_tools/appimagetool/appimagetool https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage \\
 && curl -fsSL -o /root/build_tools/linuxdeploy/linuxdeploy https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage \\
 && curl -fsSL -o /root/build_tools/linuxdeploy/linuxdeploy-plugin-qt https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage \\
 && curl -fsSL -o /root/build_tools/runtime-x86_64 https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-x86_64 \\
 && chmod +x /root/build_tools/appimagetool/* /root/build_tools/linuxdeploy/* \\
 && mv /root/build_tools/appimagetool/appimagetool /root/build_tools/appimagetool-real
# appimagetool downloads the AppImage runtime while packaging: hand it the one fetched above.
RUN printf '#!/bin/sh\\nif [ "\$1" = --version ]; then exec /root/build_tools/appimagetool-real "\$@"; fi\\nexec /root/build_tools/appimagetool-real --runtime-file /root/build_tools/runtime-x86_64 "\$@"\\n' > /root/build_tools/appimagetool/appimagetool \\
 && chmod +x /root/build_tools/appimagetool/appimagetool
EOF
"${CTR[@]}" build -t ploq-source-check "${WORK}/ctx"

# 2. The build, with no network.
cp "${ARCHIVE}" "${WORK}/in/source.tar.gz"
cat > "${WORK}/in/build.sh" <<EOF
#!/bin/bash
set -euo pipefail
echo "network interfaces: \$(tail -n +3 /proc/net/dev | cut -d: -f1 | tr -d ' ' | tr '\n' ' ')"
if getent hosts github.com > /dev/null; then echo "DNS works: this container is not offline"; exit 1; fi
mkdir -p /opt/gitstub
printf '#!/bin/sh\necho "git \$*  (in \$PWD)" >> /out/git-calls.log\nexit 128\n' > /opt/gitstub/git
chmod +x /opt/gitstub/git
export PATH=/opt/gitstub:\$PATH
: > /out/git-calls.log
mkdir /build && tar -xzf /in/source.tar.gz -C /build
cd /build/${NAME}
if [[ -e .git ]]; then echo "the archive has a .git"; exit 1; fi
bash tools/collab/linux/build_appimage.sh -j ${JOBS}
cp build-appimage/${NAME}-x86_64.AppImage /out/
(cd build-appimage/${NAME}-x86_64.AppDir && find . -mindepth 1 -printf '%P\n' | sort) > /out/appdir-files.txt
EOF
"${CTR[@]}" run --rm --network none -v "${WORK}/in:/in:ro" -v "${OUT}:/out" ploq-source-check bash /in/build.sh 2>&1 | tee "${OUT}/build.log"
[[ -f "${OUT}/${NAME}-x86_64.AppImage" ]] || { echo "FAILED: no AppImage"; exit 1; }
echo "git calls during the build (each one failed):"
sort "${OUT}/git-calls.log" | uniq -c

# 3. Same files as the release's app archive.
# Not compared: OpenSSL 1.1, which buildscripts/ci/linux/tools/make_appimage.sh copies only when the build
# machine happens to have it (GitHub's runner image does; Ubuntu 22.04 itself doesn't, and Qt 6 uses the
# system's OpenSSL 3). That comes from the machine, not from the source archive.
MACHINE_ONLY='^lib/lib(ssl|crypto)\.so\.1\.1$'
if [[ -n "${APP}" ]]; then
    tar -tzf "${APP}" | sed -e "s,^${NAME}-linux-x86_64/\?,," -e 's,/$,,' | grep -v '^$' | sort > "${OUT}/release-files-all.txt"
    grep -v -E "${MACHINE_ONLY}" "${OUT}/release-files-all.txt" > "${OUT}/release-files.txt" || true
    grep -v -E "${MACHINE_ONLY}" "${OUT}/appdir-files.txt" > "${OUT}/appdir-files.tmp" || true
    mv "${OUT}/appdir-files.tmp" "${OUT}/appdir-files.txt"
    grep -E "${MACHINE_ONLY}" "${OUT}/release-files-all.txt" | sed 's/^/not compared (from the build machine): /' || true
    if ! diff -u "${OUT}/release-files.txt" "${OUT}/appdir-files.txt" > "${OUT}/files.diff"; then
        echo "FAILED: the source archive's build differs from ${APP##*/}:"; head -40 "${OUT}/files.diff"; exit 1
    fi
    echo "Same $(wc -l < "${OUT}/appdir-files.txt") files as ${APP##*/}."
fi
echo "OK: ${ARCHIVE##*/} builds with no git and no network (Ploq ${VERSION}). Output: ${OUT}"
