# dcGetter

**Get the LAN IP, public IP, NIC MAC addresses and disk serial numbers — then
copy it all to the clipboard in one keystroke.**

GUI and command line · Single binary · No install · **Fully offline** · No network

<img src="docs/screenshot.png" width="560" alt="dcGetter GUI">

Windows XP / 7 / 8 / 10 / 11 · UnionTech UOS · Kylin · Generic Linux

[简体中文](README.md) · [English](README.en.md)

---

## What it does

`dcGetter` is a small utility that ships as **one executable file** and reads
three pieces of machine identity:

| Item | Detail |
| --- | --- |
| **LAN IP** | Address of the primary adapter |
| **Public IP** | Egress address, **fetched automatically only when online**; offline shows the LAN IP alone |
| **Adapter MAC** | **Every physical adapter**, each with its own MAC, name and IP |
| **Disk serial** | **Every disk**, each with its own serial, model, bus and capacity |

These are the most common "machine fingerprint" for software licensing, device
binding, asset inventory and IT registration. dcGetter collects all three and
also derives a **stable machine id** from them, ready to compare against a
licence file.

```text
double-click dcGetter.exe       ->  the report appears
dcGetter.exe -y                 ->  it is already in the clipboard, Ctrl+V
```

## Built for air-gapped intranets

This tool was written for offline intranet deployment from the first line, not
patched afterwards:

| Concern | How dcGetter handles it |
| --- | --- |
| **No network** | Not one line of the program opens a connection. `ws2_32` is only used to *read* adapter addresses. Pull the cable and verify. |
| **No external deps** | One exe / one ELF. No runtime, no framework, no Python. The Windows build only needs `msvcrt.dll`, which ships with XP. |
| **Static linking** | Linux builds link musl: `ldd` says "not a dynamic executable", so the file runs on any distribution. |
| **Writes nothing** | No registry, no system settings, no temp files, no admin rights required (falls back gracefully when a serial is unreadable). |
| **One-key copy** | `-y` puts the report on the clipboard — no selecting text by hand, which matters when the machine cannot upload screenshots or files. |
| **File output** | `-o info.txt` writes UTF-8 text, suited to collection over a file share, USB stick or jump host. |

> **Linux clipboard note**: Linux clipboards require a desktop helper. The
> program tries `wl-copy` (Wayland), `xclip`, `xsel` and KDE `klipper` in that
> order; UOS and Kylin desktop images normally ship one of them. A headless
> server has no clipboard — use `-o` there. See [Offline deployment](#offline-deployment).

## Features

- **One exe for XP through 11.** The PE subsystem version is pinned at 5.01
  **and only `msvcrt.dll` is imported** — no Universal CRT, which is a Windows
  10 component and would make the binary unstartable on XP. `make check`
  verifies both conditions.
- **Native support for Chinese domestic systems.** UnionTech UOS, Kylin
  (including NeoKylin and Kylin V10) and generic Linux are read straight from
  `/sys` and `/proc`. No `lshw`, `dmidecode`, `udev` or `dbus`.
- **Chinese text never garbles.** UTF-8 internally, `WriteConsoleW` on Windows:
  **no `chcp 65001` needed**, works in a legacy code-page-936 console.
  Redirected output is UTF-8; `-g` forces GBK when required.
- **Stable machine id.** SHA-256 over hostname + primary MAC + first disk
  serial, printed short (`XXXX-XXXX-XXXX-XXXX`) and as full hex.
- **Four output modes.** Report, JSON, `key=value`, single field.

## Quick start

### Windows, graphical (recommended for end users)

1. Download `dcGetter-gui.exe` from
   [Releases](https://github.com/dengcao/dcGetter/releases).
2. Double-click. Four cards show the values:

   | Card | Content |
   | --- | --- |
   | LAN IP address | Address of the primary adapter |
   | Public IP address | Egress address; shows "not connected" when offline |
   | Network adapter | **All adapters, one row each**: MAC, name, per-adapter IP |
   | Disk serial number | **All disks, one row each**: serial, model, bus, size |

   - when the content exceeds the window, **a scrollbar appears on the
     right**; scroll with the wheel, by dragging the thumb, or with
     arrows / PgUp / PgDn / Home / End;
   - row spacing is fixed and generous — it never gets squeezed into
     overlapping text on a small laptop screen, the area scrolls instead;
   - the **Copy** button on each card copies just that card;
   - **Copy all** copies a full report including every adapter and machine id;
   - **Refresh** re-reads the machine, **Save as** exports UTF-8 text;
   - **Settings** toggles nothing but language and network status;
   - **EN / 中文** switches the interface language instantly, no restart;
   - shortcuts: `Ctrl+C` copy all, `F5` refresh, `Esc` close;
   - the **官网**, **GitHub** and **Gitee** links at the bottom open in your browser.

### Bilingual interface

Chinese and English strings ship in the binary; the **EN / 中文** button
switches instantly.  System-provided strings (adapter names, OS name) are left
untouched: Windows already localises them and re-translating would make them
stop matching `ipconfig`.

### Online and offline behaviour

| Network state | Behaviour |
| --- | --- |
| **Online** | The LAN IP is shown as usual and a background thread looks up the public IP, **never blocking the UI** |
| **Offline** | Only the LAN IP is shown; the public-IP card says "not connected" instead of failing |

**The command line version stays offline unless `--wan` is passed**, so on an
air-gapped machine it provably sends nothing.

The window is drawn with plain Win32 + GDI, **deliberately avoiding the
comctl32 v6 theme dependency**, so it looks the same from XP through 11
instead of degrading to grey Windows 95 widgets on older systems.

### Windows, command line

| Use | File |
| --- | --- |
| Interactive | `dcGetter-gui.exe` |
| Scripts / batch | `dcGetter.exe` |

> **Need the disk serial to always be readable?** The
> `STORAGE_DEVICE_DESCRIPTOR` query needs administrator rights on some systems.
> Run as administrator. Without elevation the tool does not fail — it falls back
> to the volume serial number and labels it.

### UnionTech UOS / Kylin / Linux

```bash
chmod +x dcGetter-linux-amd64
./dcGetter-linux-amd64          # report
./dcGetter-linux-amd64 -y       # report + clipboard
```

## Output

```text
dcGetter 1.0.0  本机信息
========================================
主机名   : DESKTOP-8H2K9LM
操作系统 : Windows 11 (build 22631)
架构     : x64

【IP 地址】
  [0] Intel(R) Ethernet Connection I219-V  (有线, 已连接)
      MAC : 8C-16-45-2A-7B-D1
      IPv4: 192.168.1.23

【硬盘序列号】
  [0] PhysicalDrive0  WDC WD10EZEX-08WN4A0  SATA
      序列号: WD-WCC6Y3KL9P2R
      容量  : 931.5 GB

【本机标识】
  ID   : 4A7F-2C91-B3D8-6E05
```

JSON:

```json
{
  "name": "dcGetter",
  "host": "DESKTOP-8H2K9LM",
  "machine_id": "4A7F-2C91-B3D8-6E05",
  "nics": [
    { "name": "Intel(R) Ethernet Connection I219-V",
      "mac": "8C-16-45-2A-7B-D1", "up": true,
      "ipv4": ["192.168.1.23"] }
  ],
  "disks": [
    { "device": "PhysicalDrive0",
      "model": "WDC WD10EZEX-08WN4A0",
      "serial": "WD-WCC6Y3KL9P2R", "bus": "SATA" }
  ],
  "primary": { "ip": "192.168.1.23", "mac": "8C-16-45-2A-7B-D1",
               "disk_serial": "WD-WCC6Y3KL9P2R" }
}
```

## Options

| Short | Long | Meaning |
| --- | --- | --- |
| `-h` | `--help` | show help |
| `-V` | `--version` | show version |
| **`-y`** | **`--copy` / `--clip`** | **copy the result to the clipboard** |
| **`-w`** | **`--wan`** | **look up the public IP (the only network call; off by default)** |
| `-q` | `--quiet` | only IP / MAC / disk serial |
| `-j` | `--json` | JSON output (UTF-8) |
| `-c` | `--csv` / `--kv` | `key=value` output |
| `-m` | `--machine-id` | machine id only |
| `-k` | `--key NAME` | one field: `ip` `wan` `mac` `disk` `host` `os` `arch` `id` |
| `-4` | `--no-ipv6` | hide IPv6 |
| `-g` | `--gbk` | force GBK output |
| `-o` | `--output FILE` | write to file (UTF-8) |

`-y` combines with any format:

```bash
dcGetter -y          # report
dcGetter -y -q       # only the three key fields
dcGetter -y -j       # JSON
dcGetter -y -k mac   # just the MAC
```

```bash
MAC=$(dcGetter -k mac)
ID=$(dcGetter -k id)
dcGetter -o /var/log/machine-info.txt   # no clipboard needed
```

## Offline deployment

### Copy the binary

```bash
chmod +x dcGetter-linux-amd64
./dcGetter-linux-amd64 -o /tmp/info.txt
```

The Linux builds are static — no glibc version constraint, no `.so` files.
This is the simplest route for an air-gapped machine.

### Batch collection

```bat
:: Windows, from a logon script or management tool
dcGetter.exe -c -o "\\fileserver\asset\%COMPUTERNAME%.txt"
```

```bash
# Linux, over whatever channel already exists
dcGetter-linux-amd64 -c -o /var/tmp/info-$(hostname).txt
```

Output is plain `key=value`, easy to post-process in Excel or a script.

### When there is no clipboard

A headless Linux box or an SSH session has no clipboard. `-y` then reports the
reason and suggests `-o` instead:

```text
[复制失败] 未找到剪贴板工具 (xclip / xsel / wl-copy)
           请安装其中一个，或用 -o 输出到文件
```

`xclip` packages are tiny and are usually present on UOS / Kylin desktop
images, so `-y` works there out of the box.

## Why a disk serial may be missing

| Symptom | Cause | Fix |
| --- | --- | --- |
| shows `(卷序列号)` | no admin rights, IOCTL rejected | run as administrator |
| empty serial | USB enclosure / RAID hides the ATA serial | connect directly, or `smartctl -i` |
| a whole disk is absent | virtual / iSCSI / encrypted disks do not answer | expected |
| all-zero serial | OEM firmware never programmed it | fall back to volume serial / machine id |

## Supported platforms

| Platform | Versions | Arch | Artifact |
| --- | --- | --- | --- |
| Windows | XP SP3 / Vista / 7 / 8 / 8.1 / 10 / 11 / Server | x86 | `dcGetter.exe` |
| Windows | 7 and newer | x64 | `dcGetter-x64.exe` |
| UnionTech UOS | 20 / 21 / Home / Server | amd64 arm64 mips64el loongarch64 | `dcGetter-linux-*` |
| Kylin | Kylin V10 / NeoKylin V7 | amd64 arm64 mips64el loongarch64 | `dcGetter-linux-*` |
| Other Linux | any glibc 2.17+ or musl distro | same | `dcGetter-linux-*` |

> **Every Linux artifact is statically linked** (`ldd` reports "not a dynamic
> executable"), so there is no glibc version coupling and the file can simply
> be copied onto an intranet machine.

## Building

```bash
make windows       # dist/dcGetter.exe       32-bit, XP..11
make windows64     # dist/dcGetter-x64.exe
make linux         # dist/dcGetter           native
make cross         # dist/dcGetter-linux-*   amd64/arm64/mips64el/loongarch64
make check         # PE header: subsystem 5.1 + msvcrt only
```

### The 32-bit build must use an msvcrt toolchain

This is the single most important build constraint:

```bash
# Zig's bundled mingw links the Universal CRT, which does not exist on XP:
# the exe reports "not a valid Win32 application".  Use an i686 mingw-w64
# built against msvcrt instead, and disable mingw's ANSI stdio wrapper so
# the printf semantics match what msvcrt actually executes.
i686-w64-mingw32-gcc -O2 -std=c99 -D__USE_MINGW_ANSI_STDIO=0 \
    -D_WIN32_WINNT=0x0600 -o dcGetter.exe \
    src/main.c src/dcg_util.c src/dcg_report.c src/dcg_win32.c \
    -lws2_32 -liphlpapi -lole32 \
    -Wl,--major-subsystem-version,5 -Wl,--minor-subsystem-version,1 \
    -static-libgcc
```

```text
$ python tools/pe_check.py dist/dcGetter.exe
subsystem ver   : 5.1   <-- XP is 5.1
imports         : IPHLPAPI.DLL, KERNEL32.dll, msvcrt.dll, USER32.dll
RESULT          : OK - loadable on Windows XP .. 11
```

If `api-ms-win-crt-*.dll` appears in the import table, the binary will not
start on XP.

## Implementation notes

1. **The Universal CRT kills XP compatibility.** `api-ms-win-crt-*` is a
   Windows 10 component; importing it means giving up XP. Link `msvcrt.dll` and
   disable mingw's ANSI stdio wrapper.
2. **Old msvcrt does not support `vsnprintf(NULL, 0, ...)`.** The two-pass
   length calculation segfaults. Format into a stack buffer first, grow on
   overflow.
3. **`GetAdaptersAddresses` does not exist on XP and its struct ABI differs.**
   On XP `PhysicalAddress` is an inline array, from Vista it is a pointer. The
   code branches on the runtime major version and XP only uses
   `GetAdaptersInfo`.
4. **A wrong function pointer signature silently corrupts the stack.**
   `GetAdaptersAddresses` takes 5 parameters
   (`Family, Flags, Reserved, AdapterAddresses, SizePointer`). I first wrote 6;
   `-O0` survived but `-O2` crashed instantly, because the extra argument was
   never popped and the return address was misaligned.
5. **PE subsystem version.** The default is 6.0, which XP refuses to load.
6. **`GetVersionEx` lies after Windows 8.1.** Use `ntdll!RtlGetVersion`,
   resolved dynamically.
7. **Disk descriptor strings are offsets** into the buffer and become invalid
   after `free`.
8. **Chinese output.** Changing the console code page affects other programs;
   convert to UTF-16 and call `WriteConsoleW`.
9. **The clipboard needs two formats.** Publish `CF_UNICODETEXT` and `CF_TEXT`
   on Windows, and give the clipboard a moment before exiting.
11. **The GUI avoids comctl32 v6.** Depending on it requires declaring it in
    the manifest, which XP lacks; the window would then fall back to the
    Windows 95 widget look. Hand-drawn with double buffering instead.
12. **Link widths must be measured, never guessed.** An earlier revision drew
    the URL in a fixed-width rect and `d.5300.cn` came out as `d?5300.cn`.
    `GetTextExtentPoint32W` per text run, separate rects for label and URL.
13. **`wWinMain` needs `-municode`**, otherwise the linker looks for
    `WinMain@16` and fails.
14. **`Ctrl+C` needs a `GetKeyState` check** in `WM_KEYDOWN`; testing only the
    virtual key code makes a plain `C` press trigger the copy.
10. **The Linux `carrier` file** returns `EINVAL` when the interface is down —
    treat it as "not connected", not an error.

## Links

- GitHub: <https://github.com/dengcao/dcGetter>
- Gitee: <https://gitee.com/dengzhenhua/dcGetter>
- Website: <http://d.5300.cn>

## License

[MIT](LICENSE) © 2026 [dengzhenhua](http://d.5300.cn)
