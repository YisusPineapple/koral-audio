# Koral Audio (C17 / C++17 / C++20) — Guía de compilación

Biblioteca de audio y motor DSP offline en **C17, C++17 y C++20**, pensada para **Linux** (incluidas CPUs x86_64 sin AVX como Pentium Penryn, ARM64 y ARMv7) y **Android** (API 24+, sin permiso `INTERNET`).

## Soporte de formatos (estado real)

- **Decodificación**: **no implementada todavía**.
  - **Planificado en Fase 1 (§8.1)**: `WAV` (`dr_wav`), `FLAC` (`dr_flac`), `MP3` (`dr_mp3`), `Vorbis` (`stb_vorbis`) y `Opus` estéreo (`libopus`).
  - **Sin soporte en esta fase**: `AAC/M4A`, `AC-4`, `DSD`, `TrueHD`, `E-AC-3`, `AC-3`, `DTS` y `Opus` multicanal.
- **Inspección de cabeceras**: `CodecRegistry::probe_magic_header` identifica firmas/extensiones sin decodificar audio.

## 1. Requisitos en Linux

- Compilador C17/C++20 (`gcc`/`g++` o `clang`/`clang++`).
- `cmake` (>= 3.20) y opcionalmente `ninja`.
- No se requieren FFmpeg, PipeWire ni SDL3 en la configuración actual.

## 2. Compilar y probar en Linux (desde la raíz del repositorio)

```bash
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release \
  -DKORAL_ARCH_PENRYN_SAFE=ON \
  -DKORAL_LOW_SPEC_BUILD=ON \
  -DKORAL_BUILD_TESTS=ON
cmake --build build-linux -j"$(nproc)"
ctest --test-dir build-linux --output-on-failure
```

Para desarrollo y validación con asserts estándar activos:

```bash
cmake -S . -B build-dbg -DCMAKE_BUILD_TYPE=Debug -DKORAL_BUILD_TESTS=ON
cmake --build build-dbg -j"$(nproc)"
ctest --test-dir build-dbg --output-on-failure
```

## 3. Compilar en Android (API 24+)

Requisitos: Android SDK 35, NDK r26+, CMake 3.22.1 y Gradle 8.9.

Nota (P4.2): este repositorio todavía **no incluye `gradlew` ni `gradle-wrapper.jar`**. Usa `gradle` instalado en el entorno (como en `.github/workflows/build-android.yml`) hasta añadir el wrapper:

```bash
cd android
gradle assembleRelease --no-daemon
gradle bundleRelease --no-daemon
```

## 4. Workflows de GitHub Actions

- `.github/workflows/ci-tests.yml`: compila y ejecuta las pruebas nativas con GCC/Clang (ASan+UBSan y perfil Penryn SSSE3).
- `.github/workflows/build-linux.yml`: **4 objetivos en 3 arquitecturas** (`x86_64-generic`, `x86_64-penryn-legacy`, `aarch64-arm64`, `armv7l-armhf`), además de empaquetado Arch y validación de manifiesto Flatpak/AppStream (`koral-linux-manifest-check`).
- `.github/workflows/build-android.yml`: compila APK universal, splits por ABI y `.aab`.
