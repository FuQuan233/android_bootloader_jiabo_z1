#!/usr/bin/env python3
"""Recover and cross-check the J72_Z1 preloader's two copies of its EMI data."""

import argparse
import struct
from pathlib import Path

RUNTIME = struct.Struct("<I12s37I")
TAG_RECORD = struct.Struct("<I16s37I")
REGISTERS = (
    ["DRVA", "DRVB"]
    + [f"ODL{letter}" for letter in "ABCDEFGHIJKLMN"]
    + ["CONI", "CONJ", "CONK", "CONL", "CONN"]
    + ["DUTA", "DUTB", "DUTC", "DUCA", "DUCB", "DUCE", "IOCL", "GEND"]
)
SDMMC_CLOCKS = (133250000, 160000000, 200000000, 178280000, 0, 0, 26000000, 208000000)
SDMMC_CAPS = bytes.fromhex("02 00 00 02 02 02 02 02 02 08 00 00 00 00 00 00 80 02 00 00")


def unique(image, pattern):
    start = image.find(pattern)
    if start < 0 or image.find(pattern, start + 1) >= 0:
        raise ValueError(f"expected one occurrence of {pattern.hex()}")
    return start


def extract(image):
    tag = unique(image, b"MTK_BLOADER_INFO_v11")
    if not image.startswith(b"preloader_j72_z1.bin\0", tag + 0x1b):
        raise ValueError("loader tag belongs to another project")
    if image[tag + 0x64:tag + 0x6c] != b"MTK_BIN\0":
        raise ValueError("invalid EMI tag marker")

    count = struct.unpack_from("<I", image, tag + 0x6c)[0]
    if count != 6:
        raise ValueError(f"unexpected number of J72_Z1 EMI profiles: {count}")
    tag_end = tag + 0x70 + count * TAG_RECORD.size + 4
    if struct.unpack_from("<I", image, tag_end - 4)[0] != tag_end - tag - 4:
        raise ValueError("wrong J72_Z1 tag length")

    rows = []
    for idx in range(count):
        pos = tag + 0x70 + idx * TAG_RECORD.size
        kind, cid, *settings = TAG_RECORD.unpack_from(image, pos)
        if kind != 0x0202 or cid[12:] != bytes(4) or settings[:2] != [9, 266]:
            raise ValueError(f"unexpected eMCP descriptor in record {idx}")
        if settings[-6:-2] != [0x20000000, 0x20000000, 0, 0]:
            raise ValueError(f"unexpected DRAM ranks in record {idx}")
        rows.append((kind, cid[:12], *settings))

    table = b"".join(RUNTIME.pack(*row) for row in rows)
    offset = unique(image, struct.pack("<I", count) + table) + 4
    msdc = unique(image, SDMMC_CAPS + struct.pack("<8I", *SDMMC_CLOCKS))
    print(f"EMI runtime at 0x{offset:x}, tag at 0x{tag:x}, MSDC0 at 0x{msdc:x}")
    return rows, image[tag:tag_end]


def c_source(rows):
    lines = [
        "/* Generated from the J72_Z1 factory preloader by extract-preloader-data.py. */",
        '#include "typedefs.h"',
        '#include "mt_emi.h"',
        "",
        "typedef char j72_emi_record_size[(sizeof(EMI_SETTINGS) == 164) ? 1 : -1];",
        "",
        "EMI_SETTINGS emi_settings[] = {",
    ]
    for kind, cid, length, freq, *settings in rows:
        lines.extend([
            "\t{",
            f"\t\t.type = 0x{kind:04x},",
            "\t\t.ID = { " + ", ".join(f"0x{byte:02x}" for byte in cid[:length]) + " },",
            f"\t\t.id_length = {length},",
            f"\t\t.EMI_Freq = {freq},",
        ])
        for name, value in zip(REGISTERS, settings):
            if value:
                lines.append(f"\t\t.EMI_{name}_value = 0x{value:08x},")
        ranks = ", ".join(f"0x{value:08x}" for value in settings[-6:-2] if value)
        lines.append(f"\t\t.DRAM_RANK_SIZE = {{ {ranks} }},")
        # The newer stock initializer also uses the first of these fields as an MR5 hint.
        lines.append(f"\t\t.reserved = {{ 0x{settings[-2]:02x}, 0x{settings[-1]:02x} }},")
        lines.append("\t},")
    lines.extend(["};", "", "int num_of_emi_records = sizeof(emi_settings) / sizeof(emi_settings[0]);", ""])
    return "\n".join(lines)


def gfh_info(image):
    # Copy FILE_INFO, BL_INFO and BROM_CFG. PBP supplies keys and updates length.
    offset = 0
    for expected in ((56, 0), (12, 1), (100, 7)):
        if image[offset:offset + 3] != b"MMM" or (
            struct.unpack_from("<HH", image, offset + 4) != expected
        ):
            raise ValueError("unexpected J72_Z1 GFH layout")
        offset += expected[0]
    if struct.unpack_from("<I", image, 0x28)[0] != 0x300:
        raise ValueError("unexpected J72_Z1 GFH payload offset")
    header = bytearray(image[:offset])
    # PBP expects template length, an absolute entry point and unprocessed attr.
    struct.pack_into("<I", header, 0x20, 0xFFFFFFFF)
    load, = struct.unpack_from("<I", header, 0x1C)
    entry, = struct.unpack_from("<I", header, 0x30)
    struct.pack_into("<II", header, 0x30, load + entry, 0)
    return header


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("factory_preloader", type=Path)
    parser.add_argument("board_preloader_dir", type=Path)
    args = parser.parse_args()

    image = args.factory_preloader.read_bytes()
    rows, tag = extract(image)
    header = gfh_info(image)
    (args.board_preloader_dir / "custom_emi.c").write_text(c_source(rows))
    (args.board_preloader_dir / "MTK_Loader_Info.tag").write_bytes(tag)
    (args.board_preloader_dir / "GFH_INFO_EMMC.tag").write_bytes(header)


if __name__ == "__main__":
    main()
