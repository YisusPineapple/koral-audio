# Koral Audio (Native C17 / C++17 / C++20 Core)

Paquete nativo completo de **Koral Audio**, listo para compilar offline en **Linux** y **Android** o publicar directamente en GitHub con CI/CD automatizado.

## Características Principales

- **Motor C17 Lock-Free (`engine_c/`)**: Renderizado de audio de baja latencia con búfer circular reasignable en vivo (`1000..12000 ms`), calibración POSIX RT (`SCHED_FIFO/RR/OTHER`), parámetros Oboe/AAudio MMAP para Android NDK, downmix multicanal ITU-R BS.775, ReplayGain 2.0 + True Peak 4×, crossfeed BS2B y salida Bit-Perfect / DSD directo.
- **Núcleo C++17/C++20 (`core_cpp/`)**:
  - Ecualizador paramétrico de 10, 15 y 31 bandas ISO con 16 presets y autoholgura.
  - Escáner de silencio en segundo plano C++17 (`SilenceStreamScanner`) con bloques RMS de 10 ms e histéresis.
  - Motor de transiciones adaptativo (`AdaptiveTransitionEngine`) con 8 curvas, modo Tiempo Fijo Inteligente, AutoMix y límite Low-Spec `<=4s` (0% FFT en vivo).
  - Gestión de `.cue`, `.m3u8`, `.pls`, `.xspf`, letras `.lrc`/`.elrc`/`.srlc` con offset por canción, ReplayGain EBU R128, analítica offline y `.kskin`.
- **Linux Multi-Desktop (`linux/`)**: Detección automática de Wayland, X11, XFCE, KDE Plasma, GNOME, Trinity, Sway/Hyprland, control MPRIS2 D-Bus y notificaciones `org.freedesktop.Notifications` sin shell, adaptabilidad desde `640×480` y scripts `.deb`, `.rpm`, AppImage, Flatpak y Arch `PKGBUILD`.
- **Android NDK + Compose (`android/`)**: CMake + JNI (`nativeReconfigureBuffers` y parámetros Oboe/AAudio) + `KoralMediaService` (`DefaultMediaNotificationProvider`, pantalla de bloqueo, AVRCP y auto-pausa Bluetooth `ACTION_AUDIO_BECOMING_NOISY`), `KoralWidgetProvider` sincronizado y cero permiso `INTERNET`.
- **Pruebas Integradas (`tests/`)**: 20 suites unitarias C17/C++17/C++20 + benchmark `koral_bench`.

## Compilación y Publicación en GitHub

Este directorio ya está aislado de la interfaz web de desarrollo: al extraer `koral-audio-github-repo.tar.gz` obtienes únicamente el código nativo, `CMakeLists.txt`, `.github/workflows/` y la documentación GPLv3 lista para `git init && git push`.

Lee la guía detallada en [`BUILD.md`](BUILD.md). Para hardware clásico x86_64 sin AVX (p. ej. Intel Penryn):

```bash
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release \
  -DKORAL_ARCH_PENRYN_SAFE=ON -DKORAL_LOW_SPEC_BUILD=ON
cmake --build build-linux -j"$(nproc)"
ctest --test-dir build-linux --output-on-failure
./build-linux/koral_bench
./build-linux/koral_linux --low-spec --skin studio_dark --viewport 640x480 --mpris2-status
```

## Licencia, Créditos y Terceros

Este paquete está licenciado bajo **GNU GPL-3.0-or-later** ([`LICENSE`](LICENSE)). Consulta [`NOTICE`](NOTICE), [`CREDITS.md`](CREDITS.md), [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md), [`CONTRIBUTING.md`](CONTRIBUTING.md), [`CODE_OF_CONDUCT.md`](CODE_OF_CONDUCT.md) y [`SECURITY.md`](SECURITY.md).

