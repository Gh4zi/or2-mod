import unittest
from pathlib import Path

from mtool import steam_data_address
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

    def test_conflicting_locations_are_measured_separately(self):
        va = 0x400000
        funcs = {va: (8, 'demonware')}
        symbols = [(va, 'ctor', True), (va+8, 'method', True),
                   (va+16, 'short', True), (va+20, 'boundary', False)]
        args = (Image(bytes(256)), Image(bytes(8) + b'x' + bytes(247)),
                symbols, set(), funcs, dict.fromkeys(['ctor', 'method', 'short'], va))
        diagnostics = {va: None}
        rows = list(compare(*args, diagnostics))
        self.assertEqual(rows, list(compare(*args)))
        self.assertEqual(rows[0][3], 'unknown')
        detail = diagnostics[va][2]
        self.assertIn('`ctor` at `00400000` (identical)', detail)
        self.assertIn('`method` at `00400008` (1 differing bytes, first +0x0)', detail)
        self.assertIn('only 4 bytes to next boundary', detail)

    def test_all_copies_must_match(self):
        va = 0x400000
        symbols = [(va, 'a', True), (va+8, 'b', True)]
        names = {'a': va, 'b': va}
        funcs = {va: (8, 'demonware')}
        ref = Image(bytes(256))
        for data, expected in [(bytes(256), 'matched'),
                               (bytes(15) + b'x' + bytes(240), 'unknown'),
                               (b'x' + bytes(255), 'unknown')]:
            args = (ref, Image(data), symbols, set(), funcs, names)
            rows = list(compare(*args))
            self.assertEqual(rows, list(compare(*args, {va: None})))
            self.assertEqual([r[3] for r in rows], [expected])
        for extra in [(va+12, 'boundary', False), (va+8, 'shared', True)]:
            rows = list(compare(ref, ref, symbols + [extra], set(),
                                {**funcs, va+32: (8, 'game')}, dict(names, shared=va+32)))
            self.assertEqual(rows[0][3], 'unknown')

    def test_course_and_network_data_aliases(self):
        self.assertEqual(steam_data_address('?g_780140@@3PAPAXA'), 0x780140)
        self.assertEqual(steam_data_address('?g_65a7a4@@3PADA'), 0x65a7a4)
        self.assertEqual(steam_data_address('?g_7f1938_clock@@3TClock@@A'), 0x7f1938)
        self.assertIsNone(steam_data_address('?g_780141@@3HA'))
        self.assertIsNone(steam_data_address('?FUN_780140@@YAHXZ'))
        self.assertIsNone(steam_data_address('?g_780140@@YAHXZ'))

    def test_layout_stops_before_next_symbol(self):
        va = 0x400000
        symbols = [(va, 'reader', True), (va + 16, 'next', True)]
        args = (Image(bytes(256)), Image(bytes(15) + b'xy' + bytes(239)),
                symbols, set(), {va: (17, 'game')}, {'reader': va})
        diagnostics = {va: None}
        rows = list(compare(*args, diagnostics, show_layout=True))
        self.assertEqual(rows, list(compare(*args)))
        self.assertEqual(rows[0][3], 'unknown')
        self.assertIn('common prefix 15/16', diagnostics[va][2])
        self.assertIn('`' + '00'*15 + '78`', diagnostics[va][2])

    def test_handoff_addresses(self):
        path = Path(__file__).resolve().parents[2] / 'docs/decomp/FUNCTION_MAP.md'
        targets = documented_ranges(path)
        self.assertTrue({0x4664b0, 0x4665e0, 0x424080, 0x4b0780} <= targets.keys())


if __name__ == '__main__':
    unittest.main()
