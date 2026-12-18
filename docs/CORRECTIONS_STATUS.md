# Estado de correcciones

Base: commit 0e2575b (Koral Audio v1.0). Rama base: correcciones/baseline-nativo (7648219).

## Decisiones (§8)
- 8.1 Decodificación: Fase 1 (dr_wav, dr_flac, dr_mp3, stb_vorbis, libopus). AAC/M4A queda sin soporte en esta fase.
- 8.2 Salida: miniaudio en Linux y Android.
- 8.3 SQLite: no por ahora; core_cpp/schema.sql pasa a docs/future/.
- 8.4 Presentación: biblioteca de audio y motor DSP.
- 8.5 Cifras: retirar 302 KB y 173,68×.

## Correcciones del Paso 0 (discrepancias sobre el brief)
- H1: confirmado con fase en `double` (`std::sin(2*pi*0.25*i + pi/4)` -> muestras `±0.707107`; `sample_peak = 0.707107`, `true_peak = 0.707107` en `core_cpp/src/loudness_analyzer.cpp`, en lugar de `1.0`).
- H2: **discrepante** — gating presente; K-weighting ausente; LUFS no conformes (`core_cpp/src/loudness_analyzer.cpp`, líneas 24–95: implementa bloques de 400 ms con solape del 75 %, ponderación LFE/surround, gating absoluto `-70.0` LUFS y relativo `-10.0` LU, pero omite el filtrado K-weighting).

## Tareas
- [x] P3.5 (correcciones/fase-1): `#undef NDEBUG`, macro `CHECK` y llamadas explícitas en `tests/test_suite.cpp`.
- [x] P1.3 (correcciones/fase-1): generador único de IDs en `LibraryStore`, deduplicación por ruta/identidad y escaneo consciente de `.cue`.
- [x] P1.4 (correcciones/fase-1): índice `id_to_index_` O(1) y `remove_track` en `LibraryStore`, test con 50 000 pistas.
- [x] P1.5 (correcciones/fase-1): fallo explícito al alcanzar `kMaxStateLines` sin sobrescribir estado ni `.bak`.
- [x] P2.4 (correcciones/fase-1): `::fsync` del archivo temporal y del directorio padre en `save_atomic` (POSIX/Android).
- [x] P2.5 (correcciones/fase-2): `core_cpp/schema.sql` movido a `docs/future/schema.sql` con aviso en `docs/future/README.md` (decisión §8.3).
- [x] P4.5 (correcciones/fase-2): `appstreamcli validate` sin `|| true` y artefacto renombrado a `koral-linux-manifest-check` en `.github/workflows/build-linux.yml` (YAML/CI no verificable en este entorno).
- [x] P4.6 (correcciones/fase-2): descarga de `appimagetool` fijada y condicionada a `APPIMAGETOOL_URL` + `APPIMAGETOOL_SHA256` en `.github/workflows/build-linux.yml` (no verificable en este entorno).
- [x] P4.7 (correcciones/fase-2): `url` real y eliminación de `pipewire`/`sdl3`/`ffmpeg` sin uso en `linux/packaging/PKGBUILD` (no verificable en este entorno).
- [x] P4.8 (correcciones/fase-2): `permissions: contents: read` en `ci-tests.yml`, `build-android.yml` y `build-linux.yml` (no verificable en este entorno).
- [x] P4.9 (correcciones/fase-2): `CPACK_PACKAGE_CONTACT` real en `CMakeLists.txt` (no verificable en este entorno).
- [x] P4.10 (correcciones/fase-2): eliminadas opciones/flags `KORAL_ENABLE_*` / `KORAL_HAS_*` sin uso y dependencias apt/pacman sobrantes; banderas Penryn conservadas en `CMakeLists.txt` (no verificable en este entorno).
- [x] P4.11 (correcciones/fase-2): eliminados permisos `READ_MEDIA_AUDIO` y `READ_EXTERNAL_STORAGE` sin uso en `AndroidManifest.xml` y `MainActivity.kt` (compilación Android/Gradle no verificable en este entorno).
- [x] P5.1/P5.2 (correcciones/fase-2): sección honesta «Estado actual» y retirada de afirmaciones no respaldadas (`302 KB`, `173,68×`, etc.) en `README.md`.
- [x] P5.3 (correcciones/fase-2): rutas reales y estado honesto en `BUILD.md` y `CONTRIBUTING.md`.
- [x] P5.4 (correcciones/fase-2): retiradas dependencias solo-web en `THIRD_PARTY_NOTICES.md`.
- [x] P5.5 (correcciones/fase-2): añadida sección `Correcciones` en `CHANGELOG.md` sin reescribir historial.
- [x] P1.1 (correcciones/fase-3): anillo SPSC C11 atómico en `engine_c/src/phazor_engine.c` (`read_pos`, `write_pos`, `eos` con `acquire`/`release`, sin `count` compartido, `slot_count = capacity_frames + 1`), `ctx->state` y `ctx->frames_rendered` atómicos, guardia `PHAZOR_STATE_STOPPED` en `phazor_reconfigure_buffers` y modelo de hilos documentado en `engine_c/include/phazor_ng.h`. Verificado con ThreadSanitizer (0 carreras, 8 080 128 frames empujados / 7 984 128 renderizados en 2 s), ASan+UBSan y 25 suites en Release/Debug.
- [x] P1.2 (correcciones/fase-3): `nativeRenderAudio` en `android/jni/koral_jni.cpp` sin `std::lock_guard<std::mutex>` usando `audio_snapshot` atómico + contador `active_renders` para drenar antes de `phazor_destroy` (compilación Android/NDK/JNI no verificable en este entorno).
