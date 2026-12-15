# Koral Audio (C++20 / C++17 / C17) — Guía de Compilación Linux, Android & GitHub Actions

Reproductor de audio nativo modular en **C17, C++17 y C++20**, diseñado para funcionar **100% offline** en **Linux** (MX Linux 23 / Debian 12, Fedora, Ubuntu, Arch, ARM64/ARMv7 y CPUs antiguos sin AVX como Pentium E5800 Penryn + NVIDIA GT 610) y **Android** (API 24+ / Android 7.0+ vía NDK + JNI + Jetpack Compose, sin permiso `INTERNET`).

## Cobertura de Codecs, Etiquetas de Calidad e Identidades UI
- **Lossy & Surround**: `MP1`, `MP2`, `MP3`, `AAC-LC/HE-AAC/xHE-AAC` (`.aac`, `.m4a`, `.mp4`), **Dolby `AC-3`**, **Dolby Digital Plus `E-AC-3`**, **Dolby `AC-4`**, `DTS / DTS-HD MA`, **`Opus` estéreo y multicanal (5.1/7.1)**, `Vorbis`, `Musepack`, `Speex`, `WMA/WMA Pro`, `ATRAC3/9`, `RealAudio`.
- **Lossless & Hi-Res**: `FLAC`, **`ALAC` (Apple Lossless)**, `WavPack (.wv)`, `Monkey's Audio (.ape)`, `TTA`, `TAK`, `OptimFROG`, `Dolby TrueHD / MLP`, `WAV/RF64/BWF`, `AIFF/AIFC`, `CAF`, `DSD (DSF/DFF/SACD)`.
- **Etiquetas de calidad automáticas**: `DOLBY ATMOS`, `HI-RES` (`>=24-bit` o `>=88.2 kHz`), `CD QUALITY` (`16-bit/44.1 kHz`), `DSD MASTER`, `SURROUND 5.1/7.1`, `LOSSY` y `TRACKER / CHIP`.
- **Ecualizador Profesional**: 10, 15 o **31 bandas ISO (1/3 octava, 20 Hz–20 kHz)** (`Peaking`, `LowShelf`, `HighShelf`, `LowPass`, `HighPass`), omisión de bandas en 0 dB y limpieza de denormales para Penryn/ARMv7.
- **Identidades Visuales y Paridad Geométrica**: `Studio DAW Dark`, `Nordic Editorial`, `Compact Classic (640x480 / 1280x1024)`, `Material Touch Unified`, `Pure OLED`, emblemas vectoriales normalizados idénticos (`resonance_prism`, `waveform_badge`, `vinyl_disc`, `spectrum_bars`) en Android Jetpack Compose `Canvas`, Linux SDL3 y Web `.kskin` / `.koral-ui.json`, más mezclador libre e importación/exportación de interfaces.
- **Motor Adaptativo de Transiciones, Metadatos y Analítica Offline**: Crossfade inteligente de 8 curvas (Lineal, Equal Power, S-Curve, Cosenoidal y Asimétrica), escáner de silencio en segundo plano C++17 (`BackgroundSilenceScanner`) sin impacto en tiempo real, recorte de silencio pre-analizado, soporte multi-artista/multi-género/ISRC/UPC/Copyright/SRLC, historial local, recomendaciones híbridas y Recap offline.
- **Escritorios Linux Compatibles**: Detección automática de **Wayland, X11, XFCE, KDE Plasma, GNOME, Trinity (TDE), LXQt, MATE, Sway e Hyprland** con selección de bandeja (`StatusNotifierItem` / `XEmbed`) y MPRIS2, además de adaptación automática desde **`640x480`** (`--viewport 640x480`).
- **Permisos Mínimos y Controles Android**: Sin permiso `INTERNET`. Únicamente `READ_MEDIA_AUDIO` (o `READ_EXTERNAL_STORAGE` hasta API 32), `FOREGROUND_SERVICE_MEDIA_PLAYBACK`, `POST_NOTIFICATIONS` y `WAKE_LOCK`, habilitando `KoralMediaService` (notificación, pantalla de bloqueo, AVRCP) y `KoralWidgetProvider` (widget de inicio).

## 1. Dependencias en Linux (MX Linux / Debian / Ubuntu, Fedora, Arch)
- **MX Linux 23 / Debian 12 / Ubuntu**:
  ```bash
  sudo apt install cmake g++ pkg-config libpipewire-0.3-dev libsdl3-dev libavformat-dev libavcodec-dev libavutil-dev libswresample-dev
  ```
- **Fedora**:
  ```bash
  sudo dnf install cmake gcc-c++ pkgconf-pkg-config pipewire-devel SDL3-devel ffmpeg-free-devel
  ```
- **Arch Linux**:
  ```bash
  sudo pacman -S cmake gcc pkgconf pipewire sdl3 ffmpeg
  ```

## 2. Compilar para Pentium E5800 (Penryn sin AVX) / Multi-DE Linux + PipeWire 1.0
```bash
cd native
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release \
  -DKORAL_ARCH_PENRYN_SAFE=ON \
  -DKORAL_LOW_SPEC_BUILD=ON \
  -DKORAL_ENABLE_FFMPEG=ON \
  -DKORAL_ENABLE_PIPEWIRE=ON
cmake --build build-linux -j2
ctest --test-dir build-linux --output-on-failure
./build-linux/koral_bench
./build-linux/koral_linux --low-spec --skin studio_dark --viewport 640x480 --portable --scan ~/Music
```
*(Si usas OpenGL 4.6 en GT 610 driver 390.157 puedes omitir `--software-render`, o activarlo si prefieres renderizado 100% CPU).*

## 3. Compilar para Android (API 24+ / Dispositivos Antiguos y Actuales)
Requisitos: Android Studio / SDK 35 + NDK (r26+) + CMake 3.22.1.
```bash
cd native/android
./gradlew assembleRelease
# Split APKs por ABI (arm64-v8a, armeabi-v7a, x86_64, x86) + Universal:
./gradlew assembleRelease -PsplitApks=true
# Android App Bundle (.aab):
./gradlew bundleRelease
```

## 4. Empaquetado Automático en GitHub Actions (Linux y Android)
El repositorio incluye 3 workflows listos en `.github/workflows/`:
- `ci-tests.yml`: Compila y ejecuta las 20 suites C17/C++17/C++20 bajo GCC & Clang con ASAN/UBSAN + smoke test Penryn SSSE3.
- `build-linux.yml`: Genera artefactos para **todas** las variantes Linux: `x86_64` (`.deb`, `.rpm`, `.tar.gz`, AppImage), `x86_64` Penryn sin AVX (`.deb`, `.tar.gz`), `aarch64` ARM64 (`.deb`, `.tar.gz`), `armv7l` 32-bit (`.tar.gz`), Arch Linux `.pkg.tar.zst` (`PKGBUILD`) y Flatpak (`com.koral.audioplayer.yml`).
- `build-android.yml`: Genera APK universal, APKs divididos por ABI (`arm64-v8a`, `armeabi-v7a`, `x86_64`, `x86`) y `.aab` listo para distribución offline.

