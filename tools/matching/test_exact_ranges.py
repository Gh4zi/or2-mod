import unittest
from pathlib import Path

from exact import compare, documented_ranges


class Image:
    sections = [('.text', 0x400000, 256, 0, 256)]

    def __init__(self, data):
        self.data = data

    def read(self, address, size):
        start = address - 0x400000
        return self.data[start:start + size]


class StrictRangeTests(unittest.TestCase):
    def test_diagnostics_do_not_change_results(self):
        funcs = {0x400000 + i*8: (8, 'game') for i in range(6)}
        names = dict(zip('abcdef', funcs))
        symbols = [(0x400000 + n, name, True) for n, name in
                   [(0,'a'), (8,'b'), (16,'c'), (20,'d'), (20,'e')]]
        args = (Image(bytes(256)), Image(bytes(10) + b'xy' + bytes(244)),
                symbols, set(), funcs, names)
        diagnostics = dict.fromkeys(funcs)
        rows = list(compare(*args, diagnostics))
        self.assertEqual(rows, list(compare(*args)))
        self.assertEqual([r[3] for r in rows], ['matched', 'different'] + ['unknown']*4)
        self.assertEqual(diagnostics[0x400008][2], '2 differing bytes, first +0x2')
        self.assertEqual(diagnostics[0x400010][2], 'only 4 bytes to next boundary')
        self.assertEqual(diagnostics[0x400018][2], 'shared location')
        self.assertEqual(diagnostics[0x400028][2], 'missing symbol')

    def test_handoff_addresses(self):
        path = Path(__file__).resolve().parents[2] / 'docs/decomp/FUNCTION_MAP.md'
        targets = documented_ranges(path)
        self.assertTrue({0x4664b0, 0x4665e0, 0x424080, 0x4b0780} <= targets.keys())


if __name__ == '__main__':
    unittest.main()
