# Esquemas y propuestas futuras

## `schema.sql` (SQLite — NO implementado)

Por decisión del propietario (§8.3), **SQLite no se adopta en esta fase**.
Ningún código fuente en C/C++ ni script de CMake carga ni enlaza `schema.sql` ni `sqlite3`.
La persistencia actual sigue siendo el archivo de estado plano `library.state` gestionado por `LibraryStore` (`core_cpp/src/library_store.cpp`).

Si en el futuro se decide adoptar SQLite, deberá medirse el impacto en tamaño de binario y evitar prometer complejidad O(1) para índices B-tree (son O(log N)).
