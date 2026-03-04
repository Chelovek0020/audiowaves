#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEPS_DIR="${ROOT_DIR}/.deps"
FFMPEG_DIR="${DEPS_DIR}/ffmpeg-win64"
BUILD_DIR="${ROOT_DIR}/build-mingw-release"
FFMPEG_ZIP="${DEPS_DIR}/ffmpeg-win64.zip"
FFMPEG_URL="https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl-shared.zip"

ensure_cmd() {
  command -v "$1" >/dev/null 2>&1 || {
    echo "[ERROR] Missing command: $1"
    exit 1
  }
}

install_packages_apt() {
  if ! command -v apt-get >/dev/null 2>&1; then
    echo "[INFO] apt-get not found, skipping package auto-install."
    return
  fi

  local SUDO=""
  if [[ "${EUID}" -ne 0 ]]; then
    SUDO="sudo"
  fi

  echo "[INFO] Installing build dependencies via apt..."
  ${SUDO} apt-get update
  ${SUDO} apt-get install -y --no-install-recommends \
    ca-certificates \
    cmake \
    g++-mingw-w64-x86-64 \
    make \
    ninja-build \
    unzip \
    wget
}

prepare_ffmpeg() {
  mkdir -p "${DEPS_DIR}"

  if [[ ! -f "${FFMPEG_ZIP}" ]]; then
    echo "[INFO] Downloading FFmpeg build..."
    wget -O "${FFMPEG_ZIP}" "${FFMPEG_URL}"
  fi

  if [[ ! -d "${FFMPEG_DIR}" ]]; then
    echo "[INFO] Unpacking FFmpeg..."
    rm -rf "${DEPS_DIR}/ffmpeg-unpack"
    mkdir -p "${DEPS_DIR}/ffmpeg-unpack"
    unzip -q "${FFMPEG_ZIP}" -d "${DEPS_DIR}/ffmpeg-unpack"

    local extracted
    extracted="$(find "${DEPS_DIR}/ffmpeg-unpack" -mindepth 1 -maxdepth 1 -type d | head -n1)"
    if [[ -z "${extracted}" ]]; then
      echo "[ERROR] Could not locate extracted FFmpeg directory"
      exit 1
    fi

    mv "${extracted}" "${FFMPEG_DIR}"
    rm -rf "${DEPS_DIR}/ffmpeg-unpack"
  fi

  if [[ ! -d "${FFMPEG_DIR}/include" || ! -d "${FFMPEG_DIR}/lib" ]]; then
    echo "[ERROR] FFmpeg package does not contain expected include/lib layout"
    exit 1
  fi
}

build_exe() {
  ensure_cmd cmake
  ensure_cmd x86_64-w64-mingw32-g++

  cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" \
    -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="${ROOT_DIR}/cmake/toolchains/mingw64-gpp.cmake" \
    -DFFMPEG_ROOT="${FFMPEG_DIR}"

  cmake --build "${BUILD_DIR}" -j

  if [[ -f "${BUILD_DIR}/audiowaves.exe" ]]; then
    echo "[OK] EXE built: ${BUILD_DIR}/audiowaves.exe"
  else
    echo "[ERROR] Build completed but audiowaves.exe not found"
    exit 1
  fi
}

install_packages_apt
prepare_ffmpeg
build_exe
