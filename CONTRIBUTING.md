# Guía de Contribución — Koral Audio

¡Gracias por contribuir a Koral Audio! Este proyecto mantiene un enfoque **100% offline**, compatible con hardware antiguo (Penryn x86_64 sin AVX, ARMv7, dispositivos Android con poca RAM).

## Principios Técnicos

1. **Cero telemetría ni red en el núcleo**: ningún cambio debe introducir llamadas de red ni permiso `INTERNET` en Android.
2. **Seguridad en tiempo real y CPU**: las rutas de renderizado en `engine_c/` deben evitar `malloc`/`calloc`, mutex e I/O. Mantén intactas las banderas `-march=core2 -mssse3 -mtune=generic` cuando `KORAL_ARCH_PENRYN_SAFE=ON`.
3. **Licencia**: conserva la licencia **GPL-3.0-or-later** y los avisos de copyright.
4. **Pruebas reales**: añade casos de prueba en `tests/test_suite.cpp` usando el macro `CHECK(expr)` (evaluado también en Release) y no borres ni debilites pruebas existentes.

## Flujo de Pull Request

1. Haz fork y crea una rama descriptiva (`feat/...` o `fix/...`).
2. Compila y ejecuta las pruebas nativas desde la raíz del repositorio:

```bash
cmake -S . -B build-ci -DCMAKE_BUILD_TYPE=Release -DKORAL_BUILD_TESTS=ON
cmake --build build-ci -j"$(nproc)" && ctest --test-dir build-ci --output-on-failure
```

Para sanitizers:

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DKORAL_BUILD_TESTS=ON \
  -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror' \
  -DCMAKE_C_FLAGS='-fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror'
cmake --build build-asan -j"$(nproc)" && ctest --test-dir build-asan --output-on-failure
```
