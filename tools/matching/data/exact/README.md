# Strict Steam byte comparison

Built from `7ef133c20f6e13d11c83407bd8d32a9c643dde0c` with VC71.

The comparison DLL requests Steam function order and binds verified external data to Steam addresses. It is for measurement only. No reference code is linked into it.

Each match covers every byte in the recorded range. Address differences count. Multiple locations count once only when every copy matches the full range. Historical library matches are excluded.

[Function inventory](functions.csv)

| Region | Exact | Different | Unknown | Exact bytes / total |
|---|---:|---:|---:|---:|
| crt | 0 | 1 | 873 | 0 / 83122 |
| demonware | 217 | 899 | 263 | 6350 / 228470 |
| dxerr | 0 | 0 | 14 | 0 / 76890 |
| game | 547 | 3975 | 387 | 23507 / 1132862 |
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
| `0x500B30` | 299 | different | 32 differing bytes, first +0x45, VC71 entry `515556578b7c241481c748020000bd04` |
| `0x518420` | 141 | matched | identical |
| `0x500C60` | 561 | different | 4 differing bytes, first +0x229, VC71 entry `8b8e480200008b90b4020000f30f1041` |
| `0x518360` | 190 | different | 8 differing bytes, first +0x1F, VC71 entry `568b7424088b860403000085c00f86a9` |
| `0x502C90` | 392 | different | 131 differing bytes, first +0xB, VC71 entry `53558b6c241056578bdde831d6ffff8b` |
| `0x520960` | 38 | different | 8 differing bytes, first +0xD, VC71 entry `8b44240485c07d0a33c0d90485c02d8d` |
| `0x55A930` | 4 | matched | identical |
| `0x46C450` | 21 | different | 4 differing bytes, first +0x10, VC71 entry `8b4424088b4c24045051b960947f00e8` |
| `0x4A2FA0` | 692 | different | 46 differing bytes, first +0x6, VC71 entry `5355576a01e8c612fbff6a028be8e8bd` |
| `0x4A3260` | 176 | different | 22 differing bytes, first +0x20, VC71 entry `83ec088b88b4020000538a98360d0000` |
| `0x4A3310` | 1600 | unknown | only 1472 bytes to next boundary, common prefix 3/1472, VC71 entry `f30f1086c4010000f30f100d00c04a2a` |
| `0x4A3950` | 779 | unknown | only 768 bytes to next boundary, common prefix 2/768, VC71 entry `83ec2c578b7c2434668b474e663d00c0` |
| `0x4A47F0` | 58 | different | 9 differing bytes, first +0x12, VC71 entry `8b44240885c07c3183f8017e0c83f802` |
| `0x503380` | 104 | different | 98 differing bytes, first +0x1, VC71 entry `53568b74241057668b7c24100fbfc799` |
| `0x5033F0` | 198 | different | 18 differing bytes, first +0x20, VC71 entry `51d986bc0d00008b866c020000d88ec4` |
| `0x487790` | 114 | different | 12 differing bytes, first +0x34, VC71 entry `83ec0cf30f10442410f30f5c442418f3` |
| `0x4A63C0` | 511 | unknown | only 464 bytes to next boundary, common prefix 8/464, VC71 entry `558bec83e4f081ecc00000008d461050` |
| `0x4A65C0` | 632 | unknown | only 592 bytes to next boundary, common prefix 2/592, VC71 entry `83ec3453568bf0578d5e1053e8dfe3b6` |
| `0x5034C0` | 166 | different | 26 differing bytes, first +0x5, VC71 entry `83ec1056e8d7236705d95c2404d90534` |
| `0x44C8D0` | 57 | matched | identical |
| `0x44C940` | 54 | matched | identical |
| `0x44DC50` | 32 | different | 1 differing bytes, first +0x6, VC71 entry `8b44240450e8a6ecffff83c40485c074` |
| `0x4503D0` | 191 | matched | identical |
| `0x450490` | 195 | matched | identical |
| `0x456820` | 71 | different | 34 differing bytes, first +0x9, VC71 entry `56578b7c240c8bf18bc733d28d642400` |
| `0x451140` | 55 | different | 4 differing bytes, first +0x1E, VC71 entry `8b44240483f80e7d2d8b4c2408890c85` |
| `0x451350` | 112 | different | 108 differing bytes, first +0x1, VC71 entry `56e81a3a040084c08b7424087512e88d` |
| `0x424940` | 95 | different | 34 differing bytes, first +0x1, VC71 entry `a0b047cb3624033c027553687f010000` |
| `0x5036C0` | 84 | different | 8 differing bytes, first +0x8, VC71 entry `568bf08b466850e8d421520a8b565c8b` |
| `0x503720` | 84 | different | 8 differing bytes, first +0x8, VC71 entry `568bf08b466850e87421520a8b565c8b` |
| `0x503BF0` | 478 | different | 417 differing bytes, first +0xC, VC71 entry `83ec285355576a00568bf8e8901c5011` |
| `0x503A20` | 463 | different | 180 differing bytes, first +0x19, VC71 entry `51568bf1578bf88b460883e0bf0d0001` |
| `0x4664B0` | 300 | unknown | only 288 bytes to next boundary, common prefix 19/288, VC71 entry `53668bd8a128927f008b88f800000085` |
| `0x4665E0` | 186 | unknown | only 176 bytes to next boundary, common prefix 0/176, VC71 entry `8b1528927f00535556668bd857b8100c` |
| `0x466DD0` | 126 | unknown | only 96 bytes to next boundary, common prefix 0/96, VC71 entry `a1b8927f0085c0744fa124927f0085c0` |
| `0x467A50` | 100 | unknown | only 80 bytes to next boundary, common prefix 0/80, VC71 entry `a1b8927f0085c07538e852e1020084c0` |
| `0x42E490` | 82 | unknown | only 48 bytes to next boundary, common prefix 0/48, VC71 entry `8b48288b098d5114568d711889088950` |
| `0x42E4F0` | 849 | different | 825 differing bytes, first +0x0, VC71 entry `8b4424048b480c83ec28568b3530b295` |
| `0x42E850` | 97 | unknown | only 80 bytes to next boundary, common prefix 0/80, VC71 entry `8b48288b11568b3534b295008d0c1657` |
| `0x42E8C0` | 253 | unknown | only 240 bytes to next boundary, common prefix 1/240, VC71 entry `518b0fa12cb295003b41087207b80100` |
| `0x42E9C0` | 254 | unknown | only 224 bytes to next boundary, common prefix 0/224, VC71 entry `8b5424048b422083ec085633f63bc60f` |
| `0x42EAC0` | 108 | unknown | only 96 bytes to next boundary, common prefix 0/96, VC71 entry `51a1f4898a008b4c240855894424048b` |
| `0x42FE20` | 617 | unknown | only 592 bytes to next boundary, common prefix 0/592, VC71 entry `55568bf16bf62c81c6886d9500578bf8` |
| `0x430090` | 144 | unknown | only 112 bytes to next boundary, common prefix 0/112, VC71 entry `8b41188b008941048b50048d54020c89` |
| `0x430120` | 209 | unknown | only 160 bytes to next boundary, common prefix 0/160, VC71 entry `8b46048b480885c97506b801000000c3` |
| `0x423400` | 158 | different | 65 differing bytes, first +0x28, VC71 entry `8b15a05a9500558b6c240833c085d256` |
| `0x423F90` | 240 | unknown | only 208 bytes to next boundary, common prefix 8/208, VC71 entry `81fe000000800f84b6000000a1ac5a95` |
| `0x424080` | 8 | matched | identical |
| `0x424430` | 182 | unknown | only 176 bytes to next boundary, common prefix 0/176, VC71 entry `538b5c240c33c03bf8558b6c240c750b` |
| `0x4244F0` | 135 | unknown | only 112 bytes to next boundary, common prefix 3/112, VC71 entry `568bf08b460885c074116aff50ff1514` |
| `0x424580` | 122 | unknown | only 96 bytes to next boundary, common prefix 3/96, VC71 entry `578bf88b470885c0740d6aff50ff1514` |
| `0x42A0A0` | 527 | different | 437 differing bytes, first +0x7, VC71 entry `a118b2950081ec8800000085c00f84f5` |
| `0x438D10` | 8 | matched | identical |
| `0x4B0780` | 5 | matched | identical |
| `0x535BA0` | 21 | matched | multiple locations — `?FUN_535ba0@bdNATTypeDiscoveryPacket@@QAEPAU1@I@Z` at `10136560` (identical), `??0C_535ba0@@QAE@H@Z` at `10137380` (identical) |
| `0x535E50` | 12 | matched | multiple locations — `?FUN_535e50@bdIPDiscoveryPacket@@QAEPAU1@XZ` at `10136580` (identical), `??0bdChunkHeader_535e60@@QAE@XZ` at `10137370` (identical) |
| `0x565B80` | 16 | matched | multiple locations — `??0Z_565b80@@QAE@XZ` at `10133500` (identical), `?FUN_565b80@bdStopwatch_565af0@@QAEPAU1@XZ` at `10136AB0` (identical) |
| `0x566230` | 11 | matched | multiple locations — `??0bdSequenceNumber@@QAE@H@Z` at `10136B30` (identical), `?FUN_566230@bdSequenceNumber@@QAEPAV1@H@Z` at `10136B50` (identical) |
| `0x43D4C0` | 12 | matched | identical |
| `0x43DBA0` | 686 | unknown | only 672 bytes to next boundary, common prefix 0/672, VC71 entry `568b74240c8b04b59401780083e8000f` |
| `0x515EC0` | 28 | matched | identical |
| `0x515EE0` | 16 | matched | identical |
| `0x456E40` | 463 | different | 64 differing bytes, first +0x0, VC71 entry `5153558b6c2410568b742418578d7d10` |
| `0x457010` | 512 | different | 175 differing bytes, first +0x2E, VC71 entry `510f57c953558b6c2410565789442410` |
| `0x457600` | 367 | unknown | only 352 bytes to next boundary, common prefix 2/352, VC71 entry `518b0d18e47d005355565733ff85c976` |
