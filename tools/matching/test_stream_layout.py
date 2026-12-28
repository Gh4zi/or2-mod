import struct
import tempfile
import unittest
from pathlib import Path

import coff
import mtool


class StreamLayout(unittest.TestCase):
    def test_bind_only_stream_data(self):
        for name in ('?FUN_424080@@YAXXZ', '?g_95b008@@YAXXZ',
                     '?g_95b009@@3PADA', '?other@g_95b008@@3IA'):
            self.assertIsNone(mtool.stream_data_address(name))
        self.assertEqual(mtool.stream_data_address('?g_95b008@@3PADA'), 0x95b008)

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
