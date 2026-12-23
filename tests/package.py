"""Read-only package regression against the unchanged USB template (README.md)."""
from binascii import crc_hqx
from hashlib import sha256
import os
from pathlib import Path
from struct import pack_into
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / 'tools'))
from verify_fwsc import verify

if 'FM1_TEMPLATE_BUILD' in os.environ:
    BUILD = Path(os.environ['FM1_TEMPLATE_BUILD'])
else:
    candidates = list((ROOT / 'build').glob('baseline-*/fm1-base/template/build/template-usb.fwsc'))
    if not candidates:
        raise SystemExit('Run python -B tools/baseline.py target --fetch first')
    BUILD = max(candidates, key=lambda p: p.stat().st_mtime_ns).parent
PRODUCT = 'FM-1_1100'
FLASH = 0x400 + 20  # physical offset, following all identity markers
OTA = FLASH + 0x93000
AREA = FLASH + 0x4000
CFG = AREA + 0x120 + 0x8DFBC + 383


def flip(data, offset):
    return data[:offset] + bytes([data[offset] ^ 1]) + data[offset + 1:]


def adjust_crc(before, after, field, start, end):
    # CRC16(init=0) is linear: update a fixed-size record in place without
    # sharing a decoder or any checksum-repair code with the verifier.
    delta = crc_hqx(before[start:end], 0) ^ crc_hqx(after[start:end], 0)
    after[field] ^= delta & 255
    after[field + 1] ^= delta >> 8


def repair(pkg, changes=()):
    """Repair the UFW CRCs after same-size changes to a baseline copy."""
    out = bytearray(pkg)
    positions = [i + i // 47 for i in range(224)]
    before = bytes(out[i] for i in positions)
    after = bytearray(before)
    for pos, mask in changes:
        after[pos] ^= mask
    for field, start, end in ((68, FLASH, OTA), (148, OTA, len(out))):
        delta = crc_hqx(Package.pkg[start:end], 0) ^ crc_hqx(out[start:end], 0)
        after[field] ^= delta & 255
        after[field + 1] ^= delta >> 8
    adjust_crc(before, after, 2, 64, 224)
    adjust_crc(before, after, 0, 2, 64)
    for i, value in zip(positions, after):
        out[i] = value
    return bytes(out)


class Package(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.pkg = (BUILD / 'template-usb.fwsc').read_bytes()
        cls.app = (BUILD / 'template.bin').read_bytes()
        cls.ota = (BUILD / 'loader/ota.bin').read_bytes()
        cls.loader = (BUILD / 'loader/loader.bin').read_bytes()

    def test_baseline(self):
        self.assertEqual(sha256(self.pkg).hexdigest(),
                         '97356e8ed994b09bc528fe0ca78783e3a19637759c20f8076024e73acb57fcbd')
        self.assertEqual(sha256(self.app).hexdigest(),
                         'be995b67e2d62ef442dc2a1584873bf343a1fd84ec97011c5bcc06368805a2ed')
        result = verify(self.pkg, PRODUCT, self.app, self.ota)
        self.assertEqual(result['product'], PRODUCT)
        self.assertEqual(result['loader_id_strings'], ['ota-FM-1_900'])
        for key, blob in [('app', self.app), ('ota', self.ota), ('loader', self.loader), ('package', self.pkg)]:
            self.assertEqual(result[key + '_bytes'], len(blob))
            self.assertEqual(result[key + '_sha256'], sha256(blob).hexdigest())

    def reject(self, pkg, reason, *, product=PRODUCT, app=None, ota=None):
        with self.assertRaisesRegex(ValueError, reason):
            verify(pkg, product, self.app if app is None else app, self.ota if ota is None else ota)

    def test_sizes_and_inputs(self):
        for size in (0, 47, 959, FLASH, OTA, len(self.pkg) - 1):
            self.reject(self.pkg[:size], 'package size')
        self.reject(self.pkg + b'\xff', 'package size')
        for app in (b'', self.app + b'\xff', bytes(0x8DFC0)):
            self.reject(self.pkg, 'app.bin bounds', app=app)
        for ota in (b'', bytes(64), bytes(0x4E21)):
            self.reject(self.pkg[:OTA] + ota, 'staging bounds', ota=ota)
        self.reject(self.pkg, 'binary inputs', app='template.bin')

    def test_identity(self):
        for product in ('', 'LINK-ONLY', 'FM-1_', 'FM-1_１', 'FM-1_' + '1' * 16):
            self.reject(self.pkg, 'invalid product', product=product)
        self.reject(self.pkg, 'package identity', product='FM-1_015')
        for marker in range(47, 960, 48):
            self.reject(flip(self.pkg, marker), 'package identity')
        # A relabelled package must not match the app's ota-FM-1_015 record.
        raw = bytearray(self.pkg)
        raw[47:960:48] = bytes(c + i + 1 for i, c in enumerate(b'FM-1_015')).ljust(20, b'}')
        self.reject(bytes(raw), 'app identity', product='FM-1_015')

    def test_integrity(self):
        for index, reason in [(0, 'header CRC'), (80, 'directory CRC'), (1000, 'directory padding'),
                              (FLASH, 'payload 0 CRC'), (OTA, 'payload 1 CRC')]:
            self.reject(flip(self.pkg, index), reason)
        self.reject(self.pkg, 'ota.bin mismatch', ota=flip(self.ota, 100))
        self.reject(self.pkg, 'app.bin or erased', app=flip(self.app, 100))
        self.reject(self.pkg, 'app.bin or erased', app=self.app[:-8])

    def test_repaired_directory(self):
        # Logical offsets. Toggle the number of entries, chip, payload types,
        # indices, labels, reserved fields, lengths, and alignment fields.
        for pos in (4, 8, 10, 12, 14, 16, 63, 64, 66, 70, 72, 76, 80, 84, 128,
                    144, 146, 150, 152, 156, 160, 164, 208, 223):
            with self.subTest(pos=pos):
                self.reject(repair(self.pkg, [(pos, 1)]), 'UFW header$' if pos < 64 else 'UFW entry')
        # Aligned ota.bin start 0x93400 -> 0x92400 overlaps flash by one sector.
        self.reject(repair(self.pkg, [(153, 0x10)]), 'UFW entry 1')
        self.reject(repair(self.pkg, [(155, 0x80)]), 'UFW entry 1')

    def test_repaired_flash(self):
        self.reject(repair(flip(self.pkg, FLASH + 200)), 'flash head')
        self.reject(repair(flip(self.pkg, OTA - 1)), 'tail padding')
        self.reject(repair(flip(self.pkg, AREA)), 'JLFS header CRC')
        self.reject(repair(flip(self.pkg, CFG + 64)), 'JLFS fields or data CRC')
        self.reject(repair(flip(self.pkg, AREA + 0x120)), 'JLFS fields or data CRC')

        for pos, reason in [(AREA + 36, 'JLFS fields'), (AREA + 0x121, 'app.bin or erased'),
                            (AREA + 0x120 + len(self.app), 'app.bin or erased')]:
            with self.subTest(pos=pos):
                changed = bytearray(flip(self.pkg, pos))
                # Repair app entry and containing directory, including the
                # offset change that makes the slot overlap cfg_tool.bin.
                adjust_crc(self.pkg, changed, AREA + 34, AREA + 0x120, CFG - 383)
                adjust_crc(self.pkg, changed, AREA + 32, AREA + 34, AREA + 64)
                adjust_crc(self.pkg, changed, AREA + 2, AREA + 32, CFG)
                adjust_crc(self.pkg, changed, AREA, AREA + 2, AREA + 32)
                self.reject(repair(changed), reason)

    def test_repaired_sdk(self):
        # A substituted EQ table with valid directory and payload CRCs.
        changed = bytearray(flip(self.pkg, CFG + 64))
        end = CFG + 64 + 655
        adjust_crc(self.pkg, changed, CFG + 34, CFG + 64, end)
        adjust_crc(self.pkg, changed, CFG + 32, CFG + 34, CFG + 64)
        adjust_crc(self.pkg, changed, CFG + 2, CFG + 32, end)
        adjust_crc(self.pkg, changed, CFG, CFG + 2, CFG + 32)
        self.reject(repair(changed), 'SDK payload')

    def test_repaired_loader(self):
        # Supply the altered ota as the expected input too, forcing inspection
        # of its own headers, blocks, and expanded image checksum.
        for pos, mask, reason in [
            (0, 1, 'JLFS header CRC'), (2, 1, 'loader outer'), (4, 1, 'loader outer'),
            (8, 1, 'loader outer'), (12, 1, 'loader outer'), (16, 1, 'loader outer'),
            (32, 1, 'JLFS header CRC'), (34, 1, 'image CRC'), (38, 2, 'inner header'),
            (40, 1, 'inner header'), (48, 1, 'inner header'), (65, 0x80, 'block bounds'),
            (68, 1, 'block bounds'), (72, 0xF0, 'LZ4 back reference'), (74, 1, 'image CRC'),
        ]:
            with self.subTest(pos=pos):
                writer = bytearray(self.ota)
                writer[pos] ^= mask
                if pos >= 34:
                    pack_into('<H', writer, 32, crc_hqx(writer[34:64], 0))
                if pos >= 32:
                    pack_into('<H', writer, 2, crc_hqx(writer[32:], 0))
                if pos >= 2:
                    pack_into('<H', writer, 0, crc_hqx(writer[2:32], 0))
                self.reject(repair(self.pkg[:OTA] + writer), reason, ota=bytes(writer))

    def test_loader_entry(self):
        # Damage the initial jump in the first literal run. Repair even the
        # expanded checksum, leaving the recognized marker in place.
        writer = bytearray(flip(self.ota, 74))
        pack_into('<H', writer, 34, crc_hqx(flip(self.loader, 0), 0))
        pack_into('<H', writer, 32, crc_hqx(writer[34:64], 0))
        pack_into('<H', writer, 2, crc_hqx(writer[32:], 0))
        pack_into('<H', writer, 0, crc_hqx(writer[2:32], 0))
        self.reject(repair(self.pkg[:OTA] + writer), 'loader entry', ota=bytes(writer))


if __name__ == '__main__':
    unittest.main()
