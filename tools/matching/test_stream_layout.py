import struct
import tempfile
import unittest
from pathlib import Path

import coff
import mtool


class StreamLayout(unittest.TestCase):
    def test_bind_only_verified_data(self):
        for name in ('?FUN_424080@@YAXXZ', '?g_95b008@@YAXXZ',
                     '?g_95b009@@3PADA', '?other@g_95b008@@3IA'):
            self.assertIsNone(mtool.steam_data_address(name))
        self.assertEqual(mtool.steam_data_address('?g_95b008@@3PADA'), 0x95b008)
        self.assertEqual(mtool.steam_data_address('?g_7f9228_s@@3PAUGhost@@A'), 0x7f9228)
        self.assertIsNone(mtool.steam_data_address('?g_95b008@Other@@3PADA'))

    def test_registry_aliases(self):
        for symbol in ('?g_85deb0_r@@3PAUC_627ffc@@A', '?g_85deb0@@3PAUDeletable_40e3b0@@A'):
            self.assertEqual(mtool.steam_data_address(symbol), 0x85deb0)

    def test_import_storage_only(self):
        for name, slot in [('WaitForSingleObject@8', 0x596114),
                           ('CreateSemaphoreA@16', 0x596118),
                           ('ReleaseSemaphore@12', 0x59611c),
                           ('ResumeThread@4', 0x596124)]:
            self.assertEqual(mtool.steam_data_address('__imp__' + name), slot)
            self.assertIsNone(mtool.steam_data_address('_' + name))
        self.assertIsNone(mtool.steam_data_address('__imp__ResumeThread@8'))

    def test_order_only_retained_game_functions(self):
        thunk = '??_EC_4380a0@@WBE@AEPAXI@Z'
        caller = '?FUN_4b0780@@YAXXZ'
        callee = '?FUN_4b0590@@YAXXZ'
        stub = '?FUN_4b0790@@YAXXZ'
        symbols = [(i, name, True) for i, name in enumerate(
            [caller, stub, callee, thunk, caller, '?FUN_500000@@YAXXZ'])]
        symbols.append((10, '?FUN_4b07a0@@YAXXZ', False))
        funcs = {va: (5, 'game') for va in
                 (0x438d10, 0x4b0590, 0x4b0780, 0x4b0790, 0x4b07a0)}
        funcs[0x500000] = (5, 'crt')
        order = mtool.game_order(symbols, {stub}, funcs, {thunk: 0x438d10})
        self.assertEqual(order, [thunk, callee, caller])

    def test_absolute_does_not_consume_stub_slot(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp) / 'mixed.obj'
            absolute = {'?g_95b008@@3PADA': 0x95b008}
            coff.write_stub_obj(path, ['_a', '_b'], absolute)
            data = path.read_bytes()
            start, count = struct.unpack_from('<II', data, 8)
            self.assertEqual(count, 3)
            self.assertEqual([struct.unpack_from('<Ih', data, start + 18*i + 8)
                              for i in range(count)],
                             [(0, 1), (coff.STUB_SPACING, 1), (0x95b008, -1)])
            offset, = struct.unpack_from('<I', data, start + 40)
            self.assertEqual(data[start + 54 + offset:], b'?g_95b008@@3PADA\0')
            with self.assertRaises(ValueError):
                coff.write_stub_obj(path, list(absolute), absolute)


if __name__ == '__main__':
    unittest.main()
