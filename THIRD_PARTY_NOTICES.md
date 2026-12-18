# Avisos de Software de Terceros — Koral Audio

**Koral Audio** (`Copyright © 2026 Jesús Piña <jesuspina0930@gmail.com> y colaboradores`) es software libre licenciado bajo **GNU GPL-3.0-or-later** ([`LICENSE`](LICENSE)).

Para el desglose de estándares abiertos y algoritmos consulta también [`CREDITS.md`](CREDITS.md) y [`NOTICE`](NOTICE).

| Componente | Uso en Koral Audio (repositorio nativo) | Licencia | Estado / Integración |
| :--- | :--- | :--- | :--- |
| **AndroidX Media3 / Jetpack Compose / AppCompat** | Interfaz mínima Android, servicio `MediaSession` y notificación | Apache-2.0 | Dependencias Gradle en `android/` |
| **Google Guava (`ListenableFuture`)** | Futuros asíncronos requeridos por Media3 | Apache-2.0 | Transitiva de `media3-session` |
| **CMake / CPack** | Compilación y empaquetado Linux/NDK | BSD-3-Clause | Toolchain de compilación |
| **miniaudio** *(planificado, decisión §8.2)* | Salida de audio (`ma_device`) en Linux y Android | Public Domain / MIT-0 | Planificado (aún no enlazado) |
| **dr_wav / dr_flac / dr_mp3** *(planificado, decisión §8.1)* | Decodificación WAV, FLAC y MP3 en Fase 1 | Public Domain / MIT-0 | Planificado (aún no enlazado) |
| **stb_vorbis** *(planificado, decisión §8.1)* | Decodificación Vorbis en Fase 1 | Public Domain / MIT | Planificado (aún no enlazado) |
| **libopus** *(planificado, decisión §8.1)* | Decodificación Opus en Fase 1 | BSD-3-Clause | Planificado (aún no enlazado) |

Nota: este repositorio nativo **no** incluye React, Vite, Express, Tailwind CSS, TypeScript, `esbuild`, `tsx` ni `lucide-react`. Tampoco enlaza actualmente FFmpeg, PipeWire, SDL3 ni SQLite.

Todos los algoritmos DSP en `engine_c/` (`phazor_engine.c`, `phazor_biquad.c`, `phazor_bs2b.c`, `phazor_replaygain.c`) y el núcleo C++17/C++20 en `core_cpp/` son implementaciones propias bajo licencia **GPL-3.0-or-later**.
