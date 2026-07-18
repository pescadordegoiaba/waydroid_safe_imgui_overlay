#!/usr/bin/env python3
"""Expand Critical Ops' compact IL2CPP metadata into stock metadata v31."""

from __future__ import annotations

import argparse
import struct
from collections.abc import Callable
from pathlib import Path


MAGIC = 0xFAB11BAF
PROTECTED_VERSION = -30
OUTPUT_VERSION = 31
PROTECTED_HEADER_SIZE = 0x17C
STOCK_HEADER_SIZE = 0x100
TABLE_COUNT = 31


def signed_index(data: bytes, offset: int, width: int) -> tuple[int, int]:
    raw = int.from_bytes(data[offset : offset + width], "little")
    sentinel = (1 << (width * 8)) - 1
    return (-1 if raw == sentinel else raw), offset + width


def rows(data: bytes, size: int):
    if len(data) % size:
        raise ValueError(f"table size {len(data)} is not divisible by row size {size}")
    for offset in range(0, len(data), size):
        yield data[offset : offset + size]


def expand_indices(data: bytes, width: int = 2) -> bytes:
    output = bytearray()
    for offset in range(0, len(data), width):
        value, _ = signed_index(data, offset, width)
        output += struct.pack("<i", value)
    return bytes(output)


def string_literals(data: bytes) -> bytes:
    boundaries = struct.unpack(f"<{len(data) // 4}I", data)
    output = bytearray()
    for start, end in zip(boundaries, boundaries[1:]):
        output += struct.pack("<Ii", end - start, start)
    return bytes(output)


def event_definitions(data: bytes) -> bytes:
    output = bytearray()
    for row in rows(data, 22):
        type_index, position = signed_index(row, 4, 2)
        output += row[:4] + struct.pack("<i", type_index) + row[position:]
    return bytes(output)


def method_definitions(data: bytes) -> bytes:
    output = bytearray()
    for row in rows(data, 30):
        position = 4
        declaring_type, position = signed_index(row, position, 2)
        return_type, position = signed_index(row, position, 2)
        return_parameter_token = row[position : position + 4]
        position += 4
        parameter_start, position = signed_index(row, position, 4)
        generic_container, position = signed_index(row, position, 2)
        output += struct.pack(
            "<Iiii", struct.unpack_from("<I", row)[0], declaring_type,
            return_type, struct.unpack("<i", return_parameter_token)[0]
        )
        output += struct.pack("<ii", parameter_start, generic_container)
        output += row[position:]
    return bytes(output)


def default_values(data: bytes) -> bytes:
    output = bytearray()
    for row in rows(data, 10):
        owner = struct.unpack_from("<i", row)[0]
        type_index, position = signed_index(row, 4, 2)
        data_index = struct.unpack_from("<i", row, position)[0]
        output += struct.pack("<iii", owner, type_index, data_index)
    return bytes(output)


def parameter_definitions(data: bytes) -> bytes:
    output = bytearray()
    for row in rows(data, 10):
        type_index, _ = signed_index(row, 8, 2)
        output += row[:8] + struct.pack("<i", type_index)
    return bytes(output)


def field_definitions(data: bytes) -> bytes:
    output = bytearray()
    for row in rows(data, 10):
        type_index, position = signed_index(row, 4, 2)
        output += row[:4] + struct.pack("<i", type_index) + row[position:]
    return bytes(output)


def generic_containers(data: bytes) -> bytes:
    """Convert the Unity 6 compact container into the legacy dumper layout."""
    output = bytearray()
    for row in rows(data, 14):
        generic_parameter_start, _ = signed_index(row, 0, 2)
        owner_index = struct.unpack_from("<i", row, 2)[0]
        type_argc = struct.unpack_from("<H", row, 8)[0]
        flags = struct.unpack_from("<H", row, 12)[0]
        is_method = int(flags != 0)
        output += struct.pack(
            "<iiii", owner_index, type_argc, is_method, generic_parameter_start
        )
    return bytes(output)


def index_and_int(data: bytes) -> bytes:
    output = bytearray()
    for row in rows(data, 6):
        index, position = signed_index(row, 0, 2)
        output += struct.pack("<i", index) + row[position:]
    return bytes(output)


def type_definitions(data: bytes, fields: bytes) -> bytes:
    """Expand Unity 6 type rows and restore the retired enum element index."""
    decoded_fields = [struct.unpack("<IiI", row) for row in rows(fields, 12)]
    output = bytearray()
    for row in rows(data, 76):
        name_index, namespace_index = struct.unpack_from("<II", row)
        position = 8
        byval_type, position = signed_index(row, position, 2)
        declaring_type, position = signed_index(row, position, 2)
        parent_type, position = signed_index(row, position, 2)
        generic_container, position = signed_index(row, position, 2)
        fixed = row[position:]
        field_start = struct.unpack_from("<i", fixed, 8)[0]
        bitfield = struct.unpack_from("<I", fixed, 52)[0]
        is_enum = bool(bitfield & 0x2)
        element_type = -1
        if is_enum and 0 <= field_start < len(decoded_fields):
            element_type = decoded_fields[field_start][1]
        output += struct.pack(
            "<IIiiiii", name_index, namespace_index, byval_type,
            declaring_type, parent_type, element_type, generic_container
        )
        output += fixed
    return bytes(output)


def image_definitions(data: bytes) -> bytes:
    output = bytearray()
    for row in rows(data, 36):
        position = 8
        type_start, position = signed_index(row, position, 2)
        type_count = struct.unpack_from("<I", row, position)[0]
        position += 4
        exported_start, position = signed_index(row, position, 2)
        output += row[:8]
        output += struct.pack("<iIi", type_start, type_count, exported_start)
        output += row[position:]
    return bytes(output)


def windows_runtime_names(data: bytes) -> bytes:
    # This table is not consumed while producing dump.cs. Preserve its records
    # in a widened, deterministic form for tools that still inspect the header.
    output = bytearray()
    for row in rows(data, 10):
        type_index, position = signed_index(row, 4, 2)
        output += row[:4] + struct.pack("<i", type_index) + row[position:]
    return bytes(output)


def normalize(source: Path, destination: Path) -> None:
    protected = source.read_bytes()
    if len(protected) < PROTECTED_HEADER_SIZE:
        raise ValueError("metadata is smaller than its protected header")
    magic, version = struct.unpack_from("<Ii", protected)
    if magic != MAGIC or version != PROTECTED_VERSION:
        raise ValueError(
            f"unexpected metadata preamble: magic=0x{magic:08X}, version={version}"
        )

    source_tables: list[bytes] = []
    counts: list[int] = []
    for index in range(TABLE_COUNT):
        offset, byte_size, count = struct.unpack_from(
            "<III", protected, 8 + index * 12
        )
        if offset + byte_size > len(protected):
            raise ValueError(f"protected table {index + 1} is outside the file")
        source_tables.append(protected[offset : offset + byte_size])
        counts.append(count)

    # Canonical header order. Numbers refer to the protected table index.
    converters: list[tuple[int, Callable[[bytes], bytes]]] = [
        (1, string_literals),
        (2, bytes),
        (3, bytes),
        (26, event_definitions),
        (8, bytes),
        (14, method_definitions),
        (5, default_values),
        (12, default_values),
        (17, bytes),
        (4, bytes),
        (27, parameter_definitions),
        (20, field_definitions),
        (13, bytes),
        (28, bytes),
        (7, generic_containers),
        (9, bytes),
        (31, expand_indices),
        (18, bytes),
        (25, index_and_int),
        (19, bytes),  # replaced below after fields have been decoded
        (10, image_definitions),
        (29, bytes),
        (16, index_and_int),
        (22, bytes),
        (15, bytes),
        (23, bytes),
        (11, expand_indices),
        (6, bytes),
        (24, windows_runtime_names),
        (30, bytes),
        (21, expand_indices),
    ]

    decoded_fields = field_definitions(source_tables[19])
    converted: list[bytes] = []
    for protected_index, converter in converters:
        table = source_tables[protected_index - 1]
        if protected_index == 19:
            converted.append(type_definitions(table, decoded_fields))
        else:
            converted.append(converter(table))

    output = bytearray(STOCK_HEADER_SIZE)
    struct.pack_into("<Ii", output, 0, MAGIC, OUTPUT_VERSION)
    header_values: list[int] = []
    for table in converted:
        while len(output) % 4:
            output.append(0)
        offset = len(output)
        output += table
        header_values.extend((offset, len(table)))
    struct.pack_into(f"<{len(header_values)}I", output, 8, *header_values)

    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_bytes(output)
    print(f"expanded {len(protected):,} bytes to {len(output):,} bytes")
    print(f"metadata version: {OUTPUT_VERSION}")
    print(destination)


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Expand Critical Ops compact metadata into IL2CPP metadata v31."
    )
    parser.add_argument("source", type=Path)
    parser.add_argument("destination", type=Path)
    args = parser.parse_args()
    normalize(args.source, args.destination)


if __name__ == "__main__":
    main()
