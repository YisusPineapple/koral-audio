# Registro de Cambios (Changelog) — Koral Audio

Todos los cambios relevantes del proyecto se documentan en este archivo siguiendo [Keep a Changelog](https://keepachangelog.com/es-ES/1.1.0/).

## [Sin publicar] — Correcciones

### Documentación y honestidad técnica
- Se aclara que este repositorio nativo es actualmente una **biblioteca de audio y motor DSP** (sin decodificación ni salida real a dispositivo todavía; decisión §8.4).
- Se retiran cifras no reproducibles (`302 KB`, `173,68×`; decisión §8.5) y referencias a dependencias web inexistentes en el repositorio nativo.
- Se corrige la descripción de objetivos Linux a **4 objetivos de compilación en 3 arquitecturas**.
- Se mueve `core_cpp/schema.sql` a `docs/future/schema.sql` (decisión §8.3: sin SQLite por ahora).

### Persistencia, integridad y pruebas (Fase 1)
- **P3.5**: `#undef NDEBUG`, macro `CHECK(expr)` y extracción de llamadas con efectos secundarios en `tests/test_suite.cpp` para que las pruebas fallen realmente en Release.
- **P1.3**: generador único de IDs en `LibraryStore`, deduplicación por ruta/identidad y escaneo consciente de hojas `.cue`.
- **P1.4**: índice `id_to_index_` O(1) y `remove_track` en `LibraryStore`, verificado con 50 000 pistas sintéticas (`SIL`/`RG`/`LYR`).
- **P1.5**: `load_atomic` falla con error explícito al alcanzar `kMaxStateLines` sin sobrescribir el estado en memoria ni `.bak`.
- **P2.4**: `save_atomic` ejecuta `::fsync` sobre el archivo temporal antes de `rename` y sobre el directorio padre después en sistemas POSIX (Linux y Android).

### Build, CI y empaquetado (Fase 2)
- **P4.5**: validación de manifiesto Flatpak (`koral-linux-manifest-check`) y `appstreamcli validate` sin `|| true`.
- **P4.6**: eliminada descarga continua sin versión fija/SHA-256 de `appimagetool`.
- **P4.7**: `PKGBUILD` con URL real y sin dependencias sin uso (`pipewire`, `sdl3`, `ffmpeg`).
- **P4.8**: añadido `permissions: contents: read` en los tres workflows.
- **P4.9**: `CPACK_PACKAGE_CONTACT` actualizado con contacto real.
- **P4.10**: eliminadas opciones/macros sin uso en CMake (`KORAL_ENABLE_FFMPEG`, `KORAL_ENABLE_PIPEWIRE`, `KORAL_ENABLE_SDL3`), manteniendo las banderas Penryn (`-march=core2 -mssse3 -mtune=generic`).
- **P4.11**: eliminados `READ_MEDIA_AUDIO` y `READ_EXTERNAL_STORAGE` sin uso en Android (cero permiso `INTERNET`).

---

## [1.0.0] - 2026-12-14

### Lanzamiento Oficial v1.0.0
- **Motor Nativo C17 (`phazor_ng`) con 0 B de RAM Estática y Reconfiguración en Tiempo Real**: Los 4 módulos DSP en C17 (`phazor_engine.o`, `phazor_biquad.o`, `phazor_bs2b.o`, `phazor_replaygain.o`) suman solo `15,735 B` (~15.4 KB) de sección `.text` y `0 B` en `.data/.bss`. El búfer circular lock-free es reasignable en caliente vía `phazor_reconfigure_buffers()` (`1000..12000 ms` conservando tramas PCM), junto con quantum hardware (`128..2048` frames), cola DMA (`2..4` períodos), bloque de decodificación (`512..4096`), pool preasignado (`2..64 MB`), prioridades POSIX RT (`SCHED_FIFO/RR/OTHER` vía `phazor_apply_posix_rt_priority()`), calibración Oboe/AAudio MMAP (`64..480f` en Android NDK), `mlock` opcional y limpieza `FTZ/DAZ` anti-denormales.
- **Compilación Compacta `-Os` y Huella Binaria Medida (Linux & Android NDK)**: El binario nativo `koral_linux` (`x86_64`) se reduce de `634,208 B` (`-O2`, `.data=2,928 B`, `.bss=736 B`) a `302,504 B` (`-Os -DKORAL_LOW_SPEC_DEFAULT=1` Penryn/SSSE3 sin AVX, `-52.3%` de peso, `.data=1,912 B`, `.bss=736 B`). Perfiles ABI listos en CI para Linux ARM64/ARMv7 y Android NDK r26 (`arm64-v8a`, `armeabi-v7a`, `x86_64`).
- **Motor de Transiciones y Crossfade Adaptativo (C++17/C++20)**: Modos *Desactivado*, *Tiempo Fijo Inteligente* y *AutoMix* con escaneo de silencios iniciales/finales en segundo plano, respeto de álbumes, igualación LUFS, 8 curvas de volumen y límite Low-Spec (`<=4000 ms` y 0% FFT en vivo).
- **Ecualizador Desplegable de 10 / 15 / 31 Bandas ISO + ReplayGain 2.0**: 16 presets desplegables por categorías, filtros RBJ Biquad, BS2B crossfeed y análisis True-Peak 4× EBU R128.
- **Letras Sincronizadas Milimétricas**: Soporte `.lrc`, `.elrc` y `.srlc`, Kana→Romaji offline, deriva visual `±500 ms`, enfoque/desenfoque configurable y offset `±1 ms / ±5 ms` independiente por cada canción.
- **Identidades Visuales y Empaquetador `.kskin` Comprimido**: 7 skins base mezclables, perfiles guardados y exportación/importación `.kskin` PKZIP/DEFLATE (`RFC 1951`) lista para Linux, Android y Web.
- **Motor Visual Material 3 Expressive (M3E)**: Curvas de aceleración/desaceleración `emphasizedDecelerate` (`[0.05, 0.7, 0.1, 1.0]`), `emphasizedAccelerate` (`[0.3, 0.0, 0.8, 0.15]`), `expressiveOvershoot` y resortes calibrados `fastSpatial`/`volumeSpatial`/`floatingDock`/`defaultSpatial`/`slowSpatial` (60–240Hz+) en sliders de volumen, dock flotante, modales y cajones DSP.
- **Integración Completa Linux y Android**: Atajos globales configurables, gestos táctiles, conectividad Bluetooth (códec LDAC/aptX, compensación de latencia), notificaciones configurables (Like, Shuffle, Repeat, Seek) vía MPRIS2 (`notify-send`) y Media3 Lockscreen, además de Wrapped Offline PNG (`1080×1080` y `1080×1920`).
- **Verificación & Licenciamiento**: `20/20` suites nativas C17/C++17/C++20 (`-Wall -Wextra -Wpedantic -Werror`), benchmark `koral_bench` (`173.68×` tiempo real), pruebas unitarias TypeScript y publicación bajo `GPL-3.0-or-later` con `LICENSE`, `NOTICE`, `CREDITS.md`, `README.md`, `CONTRIBUTING.md`, `SECURITY.md`, `CODE_OF_CONDUCT.md` y `THIRD_PARTY_NOTICES.md`.
