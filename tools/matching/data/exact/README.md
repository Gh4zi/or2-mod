# Strict Steam byte comparison

Built from `17310fd4761f2afc72513733f47ea26692750904` with VC71.

The comparison DLL requests Steam function order and binds verified external data to Steam addresses. It is for measurement only. No reference code is linked into it.

Each match covers every byte in the recorded range. Address differences count. Multiple locations count once only when every copy matches the full range. Historical library matches are excluded.

[Function inventory](functions.csv)

| Region | Exact | Different | Unknown | Exact bytes / total |
|---|---:|---:|---:|---:|
| crt | 0 | 1 | 873 | 0 / 83122 |
| demonware | 217 | 899 | 263 | 6350 / 228470 |
| dxerr | 0 | 0 | 14 | 0 / 76890 |
| game | 547 | 3974 | 388 | 23507 / 1132862 |
| vorbis | 0 | 0 | 151 | 0 / 69414 |
| zlib | 0 | 0 | 12 | 0 / 9195 |

## Saved matching progress

Historical totals include resolved relocations and library matches. Game and Demonware lack individual historical address records. The strict results below may overlap and use a different inventory. Do not add these counts.

| Region | Functions matched | Bytes matched |
|---|---|---|
| crt | 326 / 874 (37.30 %) | 47255 / 83122 (56.85 %) |
| demonware | 1017 / 1379 (73.75 %) | 87484 / 228470 (38.29 %) |
| dxerr | 0 / 14 (0.00 %) | 0 / 76890 (0.00 %) |
| game | 3668 / 4908 (74.74 %) | 486877 / 1132862 (42.98 %) |
| vorbis | 0 / 151 (0.00 %) | 0 / 69414 (0.00 %) |
| zlib | 0 / 12 (0.00 %) | 0 / 9195 (0.00 %) |
| **Total** | 5011 / 7338 (68.29 %) | 621616 / 1599953 (38.85 %) |


## Documented PC routines

Offsets are relative to each entry point. Short, shared or conflicting ranges stay unknown.

| PC address | Bytes | Strict status | Comparison |
|---|---:|---|---|
| `0x500B30` | 299 | different | 32 differing bytes, first +0x45 |
| `0x518420` | 141 | matched | identical |
| `0x500C60` | 561 | different | 4 differing bytes, first +0x229 |
| `0x518360` | 190 | different | 8 differing bytes, first +0x1F |
| `0x502C90` | 392 | different | 130 differing bytes, first +0xB |
| `0x520960` | 38 | different | 8 differing bytes, first +0xD |
| `0x55A930` | 4 | matched | identical |
| `0x46C450` | 21 | different | 4 differing bytes, first +0x10 |
| `0x4A2FA0` | 692 | different | 46 differing bytes, first +0x6 |
| `0x4A3260` | 176 | different | 22 differing bytes, first +0x20 |
| `0x4A3310` | 1600 | unknown | only 1472 bytes to next boundary |
| `0x4A3950` | 779 | unknown | only 768 bytes to next boundary |
| `0x4A47F0` | 58 | different | 9 differing bytes, first +0x12 |
| `0x503380` | 104 | different | 98 differing bytes, first +0x1 |
| `0x5033F0` | 198 | different | 17 differing bytes, first +0x20 |
| `0x487790` | 114 | different | 12 differing bytes, first +0x34 |
| `0x4A63C0` | 511 | unknown | only 464 bytes to next boundary |
| `0x4A65C0` | 632 | unknown | only 592 bytes to next boundary |
| `0x5034C0` | 166 | different | 26 differing bytes, first +0x5 |
| `0x44C8D0` | 57 | matched | identical |
| `0x44C940` | 54 | matched | identical |
| `0x44DC50` | 32 | different | 1 differing bytes, first +0x6 |
| `0x4503D0` | 191 | matched | identical |
| `0x450490` | 195 | matched | identical |
| `0x456820` | 71 | different | 34 differing bytes, first +0x9 |
| `0x451140` | 55 | different | 4 differing bytes, first +0x1E |
| `0x451350` | 112 | different | 108 differing bytes, first +0x1 |
| `0x424940` | 95 | different | 34 differing bytes, first +0x1 |
| `0x5036C0` | 84 | different | 8 differing bytes, first +0x8 |
| `0x503720` | 84 | different | 8 differing bytes, first +0x8 |
| `0x503BF0` | 478 | different | 417 differing bytes, first +0xC |
| `0x503A20` | 463 | different | 179 differing bytes, first +0x19 |
| `0x4664B0` | 300 | unknown | only 288 bytes to next boundary |
| `0x4665E0` | 186 | unknown | only 176 bytes to next boundary |
| `0x466DD0` | 126 | unknown | only 96 bytes to next boundary |
| `0x467A50` | 100 | unknown | only 80 bytes to next boundary |
| `0x42E490` | 82 | unknown | only 48 bytes to next boundary |
| `0x42E4F0` | 849 | different | 825 differing bytes, first +0x0 |
| `0x42E850` | 97 | unknown | only 80 bytes to next boundary |
| `0x42E8C0` | 253 | unknown | only 240 bytes to next boundary |
| `0x42E9C0` | 254 | unknown | only 224 bytes to next boundary |
| `0x42EAC0` | 108 | unknown | only 96 bytes to next boundary |
| `0x42FE20` | 617 | unknown | only 592 bytes to next boundary |
| `0x430090` | 144 | unknown | only 112 bytes to next boundary |
| `0x430120` | 209 | unknown | only 160 bytes to next boundary |
| `0x423400` | 158 | different | 65 differing bytes, first +0x28 |
| `0x423F90` | 240 | unknown | only 208 bytes to next boundary |
| `0x424080` | 8 | matched | identical |
| `0x424430` | 182 | unknown | only 176 bytes to next boundary |
| `0x4244F0` | 135 | unknown | only 112 bytes to next boundary |
| `0x424580` | 122 | unknown | only 96 bytes to next boundary |
| `0x42A0A0` | 527 | different | 437 differing bytes, first +0x7 |
| `0x438D10` | 8 | matched | identical |
| `0x4B0780` | 5 | matched | identical |
| `0x535BA0` | 21 | matched | multiple locations — `?FUN_535ba0@bdNATTypeDiscoveryPacket@@QAEPAU1@I@Z` at `10136550` (identical), `??0C_535ba0@@QAE@H@Z` at `10137370` (identical) |
| `0x535E50` | 12 | matched | multiple locations — `?FUN_535e50@bdIPDiscoveryPacket@@QAEPAU1@XZ` at `10136570` (identical), `??0bdChunkHeader_535e60@@QAE@XZ` at `10137360` (identical) |
| `0x565B80` | 16 | matched | multiple locations — `??0Z_565b80@@QAE@XZ` at `101334F0` (identical), `?FUN_565b80@bdStopwatch_565af0@@QAEPAU1@XZ` at `10136AA0` (identical) |
| `0x566230` | 11 | matched | multiple locations — `??0bdSequenceNumber@@QAE@H@Z` at `10136B20` (identical), `?FUN_566230@bdSequenceNumber@@QAEPAV1@H@Z` at `10136B40` (identical) |
| `0x43D4C0` | 12 | matched | identical |
| `0x43DBA0` | 686 | unknown | only 672 bytes to next boundary |
| `0x515EC0` | 28 | matched | identical |
| `0x515EE0` | 16 | matched | identical |
| `0x456E40` | 463 | different | 64 differing bytes, first +0x0 |
| `0x457010` | 512 | unknown | only 496 bytes to next boundary |
| `0x457600` | 367 | unknown | only 352 bytes to next boundary |
