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
