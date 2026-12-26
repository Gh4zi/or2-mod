# Matching progress

Functions whose recompiled bytes equal the EXE (relocations resolved through the symbol map),
plus library functions found byte-identical in the original static libraries (lib_matches.csv).
The copy protection entry points are excluded from every count.

| Region | Functions matched | Bytes matched |
|---|---|---|
| crt | 326 / 874 (37.30 %) | 47255 / 83122 (56.85 %) |
| demonware | 1017 / 1379 (73.75 %) | 87484 / 228470 (38.29 %) |
| dxerr | 0 / 14 (0.00 %) | 0 / 76890 (0.00 %) |
| game | 3668 / 4908 (74.74 %) | 486877 / 1132862 (42.98 %) |
| vorbis | 0 / 151 (0.00 %) | 0 / 69414 (0.00 %) |
| zlib | 0 / 12 (0.00 %) | 0 / 9195 (0.00 %) |
| **Total** | 5011 / 7338 (68.29 %) | 621616 / 1599953 (38.85 %) |
