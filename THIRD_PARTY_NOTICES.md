# Avisos de Software de Terceros — Koral Audio

**Koral Audio** (`Copyright © 2026 Jesús Piña <jesuspina0930@gmail.com> y colaboradores`) es software libre licenciado bajo **GNU GPL-3.0-or-later** ([`LICENSE`](LICENSE)).  
Para el desglose completo de estándares abiertos, algoritmos y tipografías consulta también [`CREDITS.md`](CREDITS.md) y [`NOTICE`](NOTICE).

| Componente | Uso en Koral Audio | Licencia | Estado / Integración |
| :--- | :--- | :--- | :--- |
| **FFmpeg** (`libavformat`, `libavcodec`, `libavutil`, `libswresample`) | Decodificación offline opcional de contenedores y codecs (AC-4, E-AC-3, AC-3, ALAC, FLAC, Opus, WavPack, MKV, MP4) | LGPL-2.1+ / GPL-2.0+ | Enlace dinámico opcional (`KORAL_ENABLE_FFMPEG`) |
| **SDL3** | Ventana multiplataforma, eventos de entrada y renderizado 2D acelerado/CPU para Linux | zlib License | Enlace opcional (`KORAL_ENABLE_SDL3`) |
| **PipeWire** (`libpipewire-0.3`) | Backend nativo de audio de baja latencia en Linux | MIT License | Enlace opcional (`KORAL_ENABLE_PIPEWIRE`) |
| **ALSA** (`alsa-lib`) | Salida directa de hardware Bit-Perfect en Linux | LGPL-2.1+ | Enlace opcional en Linux |
| **Oboe / AAudio / OpenSL ES** | Backend de audio nativo en Android NDK | Apache-2.0 / Android NDK | Enlace condicional Android |
| **Jetpack Compose & AndroidX Media3/AppCompat** | Interfaz móvil Android, notificación media con acciones configurables y widget | Apache-2.0 | Dependencias Gradle Android |
| **Google Guava (`ListenableFuture`)** | Futuros asíncronos requeridos por Media3 | Apache-2.0 | Transitiva de `media3-session` |
| **CMake / CPack** | Compilación multiplataforma y empaquetado Linux/NDK | BSD-3-Clause | Toolchain de compilación |
| **React, React DOM, Motion & Tailwind CSS** | Estudio web UI multiplataforma y sistema expresivo M3E | MIT License | Dependencias del estudio web |
| **Vite, Express, TypeScript, esbuild & tsx** | Servidor local de inspección y compilación web | MIT / Apache-2.0 | Herramientas de desarrollo web |
| **Tipografías OFL (Plus Jakarta Sans, Outfit, Manrope, DM Sans, Fraunces, Barlow Condensed, JetBrains Mono)** | Identidades visuales y tipografía de la consola UI | SIL Open Font License 1.1 | Fuentes libres (sin fuentes propietarias) |
| **Lucide Icons** | Iconografía UI en estudio web | ISC License | Solo en estudio web |

Todos los algoritmos DSP internos en `engine_c/` (`phazor_engine.c`, `phazor_biquad.c`, `phazor_bs2b.c`, `phazor_replaygain.c`), el empaquetador comprimido `.kskin` (PKZIP APPNOTE / RFC 1951) y el núcleo C++17/C++20 en `core_cpp/` son implementaciones propias originales (clean-room) basadas en estándares públicos (RBJ Audio EQ Cookbook, ITU-R BS.775, EBU R128 / ReplayGain 2.0, MPRIS2, Red Book CUE) sin dependencias de red ni librerías propietarias.

