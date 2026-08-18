#!/usr/bin/env bash
#
# Collects a finished build into a self-contained directory and archives it.
#
#   scripts/package.sh <build-dir> <version> [out-dir]
#
# The frontend is embedded into the executable by bin2hpp, so an install is just
# the binaries -- plus, on Windows, the DLLs they were linked against (the MSYS2
# clang64 runtime and WebView2Loader).
#
# Produces, in <out-dir>:
#   supcom-prefs-edit-linux-x86_64-<version>.tar.gz   (Linux)
#   supcom-prefs-edit-windows-x86_64-<version>.zip    (Windows)

set -euo pipefail

BUILD_DIR="${1:?usage: package.sh <build-dir> <version> [out-dir]}"
VERSION="${2:?usage: package.sh <build-dir> <version> [out-dir]}"
OUT_DIR="${3:-dist}"

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" &>/dev/null && pwd)"
SOURCE_DIR="$(cd -- "${SCRIPT_DIR}/.." &>/dev/null && pwd)"

BIN_DIR="${BUILD_DIR}/bin"
if [[ ! -d "${BIN_DIR}" ]]; then
    echo "error: no bin directory at ${BIN_DIR} -- was the project built?" >&2
    exit 1
fi

if [[ -f "${BIN_DIR}/supcom-prefs-edit.exe" ]]; then
    PLATFORM="windows"
    SUFFIX=".exe"
else
    PLATFORM="linux"
    SUFFIX=""
fi

NAME="supcom-prefs-edit-${PLATFORM}-x86_64-${VERSION}"
STAGE="${OUT_DIR}/${NAME}"

rm -rf "${STAGE}"
mkdir -p "${STAGE}"

cp "${BIN_DIR}/supcom-prefs-edit${SUFFIX}" "${STAGE}/"
cp "${BIN_DIR}/spe-cli${SUFFIX}" "${STAGE}/"

# A sample Game.prefs, so the default "file A" of a fresh config resolves to
# something real instead of a dangling relative path.
mkdir -p "${STAGE}/data"
cp "${SOURCE_DIR}/data/Game.prefs" "${STAGE}/data/"

if [[ "${PLATFORM}" == "windows" ]]; then
    # WebView2Loader.dll is dropped next to the executables by Nui's webview
    # cmake; without it the window never opens.
    cp "${BIN_DIR}/WebView2Loader.dll" "${STAGE}/"

    # The MSYS2 runtime DLLs (libc++, libunwind, ...). ldd also lists system
    # libraries out of C:/Windows, which must not be redistributed -- so keep
    # only what lives inside the MSYS2 environment prefix. ldd may print those
    # either rooted ("/clang64/bin/...") or with a drive ("C:/msys64/clang64/..."),
    # hence the substring match rather than an anchored one.
    for exe in "${STAGE}/supcom-prefs-edit.exe" "${STAGE}/spe-cli.exe"; do
        while read -r dll; do
            [[ -f "${dll}" ]] || continue
            cp -n "${dll}" "${STAGE}/"
        done < <(ldd "${exe}" | awk '/=>/ { print $3 }' | grep -iE '(clang64|mingw64|ucrt64)/bin/')
    done
fi

mkdir -p "${OUT_DIR}"
if [[ "${PLATFORM}" == "windows" ]]; then
    (cd "${OUT_DIR}" && zip -r -q "${NAME}.zip" "${NAME}")
    echo "${OUT_DIR}/${NAME}.zip"
else
    tar -czf "${OUT_DIR}/${NAME}.tar.gz" -C "${OUT_DIR}" "${NAME}"
    echo "${OUT_DIR}/${NAME}.tar.gz"
fi
