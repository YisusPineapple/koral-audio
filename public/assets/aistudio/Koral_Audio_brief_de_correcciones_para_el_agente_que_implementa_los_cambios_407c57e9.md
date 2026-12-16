# Koral Audio: brief de correcciones para el agente que implementa los cambios

Base: repositorio YisusPineapple/koral-audio, versión 1.0.0. Revisión del 15 de diciembre de 2026. Hallazgos verificados en el código, salvo los marcados «por verificar».

## 1. Cómo usar este brief

Trabaja en el orden P0 a P6, con un commit por tarea y su prueba. Este brief sustituye a los análisis previos: si algo contradice el código, manda el código. Antes de tocar un archivo, confirma que el hallazgo sigue vigente; si no coincide, documenta la discrepancia y no fuerces el cambio. No marques nada como hecho sin ejecutar su criterio de aceptación. Al final entrega un informe con una fila por tarea: estado, evidencia (comando y salida) y pendientes. No añadas funciones que no estén en este brief.

## 2. Estado real

Funciona: la biblioteca de DSP en C17 (phazor\_ng, con EQ de 10 y 31 bandas, ReplayGain, curvas de transición, BS2B y limitador); el núcleo C++ de biblioteca, con parsers de CUE, LRC, M3U y XSPF, colas, listas inteligentes y analítica; la CLI de Linux para escanear y diagnosticar; la app Android con interfaz mínima y un servicio MediaSession.

No existe: decodificación de audio; salida a dispositivo (PipeWire, ALSA, Oboe y AAudio son valores de enumeración sin código); reproducción real en Linux ni en Android (Android reproduce una cola demo de tres pistas); MPRIS2; SDL3 y FFmpeg (macros de CMake que ningún fuente usa); el estudio web y las pruebas TypeScript que cita la documentación.

Pruebas: hay 20 suites nativas que pasan con asserts activos. En Release, la configuración de la CI, los assert desaparecen y la suite pasa aunque falle; lo comprobé con un assert(false) deliberado.

## 3. Restricciones

- Mantener las banderas Penryn de CMake (-march=core2 -mssse3 -mtune=generic) cuando KORAL\_ARCH\_PENRYN\_SAFE esté activo.
- Android: sin INTERNET ni permisos sin uso real.
- Licencia GPL-3.0-or-later. Dependencias nuevas compatibles: miniaudio y dr\_libs (public domain / MIT-0), stb\_vorbis (public domain / MIT), libopus (BSD). FFmpeg solo con la decisión del §8.
- Ningún malloc, mutex ni I/O en el render ni en el callback de audio. Ninguna dependencia de red en tiempo de ejecución.
- No borrar ni debilitar pruebas. Cambios acotados, sin reescrituras masivas.

## 4. Hallazgos verificados

### Audio y DSP

- El true peak de 4× no hace nada. En loudness\_analyzer.cpp, la interpolación lineal en 0,25, 0,5 y 0,75 es una combinación convexa de dos muestras, así que nunca supera a ninguna: el resultado es igual al sample peak. El assert(true\_peak >= sample\_peak) pasa por igualdad. \[P3.1\]
- El loudness no aplica K-weighting ni gating de BS.1770: calcula potencia cruda con offset de −0,691. No es conforme a EBU R128. \[P3.2\]
- Correcto: el EQ peaking (+6,00 dB medidos en 1 kHz) y la ReplayGain (−6,00 dB). Sin probar: shelf, pasa-altos, pasa-bajos y BS2B. \[P3.4\]
- Curvas en t = 0,5 (ganancias out/in): EQUAL\_POWER 0,707/0,707; EXPONENTIAL 0,25/0,25, con un hueco de unos −9 dB si el material es distinto; LOGARITHMIC 0,75/0,75, con +3,5 dB si el material es igual. \[P3.3\]
- phazor\_render\_frames no asigna memoria: usa búferes en la pila. Correcto.
- engine\_c/ no tiene ningún atomic. ThreadSanitizer reporta carreras de datos entre productor y consumidor en el anillo (ring\_pop, phazor\_engine.c línea 132). phazor\_play, phazor\_pause y phazor\_stop modifican ctx->state sin sincronización. «Lock-free» es falso. \[P1.1\]
- nativeRenderAudio (JNI) toma rt.mu. Si se usa como pull de audio, serializa el audio con cada llamada de la UI. \[P1.2\]

### Biblioteca y persistencia

- Cada escaneo duplica la biblioteca: scan\_offline\_folder no compara rutas. Dos pasadas sobre la misma carpeta dejan 6 pistas en vez de 3. \[P1.3\]
- IDs repetidos: PlaylistCueManager asigna track.id = next\_track\_id\_++ con un contador que empieza en 1 en cada ejecución, y LibraryStore::add\_track conserva cualquier ID distinto de cero sin comprobar colisiones. Observado: IDs 1 y 2 repetidos. Los datos por pista (offsets de letra, resultados de silencio) se indexan por ID, así que pueden acabar en otra canción. \[P1.3\]
- Un álbum con CUE se indexa dos veces: como archivo completo y como sus pistas. \[P1.3\]
- Carga O(N·M): load\_atomic llama a apply\_silence\_scan, apply\_replaygain o set\_track\_lyric\_offset por cada registro SIL, RG o LYR, y cada una llama a find\_track, que recorre tracks\_ de forma lineal. \[P1.4\]
- load\_atomic deja de leer al llegar a kMaxStateLines (500 000 líneas), sin ningún error. \[P1.5\]
- save\_atomic solo se llama al final del escaneo en Linux y en nativeShutdown, desde onDestroy en Android. No hay autoguardado. \[P2.2\]
- Las playlists CUE (PlaylistCueManager) no se serializan. \[P2.3\]
- save\_atomic no llama a fsync, aunque el comentario lo diga. \[P2.4\]
- core\_cpp/schema.sql es un esquema SQLite de 11 tablas y 7 índices. Ningún archivo lo carga y CMake no enlaza sqlite3. \[P2.5\]
- .kskin es texto plano clave=valor, sin ZIP ni DEFLATE. is\_safe\_archive\_entry\_path no lo usa ningún código de producción. \[P5.2\]
- Los lectores de etiquetas FLAC y Vorbis solo se usan en las pruebas: el escaneo toma título y álbum del nombre del archivo. \[P1, P6\]
- Smart playlists: to\_lower y ci\_contains crean cadenas temporales por pista y por regla. \[P6\]

### Android

- El servicio de medios usa OfflineQueuePlayer con tres pistas fijas (DemoQueueTrack). positionMs solo cambia con seek; no hay ningún reloj de reproducción. \[P0.4\]
- handleSeek, con shuffle activo, reproduce la pista (actual + 2) módulo tamaño en lugar de la pedida. \[P0.4\]
- El JNI no expone abrir, reproducir, pausar, hacer seek, enviar PCM ni escanear. \[P0.4\]
- El EQ de la UI ajusta solo la banda 0 de 31. \[P0.4, P6\]
- nativeInit, llamado desde onCreate en el hilo principal, carga library.state completo. Riesgo de tirones o ANR con bibliotecas grandes (no medido). \[P2.1\]
- READ\_MEDIA\_AUDIO se solicita, pero ningún código usa MediaStore. \[P4.11\]
- El build de release se firma con la clave de debug. \[P4.1\]
- No existen gradlew ni gradle-wrapper.jar, aunque BUILD.md indica ./gradlew assembleRelease. \[P4.2\]
- Por verificar: ndk.abiFilters y splits.abi activos a la vez pueden fallar en AGP. \[P4.3\]
- Por verificar: reconfigurar búferes mientras se renderiza puede provocar una carrera. \[P1.1\]

### Linux, CI y empaquetado

- koral\_linux es una herramienta de diagnóstico: escanea, imprime y devuelve 0. No hay bucle de eventos ni salida de audio. \[P0.3\]
- El smoke test de la CI solo comprueba que el programa imprime texto. \[P3.5\]
- El artefacto flatpak-bundle contiene solo la manifest y los metadatos; no se construye ningún bundle. appstreamcli se ejecuta con || true. \[P4.5\]
- AppImage: appimagetool se descarga de la release continua, sin versión fija ni SHA-256. \[P4.6\]
- Son 4 objetivos de compilación en 3 arquitecturas, no 5. \[P5.2\]
- PKGBUILD: url apunta a github.com/koral-audio/koral, que no es este repositorio; source=() está vacío y depends incluye pipewire, sdl3 y ffmpeg, que no se usan. \[P4.7\]
- CPACK\_PACKAGE\_CONTACT vale maintainers@koral-audio.local. \[P4.9\]
- KORAL\_HAS\_SDL3, KORAL\_HAS\_PIPEWIRE y KORAL\_HAS\_FFMPEG se definen en CMake y ningún fuente las usa. \[P4.10\]
- Por verificar: los .deb cruzados de aarch64 pueden salir etiquetados con la arquitectura del host. \[P4.4\]
- resolve\_xdg\_paths usa argv0; si el programa se lanza desde el PATH, la ruta portable queda relativa. \[P6\]
- Correcto: las notificaciones usan fork y execv, sin shell. El hilo del silence scanner se crea en el constructor y se une en stop(), que llama el destructor.

## 5. Afirmaciones que no deben reutilizarse

«Lock-free»; «True Peak 4× EBU R128» y «LUFS conformes»; «índices SQLite O(1)»; «.kskin comprimido PKZIP/DEFLATE»; «fsync» en la escritura atómica; «pausas del GC de ART por código C++» (el heap de C++ es nativo); «rutas críticas en C++ con picos de latencia» (el núcleo C++ no está en el audio); «ANR por contención de mutex» (especulativo: las llamadas JNI son cortas y el escaneo de silencio va fuera del lock); «SmartPlaylistEngine crea vectores por regla» (reutiliza pool); «probe\_magic\_header hace muchas copias» (recibe std::span y usa string\_view); «el escaneo parsea XSPF y LRC» (solo lee .cue); «miniaudio decodifica AC-4, DSD, TrueHD y Opus multicanal»; «5 arquitecturas Linux»; «control MPRIS2»; «LDAC/aptX»; «compensación de latencia Bluetooth»; «Wrapped PNG 1080 px»; «pruebas TypeScript», «estudio web React/Vite/Express», rutas native/ y npx tsx; «302 KB» y «173,68×» (no reproducidos; en una VM de un núcleo medí 133,67×, solo para el DSP); «AC-4 decodificado vía FFmpeg» (no hay decodificador: marcarlo como planificado).

## 6. Plan por fases

### P0. Reproducir audio

P0.1 Fase 1 (propuesta): decodificar WAV, FLAC y MP3 con los decodificadores integrados de miniaudio; Vorbis con stb\_vorbis; Opus con libopus como backend externo. Salida con miniaudio (ma\_device) en Linux y Android. FFmpeg queda como fase 2, si se aprueba. Registrar la decisión en docs/decisions/0001-audio-stack.md.

P0.2 Pipeline: hilo decodificador → anillo SPSC (primario de phazor) → callback del dispositivo, que llama a phazor\_render\_frames. Las órdenes (reproducir, pausar, seek, volumen) llegan por atomics o por una cola SPSC. El callback no bloquea ni asigna.

P0.3 Linux: `koral_linux play <archivo>` con pausa (espacio), seek (flechas) y salir (q). Se conserva el modo diagnóstico.

P0.4 Android: exponer por JNI abrir, reproducir, pausar, seek, posición, duración y estado. KoralMediaService toma el estado del motor nativo. Se elimina DemoQueueTrack y se corrige handleSeek. La posición sale de los frames renderizados, no de un contador.

P0.5 Publicar solo lo decodificable. AC-4, DSD, TrueHD y Opus multicanal pasan a «no soportados» en README, BUILD.md y codec\_registry.

Aceptación: (a) prueba headless que reproduce WAV, FLAC y MP3 hacia un dispositivo nulo o un fichero: RMS de salida mayor que −60 dBFS y duración con ±10 ms de error; se ejecuta en CI. (b) Android, prueba manual en dispositivo: abrir una pista, pausar, hacer seek y ver la posición real en la notificación.

### P1. Concurrencia e integridad

P1.1 Anillo SPSC con C11 atomics: read\_pos y write\_pos como \_Atomic size\_t, con load acquire y store release; ctx->state atómico. Documentar el modelo de hilos en phazor\_ng.h. Reconfigurar búferes solo con el motor parado o mediante una orden que ejecute el hilo de render.

Aceptación: el arnés de ThreadSanitizer (productor con bloques de 512 frames, consumidor renderizando, 2 segundos) reporta 0 carreras; ASan y UBSan limpios; un job de CI con -fsanitize=thread.

P1.2 nativeRenderAudio deja de tomar rt.mu. La UI lee un snapshot del estado (seqlock o doble búfer) y envía órdenes por una cola.

Aceptación: ningún lock\_guard en el camino de audio (grep); las órdenes de la UI responden en menos de 1 ms, medido en dispositivo.

P1.3 Un único generador de IDs en LibraryStore; PlaylistCueManager le pide los IDs. Dedup por ruta al escanear. Un archivo referenciado por un .cue no se indexa como pista independiente. Las pistas CUE conservan su orden e índice.

Aceptación: dos escaneos dan el mismo recuento; los IDs son únicos; un álbum con CUE aparece una sola vez, como sus pistas.

P1.4 std::unordered\_map\<uint64\_t, size\_t> de ID a posición en tracks\_, mantenido en add y remove y reconstruido al cargar. Sustituir find\_track lineal en apply\_silence\_scan, apply\_replaygain, set\_track\_lyric\_offset y la JNI.

Aceptación: 50 000 pistas sintéticas con SIL, RG y LYR cargan en tiempo lineal con N.

P1.5 Si se alcanza kMaxStateLines, la carga falla con un error explícito y el estado no se sobrescribe (se conserva .bak).

### P2. Persistencia y ciclo de vida

P2.1 Cargar library.state en un hilo de fondo. En Android, nativeInit sale de onCreate y la UI muestra un estado de carga.

P2.2 Autoguardado diferido tras cada cambio (por ejemplo, 5 s sin cambios), y también en onPause y onStop.

P2.3 Guardar las playlists CUE en una sección versionada de library.state, con migración desde la versión actual.

P2.4 fsync del temporal antes del rename y del directorio después (POSIX); en Android, lo mismo vía JNI. Si no se implementa, se corrige el comentario.

P2.5 Mover schema.sql a docs/future/ con un aviso, o eliminarlo, hasta que SQLite se implemente. Si se adopta, medir el tamaño del binario y no prometer O(1).

### P3. Audio y DSP

P3.1 True peak: sobremuestreo 4× con FIR polifásico (BS.1770-4, anexo 2), o renombrar la métrica a «sample peak» y quitar «True Peak 4×». Caso de prueba: senoide de fs/4 con fase π/4, que da muestras de ±0,707 y pico real 1,0. Con sobremuestreo debe dar cerca de 1,0.

P3.2 Loudness: implementar K-weighting (prefiltro y RLB), gating absoluto a −70 LUFS y relativo a −10 LU; o renombrar el valor a «RMS estimado» y retirar las referencias a EBU R128. Validar contra libebur128 o `ffmpeg -filter:a ebur128` con tolerancia de ±0,1 LU.

P3.3 EQUAL\_POWER por defecto. Documentar EXPONENTIAL, LOGARITHMIC y Asymmetric según §4, y añadir tests de potencia en el punto medio.

P3.4 Tests de respuesta en frecuencia para shelf bajo y alto, pasa-altos, pasa-bajos y BS2B, con tolerancia de ±0,1 dB en la frecuencia central.

P3.5 Añadir #undef NDEBUG al inicio de tests/test\_suite.cpp, o un macro CHECK que siempre evalúe. Los assert con efectos (push, render, save) pasan a llamadas explícitas. Aceptación: un CHECK(false) añadido en una copia de la suite hace fallar el binario de Release.

### P4. Build, CI y empaquetado

P4.1 Firma de release con un keystore guardado en los secretos de CI. Prohibir signingConfig debug en release.

P4.2 Añadir gradlew y gradle-wrapper.jar, o corregir BUILD.md.

P4.3 Por verificar: abiFilters con splits.abi. El job de split APKs debe pasar, o se elimina uno de los dos.

P4.4 Por verificar: CPACK\_DEBIAN\_PACKAGE\_ARCHITECTURE por objetivo, comprobado con dpkg-deb -I sobre los .deb cruzados.

P4.5 Flatpak: renombrar el artefacto a manifest-check, o construir el bundle con flatpak-builder. Quitar || true de appstreamcli o justificarlo.

P4.6 AppImage: fijar la versión de appimagetool y verificar su SHA-256 antes de ejecutarla.

P4.7 PKGBUILD: url real, source si se publica, y quitar sdl3, ffmpeg y pipewire mientras no se usen.

P4.8 permissions: contents: read en cada workflow.

P4.9 CPACK\_PACKAGE\_CONTACT con un contacto real.

P4.10 Eliminar KORAL\_HAS\_SDL3, KORAL\_HAS\_PIPEWIRE y KORAL\_HAS\_FFMPEG junto con las opciones de CMake que no hacen nada, o implementarlas.

P4.11 Quitar READ\_MEDIA\_AUDIO, o usar MediaStore y pedir el permiso solo entonces.

### P5. Documentación honesta

P5.1 README: sección «Estado actual» al inicio, con lo que funciona (y cómo se verificó) y lo que no.

P5.2 Retirar o marcar como planificado lo listado en §5. Corregir «5 arquitecturas» a 4 objetivos en 3 arquitecturas.

P5.3 BUILD.md y CONTRIBUTING.md: rutas reales (la raíz del repositorio, no native/), sin npx tsx ni src/utils/\*.test.ts.

P5.4 THIRD\_PARTY\_NOTICES: quitar React, Vite, Express y Tailwind si no están en el repositorio.

P5.5 CHANGELOG: añadir una sección «Correcciones» sin reescribir la historia.

### P6. Errores menores

- resolve\_xdg\_paths: usar /proc/self/exe en lugar de argv0.
- detect\_linux\_desktop\_env: dejarla como información, quitar sdl\_videodriver y añadir tests para Sway y Hyprland.
- Smart playlists: precalcular en minúsculas los campos al cargar, y evitar cadenas temporales en ci\_contains.
- Parsers de CUE, LRC y XSPF: string\_view y reserve donde aporten. Impacto bajo; hacerlo después de P1.
- Android: sample rate desde AudioManager (PROPERTY\_OUTPUT\_SAMPLE\_RATE) en lugar de 48000 fijo; sustituir catch (\_: Exception) {} por un registro del error; el EQ de la UI debe controlar las 31 bandas o avisar de que solo controla la primera; los parámetros de nativeSetReplayGain pasan a un objeto con nombres.
- Widget: mostrar el estado real en lugar de texto fijo.

## 7. Criterios globales de aceptación

- La CI pasa en Release con asserts desactivados, en Debug con -UNDEBUG, con ThreadSanitizer, con ASan y UBSan, con la mutación de P3.5 y con la prueba headless de P0.
- Escanear de nuevo no cambia la biblioteca; los IDs son únicos; el estado se guarda y se recarga sin pérdidas, incluidas las playlists CUE.
- El caso de prueba de P3.1 da el pico esperado, y el loudness coincide con la referencia dentro de la tolerancia de P3.2.
- Un grep de las frases de §5 solo encuentra líneas marcadas como planificadas o eliminadas.

## 8. Decisiones del propietario (no implementar sin confirmación)

1. Decodificación: dr\_\*, stb\_vorbis y libopus (recomendado en fase 1), o FFmpeg completo (más formatos, pero más superficie de ataque y más tamaño).
2. Salida: miniaudio en ambas plataformas (recomendado), u Oboe/AAudio nativo en Android.
3. SQLite: recomendado no por ahora.
4. Presentación: mientras no reproduzca audio, describir el producto como biblioteca de audio y motor de DSP.
5. Cifras de rendimiento: publicar solo las reproducibles, con su entorno documentado.

## 9. Lo que el agente no debe hacer

Añadir Bluetooth, Wrapped, recomendaciones, MPRIS nuevo o el estudio web. Incluir FFmpeg sin la decisión del §8. Cambiar la licencia o quitar avisos de copyright. Borrar o desactivar pruebas para pasar la CI. Silenciar warnings sin justificarlo en el commit. Usar sleep o polling en el callback de audio. Declarar «verificado» algo que no se ha ejecutado.

## 10. Entregables

Un PR por fase, con la prueba de su criterio, el comando para reproducirla y su salida. Al final, un informe con una fila por tarea (P0.1 a P6): estado, evidencia y pendientes.

## Apéndice: comandos y referencias

- Debug: cmake -S . -B build -DCMAKE\_BUILD\_TYPE=Debug -DKORAL\_BUILD\_TESTS=ON; luego cmake --build build y ./build/koral\_tests.
- Release como la CI: igual con -DCMAKE\_BUILD\_TYPE=Release. Con asserts desactivados la suite no comprueba nada; validar siempre con Debug.
- Referencias medidas (g++ 13, VM de un núcleo): EQ10 con +6 dB en 1 kHz da +6,00 dB, y +0,02 a +0,03 dB en 100 Hz y 10 kHz. EQ31 con +6 dB en 1 kHz da +6,00 dB, y +0,15 dB en 500 Hz y 2 kHz. RG de −6 dB da −6,00 dB. Sin EQ: 0,00 dB. Transición en t = 0,5 (out/in): EQUAL\_POWER 0,707/0,707; LINEAR 0,50/0,50; EXPONENTIAL 0,25/0,25; LOGARITHMIC 0,75/0,75; Asymmetric 0,25/0,75.
- Benchmark low-spec (Release, VM de un núcleo): 133,67× de tiempo real para 60 s estéreo con RG, EQ de 10 bandas, BS2B y limitador; 19 ms para una consulta de lista inteligente sobre 10 000 pistas.
