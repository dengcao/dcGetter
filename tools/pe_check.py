#!/usr/bin/env python3
"""Inspect a Windows PE file: subsystem version, machine, imported DLLs.

    python tools/pe_check.py dist/dcGetter.exe

Used to prove that the shipped 32-bit build really targets the Windows XP
PE subsystem (5.1) and only imports DLLs that exist on XP.
"""
import struct
import sys

MACHINE = {
    0x014C: "i386",
    0x8664: "x86-64",
    0xAA64: "arm64",
}
SUBSYSTEM = {
    1: "native",
    2: "windows-gui",
    3: "windows-console",
    9: "windows-ce",
    10: "efi-application",
}


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def cstr(b, o):
    end = b.index(b"\0", o)
    return b[o:end].decode("ascii", "replace")


def inspect(path):
    with open(path, "rb") as fh:
        data = fh.read()

    if data[:2] != b"MZ":
        raise SystemExit("%s: not a PE file" % path)

    pe = u32(data, 0x3C)
    if data[pe:pe + 4] != b"PE\0\0":
        raise SystemExit("%s: missing PE signature" % path)

    machine = u16(data, pe + 4)
    nsect = u16(data, pe + 6)
    opt_size = u16(data, pe + 20)

    opt = pe + 24
    magic = u16(data, opt)
    is64 = magic == 0x20B
    if magic not in (0x10B, 0x20B):
        raise SystemExit("%s: unknown optional header magic 0x%X" % (path, magic))

    major_linker = data[opt + 2]
    minor_linker = data[opt + 3]
    size_of_code = u32(data, opt + 4)
    subsystem = u16(data, opt + 68)
    major_os = u16(data, opt + 40) if not is64 else u16(data, opt + 40)
    minor_os = u16(data, opt + 42) if not is64 else u16(data, opt + 42)
    major_sub = u16(data, opt + 48)
    minor_sub = u16(data, opt + 50)
    major_img = u16(data, opt + 44)
    minor_img = u16(data, opt + 46)

    # data directories
    if is64:
        ndir_off = opt + 108
        dir_off = opt + 112
    else:
        ndir_off = opt + 92
        dir_off = opt + 96
    nrva = u32(data, ndir_off)

    sections = []
    sec = opt + opt_size
    for i in range(nsect):
        base = sec + i * 40
        name = data[base:base + 8].rstrip(b"\0").decode("ascii", "replace")
        vsize = u32(data, base + 8)
        vaddr = u32(data, base + 12)
        rawsize = u32(data, base + 16)
        rawptr = u32(data, base + 20)
        sections.append((name, vaddr, vsize, rawptr, rawsize))

    def rva_to_off(rva):
        for _n, va, vsz, rp, rs in sections:
            if va <= rva < va + max(vsz, rs):
                return rp + (rva - va)
        return None

    imports = []
    if nrva > 1:
        imp_rva = u32(data, dir_off + 8)
        if imp_rva:
            off = rva_to_off(imp_rva)
            if off is not None:
                while True:
                    desc = data[off:off + 20]
                    if len(desc) < 20 or desc == b"\0" * 20:
                        break
                    name_rva = u32(desc, 12)
                    noff = rva_to_off(name_rva)
                    if noff is None:
                        break
                    imports.append(cstr(data, noff))
                    off += 20

    print("file            : %s" % path)
    print("size            : %d bytes" % len(data))
    print("machine         : %s (0x%04X)" % (MACHINE.get(machine, "?"), machine))
    print("linker          : %d.%d" % (major_linker, minor_linker))
    print("image version   : %d.%d" % (major_img, minor_img))
    print("os version      : %d.%d" % (major_os, minor_os))
    print("subsystem       : %s (%d)" % (SUBSYSTEM.get(subsystem, "?"), subsystem))
    print("subsystem ver   : %d.%d   <-- XP is 5.1" % (major_sub, minor_sub))
    print("code size       : %d bytes" % size_of_code)
    print("sections        : %d" % nsect)
    print("imports         : %s" % (", ".join(imports) if imports else "-"))

    ok = True
    if major_sub > 5 or (major_sub == 5 and minor_sub > 1):
        print("FAIL: subsystem version %d.%d > 5.1, Windows XP refuses to load it"
              % (major_sub, minor_sub))
        ok = False

    # DLLs that exist on Windows XP SP3.  The api-ms-win-crt-* set is the
    # Universal CRT, which is a Windows 10 component: importing it makes the
    # binary unstartable on XP even though the PE header says 5.1.
    xp_dlls = {
        "kernel32.dll", "user32.dll", "advapi32.dll", "ws2_32.dll",
        "iphlpapi.dll", "ole32.dll", "oleaut32.dll", "shell32.dll",
        "gdi32.dll", "setupapi.dll", "version.dll", "msvcrt.dll",
        "ntdll.dll", "shlwapi.dll", "comdlg32.dll", "winmm.dll",
        "psapi.dll", "wsock32.dll",
    }
    for dll in imports:
        low = dll.lower()
        if low.startswith("api-ms-win-") or low.startswith("ext-ms-"):
            print("FAIL: imports the Universal CRT (%s), not available on Windows XP"
                  % dll)
            ok = False
        elif low not in xp_dlls:
            print("WARN: %s is not in the known Windows XP DLL set" % dll)

    if any(d.lower() == "msvcrt.dll" for d in imports):
        print("note  : links msvcrt.dll (XP compatible)")

    print("\nRESULT          : %s" % ("OK - loadable on Windows XP .. 11" if ok else "CHECK FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(2)
    sys.exit(inspect(sys.argv[1]))
