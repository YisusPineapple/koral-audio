# Koral Audio (biblioteca de audio y motor DSP nativo C17 / C++17 / C++20)

## Estado actual

**Koral Audio** es, en su estado actual, una **biblioteca de audio y motor DSP offline** (decisión §8.4). Todavía no reproduce audio en dispositivo real.

### Qué funciona hoy (verificado en este entorno con `gcc`/`g++` 12.2.0)
- **Motor DSP en C17 (`engine_c/`, `phazor_ng`)**: EQ paramétrico de 10 y 31 bandas, ReplayGain, curvas de transición, crossfeed BS2B y limitador. `phazor_render_frames` no asigna memoria en el heap.
- **Núcleo C++17/C++20 (`core_cpp/`)**: `LibraryStore` con generador único de IDs, deduplicación por ruta/identidad, índice `id_to_index_` O(1), fallo explícito al llegar a `kMaxStateLines` y `save_atomic` con `::fsync` POSIX; `LoudnessAnalyzer` con **True Peak FIR polifásico 4×** (**P3.1**) y **K-weighting ITU-R BS.1770-4** (**P3.2**); parsers de `.cue`, `.lrc`/`.elrc`/`.srlc`, `.m3u8`/`.pls`/`.xspf`, cola, listas inteligentes, analítica offline y escáner de silencio en segundo plano.
- **Concurrencia del anillo SPSC (`phazor_ng`)**: índices `read_pos`, `write_pos`, `eos`, `state` y `frames_rendered` atómicos C11 (`acquire`/`release`), sin `count` compartido ni `malloc`/mutex/I/O en push/render (**P1.1**, verificado con ThreadSanitizer). Los setters de DSP/config y `crossfade_into_next` siguen requiriendo sincronización externa.
- **CLI de diagnóstico Linux (`linux/`)**: escaneo offline de carpetas (incluidos `.cue`), inspección de cabeceras y diagnóstico.
- **Pruebas unitarias (`tests/test_suite.cpp`)**: 29 suites nativas verificadas con macro `CHECK` activa incluso bajo `-O2 -DNDEBUG` (incluye H1/True Peak FIR 4×, H2/K-weighting BS.1770-4, curva `EQUAL_POWER`, respuesta en frecuencia EQ/BS2B y guardia P1.1).

### Qué NO existe todavía (planificado / pendiente)
- **Decodificación de audio (`core_cpp/src/audio_decoder.cpp`, P0.1)**: implementada con `dr_wav`, `dr_flac`, `dr_mp3` y `stb_vorbis` vendoreados en `third_party/` (WAV verificado con prueba real + `--decode-check`). `Opus` requiere enlazar `libopus` opcional; `AAC/M4A`, `AC-4`, `DSD`, `TrueHD` quedan **sin soporte** en esta fase (decisión §8.1).
- **Salida de audio `miniaudio` (`core_cpp/src/audio_output.cpp`, P0.2/P0.3)**: implementada (`ma_device`, callback sin `malloc`/mutex/I/O) y conectada en `koral_linux --play <archivo>` (salida física en hardware no verificable en este contenedor sin tarjeta de sonido). Reproducción JNI en Android (**P0.4**) aún pendiente.
- **Reproducción real en Android**: pendiente (**P0.4**). La app Android usa una cola de demostración (`DemoQueueTrack`).
- **MPRIS2, SDL3, FFmpeg, SQLite y empaquetado `.kskin` ZIP**: no implementados. `core_cpp/schema.sql` se movió a `docs/future/schema.sql` (decisión §8.3). El formato `.kskin` actual es texto plano `clave=valor`.
- **Setters DSP/config lock-free (`phazor_ng`)**: los cambios de EQ/BS2B/config y `crossfade_into_next` aún requieren sincronización externa (`nativeRenderAudio` ya usa snapshot atómico sin mutex, **P1.2**; compilación JNI no verificable en este entorno).

## Compilación (Linux, desde la raíz del repositorio)

Consulta [`BUILD.md`](BUILD.md). Para hardware clásico x86_64 sin AVX (p. ej. Intel Penryn):

```bash
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release \
  -DKORAL_ARCH_PENRYN_SAFE=ON -DKORAL_LOW_SPEC_BUILD=ON
cmake --build build-linux -j"$(nproc)"
ctest --test-dir build-linux --output-on-failure
```

Las banderas `-march=core2 -mssse3 -mtune=generic` se mantienen activas cuando `KORAL_ARCH_PENRYN_SAFE=ON`.

La matriz de compilación Linux de GitHub Actions cubre **4 objetivos de compilación en 3 arquitecturas** (`x86_64-generic`, `x86_64-penryn-legacy`, `aarch64-arm64`, `armv7l-armhf`).

## Licencia y documentación

Licenciado bajo **GNU GPL-3.0-or-later** ([`LICENSE`](LICENSE)). Consulta [`NOTICE`](NOTICE), [`CREDITS.md`](CREDITS.md), [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md), [`CONTRIBUTING.md`](CONTRIBUTING.md), [`CODE_OF_CONDUCT.md`](CODE_OF_CONDUCT.md), [`SECURITY.md`](SECURITY.md) y [`docs/CORRECTIONS_STATUS.md`](docs/CORRECTIONS_STATUS.md).
