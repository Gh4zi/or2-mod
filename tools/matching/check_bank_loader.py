"""Check the PC bank loader's control flow without executing the reference PE."""
import argparse
import struct
from pathlib import Path

from capstone import Cs, CS_ARCH_X86, CS_MODE_32


def verify(image):
    def require(ok, message):
        if not ok:
            raise ValueError(message)

    pe = struct.unpack_from("<I", image, 60)[0]
    require(image[pe:pe + 6] == b"PE\0\0L\x01", "expected x86 PE")
    count, optional = struct.unpack_from("<H12xH", image, pe + 6)
    base = struct.unpack_from("<I", image, pe + 52)[0]
    for i in range(count):
        header = pe + 24 + optional + 40 * i
        name, _, rva, size, raw = struct.unpack_from("<8s4I", image, header)
        if name.rstrip(b"\0") == b".text":
            break
    else:
        raise ValueError("missing .text")
    start = base + rva
    require(start <= 0x42fe20 and start + size >= 0x430089 and
            raw + size <= len(image), "incomplete bank loader")
    text = image[raw:raw + size]
    decoder = Cs(CS_ARCH_X86, CS_MODE_32)

    # Two short jumps skip inline data. The switch table follows the return.
    instructions = {}
    for lo, hi in ((0x42fe20, 0x42fe2e), (0x42fe3c, 0x43005d),
                   (0x43006b, 0x430071)):
        end = lo
        for va, length, op, args in decoder.disasm_lite(text[lo-start:hi-start], lo):
            instructions[va] = (op, args)
            end = va + length
        require(end == hi, f"decode stopped at {end:#x}")

    for src, dst in ((0x42fe2c, 0x42fe3c), (0x43005b, 0x43006b)):
        require(instructions.get(src) == ("jmp", hex(dst)), f"gap at {src:#x}")
    require(instructions.get(0x430070) == ("ret", ""), "missing return")
    require(instructions.get(0x42fe85) == ("jmp", "dword ptr [eax*4 + 0x430074]"),
            "unexpected switch dispatch")
    cases = struct.unpack_from("<5I", text, 0x430074 - start)
    require(cases == (0x42fe8c, 0x42fecf, 0x42ffaf, 0x42ffd8, 0x430015),
            "unexpected bank state targets")
    for state, (lo, hi) in enumerate(zip(cases, cases[1:] + (0x43004c,)), 1):
        require(lo in instructions, f"state {state} starts inside an instruction")
        writes = [args for va, (op, args) in instructions.items()
                  if lo <= va < hi and op == "mov" and args.startswith("dword ptr [0x95b254],")]
        expected = state + 1 if state < 5 else 0
        require(writes == [f"dword ptr [0x95b254], {expected}"],
                f"unexpected state {state} writes {writes}")
    return len(instructions)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exe", type=Path)
    args = parser.parse_args()
    print(f"Bank loader OK ({verify(args.exe.read_bytes())} instructions, 5 states)")
