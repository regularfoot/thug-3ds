import hashlib
import io
from pathlib import Path
import struct
import tempfile
import unittest
import zipfile

from tools import mini_cia


class MiniCiaTests(unittest.TestCase):
    def test_verify_before_extracting_only_selected_member(self):
        buf = io.BytesIO()
        with zipfile.ZipFile(buf, 'w') as archive:
            archive.writestr('linux/tool', b'linux')
            archive.writestr('other/tool', b'other')
        blob = buf.getvalue()
        with tempfile.TemporaryDirectory() as output:
            dest = Path(output)
            with self.assertRaises(ValueError):
                mini_cia.extract_tool(blob, 'linux/tool', '0'*64, dest)
            self.assertEqual(list(dest.iterdir()), [])
            mini_cia.extract_tool(blob, 'linux/tool', hashlib.sha256(blob).hexdigest(), dest)
            self.assertEqual(list(dest.iterdir()), [dest / 'tool'])
            self.assertEqual((dest / 'tool').read_bytes(), b'linux')

    def test_package_checks(self):
        blob = bytearray(0x2000)
        struct.pack_into('<5I', blob, 0, 0x40, 0, 0, 0x200, 0x200)
        for offset in (0x40+0x1dc, 0x240+0x18c):
            struct.pack_into('>Q', blob, offset, mini_cia.TITLE)
        base = 0x440
        blob[base+256:base+260] = b'NCCH'
        struct.pack_into('<Q', blob, base+0x118, mini_cia.TITLE)
        for off in (base+0x400, base+0x800):
            blob[off+13:off+15] = bytes([2, 48])
            struct.pack_into('<2I', blob, off+0x170, 0xff81f000, 0xff91f600)
        struct.pack_into('<I', blob, base+0x1a0, 5)
        exefs = base + 5*512
        for i, key in enumerate([b'.code', b'icon', b'banner']):
            struct.pack_into('<8sII', blob, exefs+i*16, key, i*16, len(key))
            pos = exefs + 512 + 16*i
            blob[pos:pos+len(key)] = key
            end = exefs + 512 - 32*i
            blob[end-32:end] = hashlib.sha256(key).digest()
        mini_cia.verify(blob, b'icon', b'banner')
        for offset in (base+0x118, base+0x1b4, base+0x40e, base+0x970, exefs+512):
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                damaged = blob.copy()
                damaged[offset] ^= 0x10
                mini_cia.verify(damaged, b'icon', b'banner')
