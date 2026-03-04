# AudioWaves (C++ / FFmpeg)

Проект поддерживает:
- **Windows GUI:** Win32 API + Direct2D.
- **Linux CLI:** проверка декодирования/анализа FFmpeg.

## Быстрый ответ на вопрос "как собрать exe через g++"

Сделан полностью автоматический скрипт:

```bash
./scripts/build_exe_gpp.sh
```

Что делает скрипт автоматически:
1. Ставит пакеты через `apt` (`mingw g++`, `cmake`, `ninja`, `wget`, `unzip`).
2. Скачивает FFmpeg prebuilt (win64) в `.deps/`.
3. Конфигурирует CMake с toolchain `x86_64-w64-mingw32-g++`.
4. Собирает `audiowaves.exe`.

Итоговый exe:

```text
build-mingw-release/audiowaves.exe
```

---

## Ручная сборка exe через g++ (MinGW cross, Linux)

### 1) Установить зависимости

```bash
sudo apt update
sudo apt install -y g++-mingw-w64-x86-64 cmake ninja-build wget unzip
```

### 2) Скачать FFmpeg (Windows build)

```bash
mkdir -p .deps
wget -O .deps/ffmpeg-win64.zip \
  https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-win64-gpl-shared.zip
unzip -q .deps/ffmpeg-win64.zip -d .deps/
mv .deps/ffmpeg-master-latest-win64-gpl-shared .deps/ffmpeg-win64
```

### 3) Сборка

```bash
cmake -S . -B build-mingw-release \
  -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw64-gpp.cmake \
  -DFFMPEG_ROOT=.deps/ffmpeg-win64
cmake --build build-mingw-release -j
```

---

## Windows (MSVC) сборка `.exe`

```bat
cd /d C:\path\to\audiowaves
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DFFMPEG_ROOT=C:/deps/ffmpeg -DAW_USE_STATIC_RUNTIME=ON
cmake --build build --config Release
```

EXE:

```text
build\Release\audiowaves.exe
```

---

## Linux сборка (native)

```bash
sudo apt update
sudo apt install -y build-essential cmake pkg-config \
  libavformat-dev libavcodec-dev libavutil-dev libswresample-dev

cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux -j
./build-linux/audiowaves /path/to/file.mp3
```

---

## Архитектура

- `Player` — декодирование и воспроизведение.
- `AudioAnalyzer` — фоновый анализ waveform (min/max buckets).
- `WaveformRenderer` — отрисовка и кэш waveform (Windows only).
- `MainWindow` — Win32/Direct2D UI (Windows only).

