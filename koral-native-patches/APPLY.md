# Cómo aplicar los 30 commits nativos en `~/dev/koral-native`

Base exacta: rama `correcciones/baseline-nativo` (commit `7648219`).

1. Pulsa **Push changes to GitHub** en AI Studio para subir esta carpeta temporal a `main`.
2. En tu PC, copia `koral-native-patches/` desde `main` a un directorio temporal (por ejemplo `/tmp/koral-native-patches`) y aplica sobre `~/dev/koral-native`:

```bash
cd ~/dev/koral-native
git fetch origin
git checkout correcciones/baseline-nativo
git checkout -b correcciones/todas
git am /tmp/koral-native-patches/patches/*.patch
bash /tmp/koral-native-patches/fetch_third_party.sh third_party
git add third_party/
git commit -m "third_party: vendor dr_wav, dr_flac, dr_mp3, stb_vorbis and miniaudio"
git push -u origin correcciones/todas
```

3. (Opcional) Si quieres borrar esta carpeta temporal de `main` después de descargarla, solo elimina `koral-native-patches/` en `main`.
4. Para verificar en Linux con CMake:

```bash
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release \
  -DKORAL_ARCH_PENRYN_SAFE=ON -DKORAL_LOW_SPEC_BUILD=ON
cmake --build build-linux -j"$(nproc)"
ctest --test-dir build-linux --output-on-failure
```

Nota: `third_party/` no se incluyó en los parches de texto para mantener el tamaño ligero (~250 KB); `fetch_third_party.sh` descarga las 5 bibliotecas oficiales (dominio público / MIT-0) y comprueba sus SHA-256.
