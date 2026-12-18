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
- [x] P3.1 (correcciones/fase-4): filtro FIR polifásico 4× (4 fases × 12 taps Kaiser sinc, ganancia DC = 1.0, bordes zero-pad BS.1770-4 Anexo 2) en `core_cpp/src/loudness_analyzer.cpp`. Probe H1 `fs/4, fase π/4`: `sample_peak=0.707107`, `true_peak=1.01383`, `dBTP=+0.119294`.
- [x] P3.2 (correcciones/fase-4): cascada K-weighting ITU-R BS.1770-4 (tablas oficiales a 48 kHz + transformada bilineal analítica para otras frecuencias) en un solo paso continuo por canal en `core_cpp/src/loudness_analyzer.cpp`. Verificado a 48 kHz: `100Hz=-1.82851 LUFS`, `997Hz=+9.64e-5 LUFS`, `4kHz=+3.27696 LUFS`.
- [x] P3.3/P3.4 (correcciones/fase-4): pruebas en `tests/test_suite.cpp` para curva por defecto `PHAZOR_CURVE_EQUAL_POWER` (conservación de energía `g_out² + g_in² ≈ 1.0`), respuesta en frecuencia de `LOW_SHELF`/`HIGH_SHELF`/`LOW_PASS`/`HIGH_PASS` y crossfeed `PHAZOR_BS2B_DEFAULT` sin modificar `phazor_biquad.c` ni `phazor_bs2b.c`.
- [x] P6 (correcciones/fase-4): precalculado `to_lower(rule.value)` y `SmartFieldId` por regla en `core_cpp/src/smart_playlist.cpp`; resolución de `/proc/self/exe` con fallback a `argv[0]` en `linux/src/main_linux.cpp` (verificado con symlink `--portable --info`).
- [x] P2.3 (correcciones/fase-5): serialización `OPL`/`OTRK` de `PlaylistCueManager` en `LibraryStore::save_atomic`/`load_atomic` (parámetro opcional retrocompatible), conectada en `linux/src/main_linux.cpp` y `android/jni/koral_jni.cpp`. Verificado con prueba de ida y vuelta `.cue` y preservación ante fallo `kMaxStateLines`.
- [x] P2.2 (correcciones/fase-5): autoguardado atómico en `nativeImportCuePlaylist` (`android/jni/koral_jni.cpp`, compilación JNI no verificable en este entorno).
- [x] P4.1 (correcciones/fase-5): firma release por variables de entorno `KORAL_KEYSTORE_*` sin `signingConfigs.getByName("debug")` en `android/app/build.gradle.kts` y `.github/workflows/build-android.yml` (Gradle/Android/YAML no verificable en este entorno).
- [x] P4.3 (correcciones/fase-5): `ndk.abiFilters` solo cuando `splitApks` está desactivado en `android/app/build.gradle.kts` (no verificable en este entorno).
- [x] P4.4 (correcciones/fase-5): `CPACK_DEBIAN_PACKAGE_ARCHITECTURE` mapeado desde `CMAKE_SYSTEM_PROCESSOR` en `CMakeLists.txt` (banderas Penryn intactas; CMake/CPack no verificable en este entorno).
- [ ] P4.2 (pendiente externo): `gradle-wrapper.jar` no puede generarse sin JDK/Gradle en este contenedor; añadido `.github/workflows/generate-gradle-wrapper.yml` (`workflow_dispatch`, `permissions: contents: read`) para generar el wrapper oficial Gradle 8.9 en GitHub Actions y descargarlo como artefacto `koral-gradle-wrapper`.
- [x] P0.1 (correcciones/fase-6-audio): vendoreados `dr_wav.h`, `dr_flac.h`, `dr_mp3.h`, `stb_vorbis.c` en `third_party/` y creados `core_cpp/include/koral/audio_decoder.hpp`, `core_cpp/src/audio_decoder.cpp` y `core_cpp/src/third_party_impl.c`. Verificado WAV real en Suite 29 y `koral_linux --decode-check`; `M4A/AAC` rechazado explícitamente (§8.1). `libopus` opcional no enlazado.
- [x] P0.2 (correcciones/fase-6-audio): vendoreado `third_party/miniaudio.h` y creados `core_cpp/include/koral/audio_output.hpp` y `core_cpp/src/audio_output.cpp` (`ma_device`, callback RT sin `malloc`/mutex/I/O). Hardware de audio no verificable en este entorno.
- [x] P0.3 (correcciones/fase-6-audio): añadidos `--decode-check <file>` y `--play <file>` en `linux/src/main_linux.cpp` y objetivo `koral_third_party` en `CMakeLists.txt` (banderas Penryn intactas; CMake no verificable en este entorno).
- [x] P0.4 (correcciones/fase-6-audio): cableado `AudioDecoder` + `AudioOutputDevice` (`miniaudio`) en `android/jni/koral_jni.cpp` (`nativePlayFile`, `nativePausePlayback`, `nativeResumePlayback`, `nativeStopPlayback`, `nativeSeekFrame`, `nativeIsPlaying`) y `NativeBridge.kt` (compilación Android/NDK/JNI no verificable en este entorno).
- [x] P0.5 (correcciones/fase-6-audio): verificada decodificación real de WAV (`dr_wav`), FLAC (`dr_flac`), MP3 (`dr_mp3`) y OGG Vorbis (`stb_vorbis`) generados con `ffmpeg` mediante `koral_linux --decode-check` (24 000 frames exactos en los 4 formatos; `M4A/AAC` rechazado explícitamente).
- [x] P2.1 (correcciones/fase-6-audio): `NativeBridge.nativeInit` movido a `nativeLifecycleExecutor` en segundo plano en `MainActivity.kt`, actualizando `trackCount` por `runOnUiThread` y serializando `nativeShutdown` (compilación Kotlin/Gradle no verificable en este entorno).
- [x] CI hygiene (correcciones/fase-7-ci-cleanup): `third_party/` marcado como `SYSTEM` en `CMakeLists.txt` (evita falsos positivos `-Werror` en Clang/GCC), trigger `correcciones/**` y etiqueta `29` suites en `.github/workflows/ci-tests.yml`, y limpieza de pendientes duplicados en `docs/CORRECTIONS_STATUS.md`. Verificado `koral_bench` y las 29 suites bajo ASan+UBSan+LSan `-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror`.
- [x] Penryn + selección de dispositivo (correcciones/fase-8-penryn-opcionales): `-march=core2 -mssse3 -mtune=generic` extendido a `koral_third_party`, `koral_linux`, `koral_tests` y `koral_bench` bajo `KORAL_ARCH_PENRYN_SAFE`; añadidos `AudioOutputDevice::list_playback_devices()`, `device_index` opcional, `--list-devices` y `--device <idx>` en `koral_linux`, y guía MX-23.6/E5800 en `BUILD.md`.
- [x] Opcional `libopusfile` (correcciones/fase-8-penryn-opcionales): `KORAL_ENABLE_OPUS` (`OFF` por defecto) y `OpusfileDecoder` en `audio_decoder.cpp` (no verificable en este entorno: `pkg-config`/`libopusfile-dev` ausentes).
- [x] Opcional Android `KoralMediaService.kt` (correcciones/fase-8-penryn-opcionales): eliminado `DemoQueueTrack`, reemplazado por `LocalQueueTrack` desde `filesDir/music` / `getExternalFilesDir("music")` y cableado a `NativeBridge.nativePlayFile`/`nativePausePlayback`/`nativeResumePlayback`/`nativeStopPlayback`/`nativeSeekFrame` (compilación Kotlin/Gradle no verificable en este entorno).
