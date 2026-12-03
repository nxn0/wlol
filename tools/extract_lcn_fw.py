#!/usr/bin/env python3
"""
Extract the BCM4313 (802.11 core rev 24, LCN-PHY) firmware that b43 needs from
Broadcom's wl.ko and write it in b43's firmware file format.

  ucode24_lcn.fw          microcode       (wl: d11ucode24_lcn, d11ucode24_lcnsz)
  lcn0initvals24.fw       initial values  (wl: d11lcn0initvals24)
  lcn0bsinitvals24.fw     band-switch IVs (wl: d11lcn0bsinitvals24)

b43 format (drivers/net/wireless/broadcom/b43/b43.h, main.c):
  header: u8 type ('u' or 'i'), u8 ver (1), u8 pad[2], be32 size
          size = data bytes for ucode, number of entries for IVs
  ucode:  big-endian 32-bit words (b43 uploads be32_to_cpu(word))
  IV:     be16 offset (| 0x8000 for 32-bit), then be16 or be32 value;
          offset must be < 0x1000

wl stores the microcode as little-endian 32-bit words and the IVs as
{le16 offset, le16 size, le32 value} terminated by offset 0xffff.

Usage: extract_lcn_fw.py <wl.ko> <output dir>
"""
import os
import struct
import sys


def read_elf_symbols(data):
    """Return {name: (section_index, value, size)} for a 64-bit LE ELF."""
    if data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 1:
        sys.exit("not a 64-bit little-endian ELF file")
    e_shoff, = struct.unpack_from("<Q", data, 0x28)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", data, 0x3A)

    sections = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        name, typ, _flags, _addr, offset, size, link, _info, _align, entsize = \
            struct.unpack_from("<IIQQQQIIQQ", data, off)
        sections.append(dict(name=name, type=typ, offset=offset, size=size,
                             link=link, entsize=entsize))

    symbols = {}
    for sec in sections:
        if sec["type"] != 2:  # SHT_SYMTAB
            continue
        strtab = sections[sec["link"]]
        for i in range(sec["size"] // sec["entsize"]):
            off = sec["offset"] + i * sec["entsize"]
            st_name, _info, _other, st_shndx, st_value, st_size = \
                struct.unpack_from("<IBBHQQ", data, off)
            end = data.index(b"\0", strtab["offset"] + st_name)
            name = data[strtab["offset"] + st_name:end].decode()
            symbols[name] = (st_shndx, st_value, st_size)
    return sections, symbols


def symbol_bytes(data, sections, symbols, name):
    if name not in symbols:
        sys.exit(f"symbol {name} not found in wl.ko")
    shndx, value, size = symbols[name]
    sec = sections[shndx]
    if value + size > sec["size"]:
        sys.exit(f"symbol {name} runs past the end of its section")
    start = sec["offset"] + value
    return data[start:start + size]


def make_ucode(raw, declared_size):
    if declared_size != len(raw):
        sys.exit(f"ucode size symbol says {declared_size}, array is {len(raw)}")
    if len(raw) % 4:
        sys.exit("ucode length is not a multiple of 4")
    words = struct.unpack(f"<{len(raw) // 4}I", raw)
    body = struct.pack(f">{len(words)}I", *words)
    return struct.pack(">BBxxI", ord("u"), 1, len(body)) + body


def make_iv(raw, name):
    if len(raw) % 8:
        sys.exit(f"{name}: length {len(raw)} is not a multiple of 8")
    body = bytearray()
    count = 0
    terminated = False
    for i in range(0, len(raw), 8):
        offset, size, value = struct.unpack_from("<HHI", raw, i)
        if offset == 0xFFFF:
            terminated = True
            if i + 8 != len(raw):
                sys.exit(f"{name}: terminator is not the last entry")
            break
        if offset >= 0x1000:
            sys.exit(f"{name}: entry {count} offset {offset:#x} >= 0x1000")
        if size == 4:
            body += struct.pack(">HI", offset | 0x8000, value)
        elif size == 2:
            if value > 0xFFFF:
                sys.exit(f"{name}: entry {count} 16-bit value {value:#x} too big")
            body += struct.pack(">HH", offset, value)
        else:
            sys.exit(f"{name}: entry {count} has size {size}")
        count += 1
    if not terminated:
        sys.exit(f"{name}: no 0xffff terminator")
    return struct.pack(">BBxxI", ord("i"), 1, count) + bytes(body), count


def check_like_b43(blob, name):
    """Re-validate the output the way b43 does when it loads it."""
    typ, ver, size = struct.unpack_from(">BBxxI", blob, 0)
    payload = blob[8:]
    if ver != 1:
        sys.exit(f"{name}: bad version")
    if typ == ord("u"):
        if size != len(payload):
            sys.exit(f"{name}: header size mismatch")
        return
    pos = 0
    for _ in range(size):
        offset, = struct.unpack_from(">H", payload, pos)
        pos += 2
        if (offset & 0x7FFF) >= 0x1000:
            sys.exit(f"{name}: offset out of range")
        pos += 4 if offset & 0x8000 else 2
    if pos != len(payload):
        sys.exit(f"{name}: {len(payload) - pos} trailing bytes")


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    data = open(sys.argv[1], "rb").read()
    out_dir = sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)

    sections, symbols = read_elf_symbols(data)
    get = lambda n: symbol_bytes(data, sections, symbols, n)

    ucode_size, = struct.unpack("<I", get("d11ucode24_lcnsz"))
    files = {"ucode24_lcn.fw": make_ucode(get("d11ucode24_lcn"), ucode_size)}
    for wl_name, b43_name in (("d11lcn0initvals24", "lcn0initvals24.fw"),
                              ("d11lcn0bsinitvals24", "lcn0bsinitvals24.fw")):
        files[b43_name], count = make_iv(get(wl_name), wl_name)
        print(f"{b43_name}: {count} entries")

    for name, blob in files.items():
        check_like_b43(blob, name)
        with open(os.path.join(out_dir, name), "wb") as f:
            f.write(blob)
        print(f"wrote {name} ({len(blob)} bytes)")


if __name__ == "__main__":
    main()
