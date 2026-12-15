# Guía de Contribución — Koral Audio

¡Gracias por contribuir a Koral Audio! Este proyecto mantiene un enfoque estricto de software **100% offline**, respetuoso con los recursos de hardware antiguo (Pentium Penryn sin AVX, ARMv7, dispositivos Android con ≤2 GB de RAM) y con paridad visual entre Linux y Android.

## Principios Técnicos

1. **Cero telemetría ni red en el núcleo**: Ningún cambio puede introducir llamadas de red, analítica externa o permisos `INTERNET` en Android.
2. **Paridad de CPU y memoria**: Toda ruta en tiempo real en `engine_c/` debe evitar asignaciones dinámicas (`malloc`/`calloc`), bloques FFT en vivo o instrucciones AVX obligatorias cuando `KORAL_ARCH_PENRYN_SAFE=ON` está activo.
3. **Paridad visual Linux / Android**: Las identidades visuales, emblemas vectoriales y tarjetas Wrapped deben producir la misma geometría en Linux SDL3, Android Jetpack Compose y Web `.kskin`.
4. **Cobertura de pruebas**:
   - Código C17/C++17/C++20: añade un caso de prueba en `native/tests/test_suite.cpp` y verifica con `ctest` (idealmente bajo `-fsanitize=address,undefined`).
   - Lógica TypeScript: añade pruebas puras en `src/utils/*.test.ts` ejecutables con `npx tsx --test src/utils/*.test.ts`.

## Flujo de Pull Request

1. Haz fork y crea una rama descriptiva (`feat/equ-preset-custom` o `fix/cue-pregap-trim`).
2. Ejecuta las suites nativas y de TypeScript antes de abrir tu PR:
   ```bash
   cmake -S native -B build-ci -DKORAL_BUILD_TESTS=ON
   cmake --build build-ci -j"$(nproc)" && ctest --test-dir build-ci --output-on-failure
   npx tsx --test src/utils/*.test.ts
   ```
3. Asegúrate de mantener las cabeceras de licencia compatibles con **GPL-3.0-or-later**.
