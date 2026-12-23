"""Read-only verifier for the pinned, normal-slot fm1-base USB package profile."""
from binascii import crc_hqx
from hashlib import sha256
import re
from struct import unpack, unpack_from


FLASH_SIZE = 0x93000
APP_SLOT = 0x8DFBC
OTA_MAX = 0x20 + 0x4E00
LOADER_LOAD = 0x01C0A800
LOADER_NAME = b'usb_hid_ota.bin\0'
# Immutable encoded flash head (including SPL, JLFS, config and padding) from
# the SHA-256-pinned USB baseline. SDK file digests: tools/baseline.py.
HEAD_SHA = 'f36f2ab8cd6f3ff14e4b4453a15909ff24132fbc9d76f81e70d42e532c0a99be'
TOOL_SHA = '276579954f076886a6a7694f65dc71c034a63a2c204b76749065c0ac7b010d1b'
EQ_SHA = '41167491bffed4651750719c973d2758adeb9021a5670d02d6a53c85ed80ea7d'


def _require(ok, message):
    if not ok:
        raise ValueError(message)


def _decode(data, state=0xFFFF):
    """One JieLi ENC record. The state resets per UFW record or SFC block."""
    result = bytearray(data)
    for i in range(len(result)):
        result[i] ^= state & 255
        state = ((state * 2) & 0xFFFF) ^ (0x1021 * (state >> 15))
    return bytes(result)


def _ufw(raw, product, ota_size):
    # 20 physical 48-byte groups, each ending in a marker outside the UFW.
    markers = bytes(c + i for i, c in enumerate(product.encode('ascii'), 1))
    _require(raw[47:960:48] == markers.ljust(20, b'}'), 'package identity')
    logical = b''.join(raw[i:i + 47] for i in range(0, 960, 48)) + raw[960:]
    header = _decode(logical[:64])
    hcrc, dcrc, total, count, kind, version, reserved, chip = unpack('<HHIHHHH48s', header)
    _require(hcrc == crc_hqx(header[2:], 0), 'UFW header CRC')
    _require((total, count, kind, version, reserved, chip) ==
             (len(logical), 2, 4, 0x200, 0, b'AC791N'.ljust(48, b'\0')), 'UFW header')
    directory = logical[64:224]
    _require(dcrc == crc_hqx(directory, 0), 'UFW directory CRC')  # encoded entries
    _require(logical[224:0x400] == b'\xff' * (0x400 - 224), 'UFW directory padding')

    # Fixed contiguous spans are stronger than testing for pairwise overlap.
    cursor = 0x400
    files = []
    for index, (typ, name, size) in enumerate(((0, b'flash.bin', FLASH_SIZE), (100, b'ota.bin', ota_size))):
        record = _decode(directory[80 * index:80 * (index + 1)])
        t, n, checksum, flags, offset, length, rounded, extra, label = unpack('<HHHHIII44s16s', record)
        _require((t, n, flags, offset, length, rounded, extra, label) ==
                 (typ, index, 0, cursor, size, (size + 31) & ~31, bytes(44), name.ljust(16, b'\0')),
                 f'UFW entry {index}')
        end = cursor + size
        payload = logical[cursor:end]
        _require(len(payload) == size and checksum == crc_hqx(payload, 0), f'UFW payload {index} CRC')
        files.append(payload)
        cursor = end
    _require(cursor == total, 'trailing UFW data')
    return files


def _jlfs(record):
    header_crc, data_crc, first, second, attr, reserved, index, name = unpack('<HHIIBBH16s', record)
    _require(header_crc == crc_hqx(record[2:], 0), 'JLFS header CRC')
    return data_crc, first, second, attr, reserved, index, name


def _flash(flash, app):
    _require(sha256(flash[:0x4000]).hexdigest() == HEAD_SHA, 'unrecognized flash head')
    tool_at = 0x120 + APP_SLOT
    cfg_at = tool_at + 383
    end = cfg_at + 64 + 655
    stored = flash[0x4000:0x4000 + end]
    _require(flash[0x4000 + end:] == b'\xff' * (FLASH_SIZE - 0x4000 - end), 'flash tail padding')
    area = b''.join(_decode(stored[i:i + 32], 0x980F ^ ((i >> 2) & 0xFFFF))
                    for i in range(0, end, 32))

    def check(at, name, offset, size, attr, reserved=255, index=0, data=None):
        label = (name + b'\0').ljust(16, b'\xff') if len(name) < 16 else name
        checksum = 0xFFFF if data is None else crc_hqx(data, 0)
        _require(_jlfs(area[at:at + 32]) == (checksum, offset, size, attr, reserved, index, label),
                 f'JLFS fields or data CRC at {at:#x}')

    slot, tool, eq = area[0x120:tool_at], area[tool_at:cfg_at], area[cfg_at + 64:]
    check(0, b'app_area_head', 0x02000120, cfg_at, 0x83, data=area[32:cfg_at])
    check(32, b'app.bin', 0x120, APP_SLOT, 0x82, data=slot)
    check(64, b'cfg_tool.bin', tool_at, len(tool), 0x82, data=tool)
    # Region names include binary fields at +12 in the pinned SDK layout.
    check(96, b'VM\0'.ljust(12, b'\xff') + b'\0\x80\0\0', FLASH_SIZE, 0xE9000 - FLASH_SIZE, 0x12, 0x80)
    check(128, b'PRCT\0'.ljust(12, b'\xff') + b'CODE', 0, FLASH_SIZE, 0x92, 0x82)
    check(160, b'BTIF\0'.ljust(12, b'\xff') + b'AUTO', 0xE9000, 0x1000, 0x92, 0x80)
    check(192, b'USR', 0xEA000, 0x12000, 0x92, 0x81, 1)
    _require(area[224:0x120] == b'\xff' * 64, 'JLFS padding')
    check(cfg_at, b'cfg', 32, end - cfg_at, 0x83, index=1, data=area[cfg_at + 32:])
    check(cfg_at + 32, b'eq_cfg_hw.bin', 64, len(eq), 0x82, index=1, data=eq)
    _require(sha256(tool).hexdigest() == TOOL_SHA and sha256(eq).hexdigest() == EQ_SHA, 'SDK payload')
    _require(slot == app.ljust(APP_SLOT, b'\xff'), 'app.bin or erased slot padding mismatch')


def _lz4(block, size):
    """Decode one independent raw block into exactly size bytes (at most 4 KiB)."""
    pos = 0
    out = bytearray()

    def run(n):
        nonlocal pos
        if n == 15:
            while True:
                _require(pos < len(block), 'short LZ4 length')
                extension = block[pos]
                pos += 1
                n += extension
                if extension < 255:
                    break
        return n

    while pos < len(block):
        token = block[pos]
        pos += 1
        literals = run(token >> 4)
        _require(pos + literals <= len(block) and len(out) + literals <= size, 'LZ4 literal bounds')
        out.extend(block[pos:pos + literals])
        pos += literals
        if pos == len(block):
            _require(len(out) == size and literals >= min(5, size) and not token & 15, 'LZ4 final run')
            return out
        _require(pos + 2 <= len(block) and len(out) <= size - 12, 'LZ4 match bounds')
        distance = int.from_bytes(block[pos:pos + 2], 'little')
        pos += 2
        length = 4 + run(token & 15)
        _require(0 < distance <= len(out) and len(out) + length <= size - 5, 'LZ4 back reference')
        for _ in range(length):  # overlapping copies are legal
            out.append(out[-distance])
    raise ValueError('missing final LZ4 literals')


def _loader(ota):
    body = ota[32:]
    _require(_jlfs(ota[:32]) == (crc_hqx(body, 0), 32, len(body), 0x41, 0, 0, LOADER_NAME),
             'loader outer header or body CRC')
    checksum, size, load, attr, reserved, index, name = _jlfs(body[:32])
    _require(0 < size <= 0x14000 and (load, attr, reserved, index, name) ==
             (LOADER_LOAD, 0, 0, 0, LOADER_NAME), 'loader inner header or bounds')
    image = bytearray()
    pos = 32
    while len(image) < size:
        _require(pos + 8 <= len(body), 'short loader block header')
        packed, plain = unpack_from('<II', body, pos)
        pos += 8
        _require(0 < packed <= 4096 and pos + packed <= len(body) and
                 plain == min(4096, size - len(image)), 'loader block bounds')
        image.extend(_lz4(body[pos:pos + packed], plain))
        pos += packed
    _require(pos == len(body), 'trailing loader data')
    _require(crc_hqx(image, 0) == checksum, 'loader image CRC')
    tag = b'FELUCCA-LOADER-1'
    _require(tag in ota[0x48:0x88] and image.startswith(b'\x04\x88' + tag + b'\x60\0'), 'loader entry')
    return image


def verify(package: bytes, product: str, app: bytes, ota: bytes) -> dict:
    """Verify against trusted build inputs. Return audit metadata or raise ValueError."""
    _require(all(isinstance(x, bytes) for x in (package, app, ota)), 'expected binary inputs')
    _require(isinstance(product, str) and re.fullmatch(r'FM-1_[0-9]{1,15}', product), 'invalid product')
    _require(0 < len(app) <= APP_SLOT and len(app) % 4 == 0, 'app.bin bounds')
    _require(64 < len(ota) <= OTA_MAX, 'ota.bin staging bounds')
    _require(len(package) == 20 + 0x400 + FLASH_SIZE + len(ota), 'physical package size')
    flash, writer = _ufw(package, product, len(ota))
    _require(writer == ota, 'ota.bin mismatch')
    image = _loader(writer)
    _flash(flash, app)
    _require(app.startswith(b'\x04\x81\x80\0'), 'app entry')
    # The app can also carry a *different* ota-FM-1_... staging record.
    identities = set(re.findall(rb'(?<!ota-)FM-1_[0-9]+(?=\0)', app))
    _require(identities == {product.encode('ascii')}, 'app identity')
    return {
        'product': product, 'package_bytes': len(package), 'package_sha256': sha256(package).hexdigest(),
        'flash_bytes': len(flash), 'flash_sha256': sha256(flash).hexdigest(),
        'app_bytes': len(app), 'app_sha256': sha256(app).hexdigest(), 'app_slot': APP_SLOT,
        'ota_bytes': len(ota), 'ota_sha256': sha256(ota).hexdigest(),
        'loader_bytes': len(image), 'loader_sha256': sha256(image).hexdigest(), 'loader_load': LOADER_LOAD,
        'loader_id_strings': [s.decode('ascii') for s in re.findall(rb'ota-FM-1_[0-9]+(?=\0)', image)],
    }
