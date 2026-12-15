# Política de Seguridad — Koral Audio

## Superficie de Ataque Offline

Koral Audio procesa archivos multimedia y hojas de metadatos exclusivamente de manera local:

- **Parsers endurecidos**: Los analizadores de etiquetas FLAC VorbisComment, `.cue`, `.lrc`/`.elrc`/`.srlc`, listas `.m3u8`/`.pls`/`.xspf` y `library.state` validan longitudes enteras de 32 bits y descartan campos corruptos sin desbordamientos de búfer ni asignaciones descontroladas.
- **Protección contra path traversal**: `KoralConfig::is_safe_archive_entry_path` rechaza rutas absolutas, `..` y bytes nulos en archivos comprimidos.
- **Permisos mínimos**:
  - Android: no solicita `INTERNET`, ubicación, contactos ni acceso completo al sistema de archivos.
  - Linux: sin demonios privilegiados ni escucha en puertos de red en el binario nativo.

## Reporte de Vulnerabilidades

Si descubres un fallo de seguridad (por ejemplo, un archivo multimedia malformado que provoque bloqueo o lectura fuera de límites en `engine_c` o `core_cpp`), por favor no abras un issue público con el payload activo antes de coordinar una corrección.

Envía los detalles técnicos reproducibles a: **jesuspina0930@gmail.com**.
Responderemos confirmando la recepción y publicaremos el parche en la rama principal junto con su entrada en `CHANGELOG.md`.
