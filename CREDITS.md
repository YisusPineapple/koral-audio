# Créditos, Atribuciones y Licencias — Koral Audio

**Koral Audio** es software libre publicado bajo la licencia **GNU General Public License v3.0 o posterior (`GPL-3.0-or-later`)**.  
Copyright © 2026 **Jesús Piña** (`jesuspina0930@gmail.com`) y colaboradores.

---

## 1. Implementación Original Propia (Clean-Room)

- **Motor de Audio C17 (`engine_c/`)**: mezclado lock-free, búfer circular adaptable (`--low-spec`), filtros biquad IIR, limitador suave, curvas de transición asimétricas y evaluación ReplayGain / True Peak.
- **Núcleo C++17 / C++20 (`core_cpp/`)**: escáner de silencios en segundo plano C++17, gestor offline `.cue` / `.m3u8` / `.pls` / `.xspf`, analizador de letras `.lrc` / `.elrc` / `.srlc`, motor adaptativo *AutoMix*, analítica 100% local, identidades visuales `.kskin`, notificaciones Linux MPRIS2/Desktop y seguridad de rutas/etiquetas.
- **Clientes Nativos (`linux/` y `android/`)**: lanzador multi-escritorio Linux y aplicación Android Jetpack Compose + JNI + Media3 `KoralMediaService` + `KoralWidgetProvider`.

---

## 2. Bibliotecas y Dependencias Opcionales de Terceros

| Proyecto / Librería | Propósito | Licencia | Enlace / Notas |
| :--- | :--- | :--- | :--- |
| **FFmpeg** (`libavformat`, `libavcodec`, `libavutil`, `libswresample`) | Decodificación de contenedores y códecs (AC-4, E-AC-3, AC-3, ALAC, FLAC, Opus, WavPack, MKV, MP4) | LGPL-2.1+ o GPL-2.0+ (según configuración del sistema) | Enlace dinámico opcional en Linux (`KORAL_ENABLE_FFMPEG=ON`) |
| **PipeWire** (`libpipewire-0.3`) | Salida de audio nativa de baja latencia en Linux | MIT License | Enlace dinámico opcional (`KORAL_ENABLE_PIPEWIRE=ON`) |
| **ALSA** (`alsa-lib`) | Salida directa de hardware Bit-Perfect en Linux | LGPL-2.1+ | Enlace opcional en Linux |
| **SDL3** | Ventana multiplataforma, entrada y renderizado 2D en Linux | zlib License | Enlace opcional (`KORAL_ENABLE_SDL3=ON`) |
| **AndroidX Core, Activity Compose, Material3 & Media3** | Interfaz móvil Android, notificación media enriquecida, pantalla de bloqueo y widget | Apache License 2.0 | Dependencias estándar declaradas en `android/app/build.gradle.kts` |
| **Google Guava (`ListenableFuture`)** | Futuros asíncronos usados por Media3 `MediaController` / `SimpleBasePlayer` | Apache License 2.0 | Incluido vía `androidx.media3:media3-session` |
| **Oboe / AAudio / OpenSL ES** | Salida de audio nativa en Android NDK | Apache License 2.0 / Android NDK | Enlazado en binario Android |
| **CMake & CPack** | Sistema de compilación y empaquetado Linux / Android NDK | BSD-3-Clause License | Toolchain de `CMakeLists.txt` |

---

## 3. Estándares Abiertos, Algoritmos Matemáticos y Tipografías

- **RBJ Audio EQ Cookbook**: ecuaciones biquad de referencia de dominio público por Robert Bristow-Johnson (reimplementadas en `phazor_biquad.c`).
- **BS2B (Bauer Stereophonic-to-Binaural)**: modelo acústico para escucha con auriculares descrito por Boris Mikhaylov; implementado desde cero mediante filtros biquad en `phazor_bs2b.c`.
- **EBU R128 / ITU-R BS.1770 / ReplayGain 2.0**: estándares abiertos de sonoridad integrada y True Peak.
- **ITU-R BS.775**: matriz estándar de downmix multicanal (5.1 / 7.1 a estéreo).
- **MPRIS2, StatusNotifierItem & freedesktop.org Desktop Notifications**: especificaciones abiertas D-Bus para integración con XFCE, KDE Plasma, GNOME, Wayland y Trinity.
- **Red Book CUE, M3U8, PLS, XSPF & LRC/eLRC/SRLC**: estándares abiertos para listas y letras sincronizadas.
- **PKZIP APPNOTE / DEFLATE (RFC 1951)**: estándar abierto compatible con el empaquetador comprimido `.kskin`.
- **Tipografías de Código Abierto (Web Companion / Diseño `.kskin`)**:
  - *Plus Jakarta Sans*, *Outfit*, *Manrope*, *DM Sans*, *Fraunces*, *Barlow Condensed* y *JetBrains Mono* — licenciadas bajo **SIL Open Font License 1.1 (OFL-1.1)**.
- **Iconografía de interfaz web**: *Lucide Icons* (ISC License) sobre React, Motion, Tailwind CSS, Vite y Express (**MIT License**).

---

## 4. Cumplimiento Legal y Garantía

Este programa se distribuye **SIN NINGUNA GARANTÍA**, sin siquiera la garantía implícita de comerciabilidad o idoneidad para un propósito particular. Consulta [`LICENSE`](LICENSE) para el texto íntegro de la GNU GPLv3 y [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) para el detalle técnico por componente.

