#!/usr/bin/env python3
"""Run the actual MT6572 GPT reader against in-memory eMMC USER sectors."""

import ctypes
import os
import shlex
import struct
import subprocess
import tempfile
import unittest
import zlib
from pathlib import Path

SECTOR = 512
SECTORS = 256
ENTRY_COUNT = 128
ENTRY_SIZE = 128
TABLE_SECTORS = ENTRY_COUNT * ENTRY_SIZE // SECTOR
LAST = SECTORS - 1
FIRST_USABLE = 2 + TABLE_SECTORS
LAST_USABLE = LAST - TABLE_SECTORS - 1
ABSENT, VALID, INVALID = range(3)

MTK6572 = Path(__file__).resolve().parents[2] / "mediatek/platform/mt6572"
ReadSector = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_uint, ctypes.c_void_p)


class Part(ctypes.Structure):
    _fields_ = [
        ("names", ctypes.c_char_p),
        ("first_lba", ctypes.c_uint),
        ("blocks", ctypes.c_uint),
    ]


class Entry(ctypes.Structure):
    _fields_ = [
        ("name", ctypes.c_char * 37),
        ("first_lba", ctypes.c_uint),
        ("blocks", ctypes.c_uint),
        ("read_only", ctypes.c_int),
    ]


class TestGpt(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        tmp = tempfile.TemporaryDirectory(prefix="j72-z1-gpt-test-")
        cls.addClassCleanup(tmp.cleanup)
        library = Path(tmp.name) / "gpt.so"
        compiler = shlex.split(os.environ.get("CC", "cc"))
        subprocess.run(
            [*compiler, "-std=gnu89", "-Werror", "-Wall", "-Wextra", "-fPIC",
             "-shared", str(MTK6572 / "gpt/gpt.c"), "-o", str(library)],
            check=True,
        )
        lib = ctypes.CDLL(str(library))
        cls.scan = lib.mt6572_gpt_scan
        cls.scan.argtypes = [
            ctypes.c_uint, ReadSector, ctypes.c_void_p, ctypes.POINTER(Part),
            ctypes.c_uint, ctypes.c_void_p,
        ]
        cls.scan.restype = ctypes.c_int
        cls.scan_entries = lib.mt6572_gpt_scan_entries
        cls.scan_entries.argtypes = cls.scan.argtypes + [
            ctypes.POINTER(Entry), ctypes.POINTER(ctypes.c_uint),
        ]
        cls.scan_entries.restype = ctypes.c_int

    @staticmethod
    def make_disk(entries, *, entry_size=ENTRY_SIZE, entry_count=ENTRY_COUNT):
        disk = [bytearray(SECTOR) for _ in range(SECTORS)]
        disk[0][450] = 0xEE
        disk[0][510:] = b"\x55\xaa"
        table = bytearray(TABLE_SECTORS * SECTOR)
        for index, (name, first, last) in enumerate(entries):
            label = name.encode("utf-16le").ljust(72, b"\0")
            struct.pack_into(
                "<16s16sQQQ72s", table, index * ENTRY_SIZE, b"\x05" * 16,
                (index + 1).to_bytes(16, "little"), first, last, 0, label,
            )
        for header_lba, table_lba in ((1, 2), (LAST, LAST - TABLE_SECTORS)):
            for i in range(TABLE_SECTORS):
                disk[table_lba + i][:] = table[i * SECTOR:(i + 1) * SECTOR]
            header = disk[header_lba]
            struct.pack_into(
                "<8s4I4Q16sQ3I", header, 0, b"EFI PART", 0x10000, 92, 0, 0,
                header_lba, 1 if header_lba == LAST else LAST,
                FIRST_USABLE, LAST_USABLE, b"\x03" * 16, table_lba,
                entry_count, entry_size, zlib.crc32(table[:entry_count * entry_size]),
            )
            struct.pack_into("<I", header, 16, zlib.crc32(header[:92]))
        return disk

    def run_scan(self, disk, *, unreadable=(), enumerate_entries=False):
        @ReadSector
        def read(_, lba, target):
            if lba >= SECTORS or lba in unreadable:
                return -1
            ctypes.memmove(target, bytes(disk[lba]), SECTOR)
            return 0

        names = (b"lk|uboot", b"boot|bootimg", b"system|android")
        parts = (Part * len(names))(*(Part(name, 123, 456) for name in names))
        scratch = ctypes.create_string_buffer(SECTOR)
        if enumerate_entries:
            entries = (Entry * ENTRY_COUNT)()
            count = ctypes.c_uint()
            status = self.scan_entries(
                SECTORS, read, None, parts, len(parts), scratch,
                entries, ctypes.byref(count),
            )
            return status, [(e.name, e.first_lba, e.blocks) for e in entries[:count.value]]
        status = self.scan(SECTORS, read, None, parts, len(parts), scratch)
        return status, [(part.first_lba, part.blocks) for part in parts]

    def test_enumerate_actual_gpt_labels_from_backup(self):
        disk = self.make_disk([
            ("uboot", 40, 47), ("vendor", 48, 63), ("new_partition", 64, 80),
            ("duplicate", 81, 89), ("DUPLICATE", 90, 100),
        ])
        disk[2 + TABLE_SECTORS - 1][-1] ^= 1
        self.assertEqual(self.run_scan(disk, enumerate_entries=True), (VALID, [
            (b"uboot", 40, 8), (b"vendor", 48, 16), (b"new_partition", 64, 17),
            (b"duplicate", 81, 0),
        ]))

    def test_primary_aliases_and_missing_name(self):
        disk = self.make_disk([
            ("uBoOt", 40, 47), ("BOOTIMG", 48, 63), ("šystem", 64, 80),
        ])
        self.assertEqual(self.run_scan(disk), (VALID, [(40, 8), (48, 16), (0, 0)]))

    def test_backup_after_primary_header_error(self):
        disk = self.make_disk([("lk", 40, 47)])
        disk[1][16] ^= 1
        self.assertEqual(self.run_scan(disk), (VALID, [(40, 8), (0, 0), (0, 0)]))

    def test_backup_after_primary_io_error(self):
        disk = self.make_disk([("lk", 40, 47)])
        self.assertEqual(
            self.run_scan(disk, unreadable=(1,)),
            (VALID, [(40, 8), (0, 0), (0, 0)]),
        )

    def test_full_entry_area_crc_and_result_reset(self):
        disk = self.make_disk([("lk", 40, 47)])
        disk[2 + TABLE_SECTORS - 1][-1] ^= 1
        disk[LAST - 1][-1] ^= 1
        self.assertEqual(self.run_scan(disk), (INVALID, [(0, 0)] * 3))

    def test_partial_last_sector_table_crc(self):
        disk = self.make_disk([("lk", 40, 47)], entry_count=ENTRY_COUNT - 1)
        disk[2 + TABLE_SECTORS - 1][-1] ^= 1
        self.assertEqual(self.run_scan(disk), (VALID, [(40, 8), (0, 0), (0, 0)]))

    def test_legacy_and_corrupt_protective_mbr(self):
        disk = [bytearray(SECTOR) for _ in range(SECTORS)]
        disk[0][450] = 0x83
        disk[0][510:] = b"\x55\xaa"
        self.assertEqual(self.run_scan(disk), (ABSENT, [(0, 0)] * 3))
        disk[0][450] = 0xEE
        self.assertEqual(self.run_scan(disk), (INVALID, [(0, 0)] * 3))

    def test_reject_ambiguous_aliases_and_overlapping_partitions(self):
        for entries in (
            [("lk", 40, 47), ("uboot", 52, 60)],
            [("lk", 40, 47), ("unknown", 47, 60)],
        ):
            with self.subTest(entries=entries):
                self.assertEqual(
                    self.run_scan(self.make_disk(entries)), (INVALID, [(0, 0)] * 3),
                )

    def test_reject_unusable_partition_bounds(self):
        for first, last in (
            (FIRST_USABLE - 1, 47), (40, LAST_USABLE + 1), (45, 44),
            (0x100000028, 0x10000002f),
        ):
            with self.subTest(first=first, last=last):
                self.assertEqual(
                    self.run_scan(self.make_disk([("lk", first, last)])),
                    (INVALID, [(0, 0)] * 3),
                )

    def test_reject_unsupported_table_shape(self):
        for size, count in ((ENTRY_SIZE, 0), (ENTRY_SIZE, ENTRY_COUNT + 1), (64, 128)):
            with self.subTest(size=size, count=count):
                disk = self.make_disk([], entry_size=size, entry_count=count)
                self.assertEqual(self.run_scan(disk), (INVALID, [(0, 0)] * 3))


if __name__ == "__main__":
    unittest.main()
