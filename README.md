<div align="center">

# dcGetter

**一键获取本机的 IP 地址 / 网卡 MAC / 硬盘序列号，并直接复制到剪贴板**

图形界面 + 命令行双版本 · 单文件 · 免安装 · **完全离线** · 不联网 · 不写注册表

<img src="docs/screenshot.png" width="560" alt="dcGetter 图形界面">

Windows XP / 7 / 8 / 10 / 11 · 统信 UOS · 麒麟 · 中标麒麟 · 通用 Linux

[![Release](https://img.shields.io/badge/release-v1.0.0-blue)](https://github.com/dengcao/dcGetter/releases)
[![Platform](https://img.shields.io/badge/platform-Windows%20%7C%20Linux-lightgrey)]()
[![Offline](https://img.shields.io/badge/network-none-success)]()
[![License](https://img.shields.io/badge/license-MIT-green)](LICENSE)

[简体中文](README.md) · [English](README.en.md)

</div>

---

## 这是什么

`dcGetter` 是一个**只有一个可执行文件**的小工具，用来读取本机的三项硬件标识：

| 项目 | 说明 |
| --- | --- |
| **内网 IP** | 当前主用网卡的局域网地址 |
| **外网 IP** | 出口公网地址，**仅在能上网时自动获取**；离线时只显示内网 IP |
| **网卡 MAC** | **列出全部物理网卡**，每块带各自的 MAC、名称和内网 IP |
| **硬盘序列号** | **列出全部硬盘**，每块带各自的序列号、型号、总线和容量 |

这三个值是**软件授权、设备绑定、资产盘点、运维登记**场景里最常用的
"机器指纹"。dcGetter 把它们一次取全，还额外给出一个由这三者派生的
**稳定机器码**，可直接作为授权文件的比对依据。

**双击就能用，复制也不用选：**

```text
双击 dcGetter.exe  ->  压缩包解压即用，信息出现在屏幕上
再执行 dcGetter.exe -y  ->  内容已在剪贴板，Ctrl+V 粘到工单里
```

## 为内网离线环境设计

这个工具从第一行代码起就是**按离线内网场景**写的，不是事后打补丁：

| 关注点 | dcGetter 的做法 |
| --- | --- |
| **默认不联网** | 命令行版不加 `--wan` 时没有任何连接代码执行。`ws2_32` 只用来读网卡地址，不建 socket。 |
| **无外部依赖** | 单个 exe / 单个 ELF 文件，不装运行库、不装框架、不装 Python。Windows 版只依赖 XP 就有的 `msvcrt.dll`。 |
| **静态链接** | Linux 版链接 musl，`ldd` 显示 "not a dynamic executable"，拷到任何发行版都能跑。 |
| **不写系统** | 不写注册表、不改系统设置、不留临时文件、不需要管理员权限（读不到序列号时自动降级）。 |
| **一键复制** | `-y` 把结果放进剪贴板，不用手工选中文本 —— 内网环境里往往无法上传截图或文件。 |
| **可离线传输** | `-o info.txt` 直接落盘成 UTF-8 文本，适合通过内网文件服务器、U 盘或堡垒机批量收集。 |

> **Linux 剪贴板说明**：Linux 的剪贴板需要桌面环境的辅助程序。程序会依次尝试
> `wl-copy`（Wayland）、`xclip`、`xsel`、KDE `klipper`，这些都是 UOS / 麒麟
> 桌面版**默认自带**的。纯命令行服务器没有剪贴板，此时用 `-o` 输出到文件。
> 详见 [离线部署](#离线部署)。

## 特性

- **一个 exe 覆盖 XP 到 11**。PE 子系统版本锁在 5.01，**并且只链接 `msvcrt.dll`**，
  不引入通用 C 运行库（UCRT 是 Win10 才有的组件，带上它 XP 就起不来）。
  `make check` 会自动校验这两点。
- **国产系统原生支持**。统信 UOS、麒麟（含中标麒麟、银河麒麟）及通用 Linux
  全部直接读 `/sys` 和 `/proc`，不依赖 `lshw`、`dmidecode`、`udev`、`dbus`。
- **中文永远不会乱码**。内部统一 UTF-8，Windows 上直接走 `WriteConsoleW`，
  **不需要** `chcp 65001`，老的代码页 936 控制台也能正常显示；
  重定向到文件时按 UTF-8 写出；需要 GBK 时加 `-g`。
- **机器码稳定**。主机名 + 首选物理网卡 MAC + 首块硬盘序列号做 SHA-256，
  输出 `XXXX-XXXX-XXXX-XXXX` 短码和完整 64 位十六进制长码。
  换 IP、换网线、加装第二块硬盘都不会变。
- **多种输出格式**。人类可读报表、JSON、`key=value`、单项取值。

## 快速开始

### Windows 图形版（推荐给最终用户）

1. 到 [Releases](https://github.com/dengcao/dcGetter/releases) 下载
   `dcGetter-gui.exe`。
2. 双击运行，四块卡片直接显示结果：

   | 卡片 | 内容 |
   | --- | --- |
   | 内网 IP 地址 | 主用网卡的局域网地址 |
   | 外网 IP 地址 | 公网出口地址，离线时显示"未连接互联网" |
   | 网卡 | **所有网卡逐行列出**：MAC、网卡名、该网卡的 IP |
   | 硬盘序列号 | **所有硬盘逐行列出**：序列号、型号、总线、容量 |

   - 内容超出窗口时，**右侧出现滚动条**，可用滚轮、拖动滑块或 ↑↓ / PgUp / PgDn / Home / End 滚动；
   - 行距固定宽松（不会因为屏幕小而压缩重叠），小屏幕笔记本上也只是滚动，不会挤在一起；
   - 每张卡片右侧的 **复制** 按钮只复制那一张卡片的内容；
   - 底部 **复制全部** 复制一份完整报告（含全部网卡明细和机器码）；
   - **刷新** 重新采集，**另存为** 导出 UTF-8 文本；
   - **设置** 面板可切换界面语言、查看联网状态；
   - **EN / 中文** 一键切换界面语言，**无需重启**；
   - 快捷键：`Ctrl+C` 复制全部，`F5` 刷新，`Esc` 退出 / 关闭设置；
   - 底部的 **官网**、**GitHub**、**Gitee** 三个链接都可直接点击打开。

窗口是用 Win32 API 自绘的，**不依赖 comctl32 v6 主题**，所以从 XP 到 11
外观完全一致，不会在老系统上退化成灰色方块按钮。卡片区是一个自绘的滚动
视口：行高始终是舒适的固定值，装不下时滚动，而不是把行压扁。

### 中英文界面

界面内置简体中文和英文两套文案，点右下角的 **EN** / **中文** 即时切换，
不需要重启。系统采集到的内容（网卡名、操作系统名）保持原样：Windows 本身
已经本地化过这些字符串，再翻译一遍反而和 `ipconfig` 的输出对不上。

### 离线 / 联网的自动行为

这是设计上的核心约定：

| 网络状态 | 行为 |
| --- | --- |
| **能上网** | 内网 IP 照常显示，同时后台线程查询外网 IP，**不阻塞界面** |
| **不能上网** | 只显示内网 IP；外网卡片明确标注"未连接互联网"，不报错 |

判断用 `InternetGetConnectedState`，只要能上网就在后台查，查不到也不影响
其他信息。**命令行版默认完全不联网**，必须显式加 `--wan` 才会查外网 ——
这样在气隙机器上可以确定它一个包都没发。

### Windows 命令行版

| 用途 | 文件 |
| --- | --- |
| 人工双击查看 | `dcGetter-gui.exe` |
| 脚本 / 批处理调用 | `dcGetter.exe` |

```bat
:: 命令行版想省事就建个快捷方式，目标填：
dcGetter.exe -y
```

> **想让硬盘序列号一定读得出来？** 硬盘的 `STORAGE_DEVICE_DESCRIPTOR`
> 在部分系统上需要管理员权限。右键 →「以管理员身份运行」即可。
> 普通权限下不会报错，会自动退回读取卷序列号并标注 `(卷序列号)`。

### 统信 UOS / 麒麟 / Linux

```bash
chmod +x dcGetter-linux-amd64
./dcGetter-linux-amd64          # 看报表
./dcGetter-linux-amd64 -y       # 看完顺手复制
```

## 输出示例

### 默认报表

```text
dcGetter 1.0.0  本机信息
========================================
主机名   : DESKTOP-8H2K9LM
操作系统 : Windows 11 (build 22631)
架构     : x64
采集时间 : 2026-12-07 10:28:01

【IP 地址】
  [0] Intel(R) Ethernet Connection I219-V  (有线, 已连接)
      MAC : 8C-16-45-2A-7B-D1
      IPv4: 192.168.1.23
      IPv6: 2408:8207:1234:5678::1
  [1] Intel(R) Wi-Fi 6 AX201 160MHz  (无线, 未连接)
      MAC : 3C-58-C2-11-9F-04

【硬盘序列号】
  [0] PhysicalDrive0  WDC WD10EZEX-08WN4A0  SATA
      序列号: WD-WCC6Y3KL9P2R
      容量  : 931.5 GB

【本机标识】
  ID   : 4A7F-2C91-B3D8-6E05
  ID64 : 4A7F2C91B3D86E05A1C4F7E29B0D3856C7A1E4F0B92D6C8A3E517F4D0B96C2A8
```

### 复制到剪贴板

```bash
$ dcGetter -y -q
dcGetter 1.0.0  本机信息
========================================
【IP 地址】
IP   : 192.168.1.23
      IPv6: 2408:8207:1234:5678::1

[已复制到剪贴板] 146 字符
```

粘贴出来就是这段文本，可以直接发到 IM、填进工单、贴进 Excel。

### JSON（给上层系统解析）

```json
{
  "name": "dcGetter",
  "version": "1.0.0",
  "host": "DESKTOP-8H2K9LM",
  "os": "Windows 11 (build 22631)",
  "arch": "x64",
  "machine_id": "4A7F-2C91-B3D8-6E05",
  "nics": [
    {
      "name": "Intel(R) Ethernet Connection I219-V",
      "mac": "8C-16-45-2A-7B-D1",
      "up": true,
      "virtual": false,
      "ipv4": ["192.168.1.23"],
      "ipv6": ["2408:8207:1234:5678::1"]
    }
  ],
  "disks": [
    {
      "device": "PhysicalDrive0",
      "model": "WDC WD10EZEX-08WN4A0",
      "serial": "WD-WCC6Y3KL9P2R",
      "bus": "SATA",
      "bytes": 1000204886016,
      "serial_from_volume": false
    }
  ],
  "primary": {
    "ip": "192.168.1.23",
    "mac": "8C-16-45-2A-7B-D1",
    "disk_serial": "WD-WCC6Y3KL9P2R"
  }
}
```

## 命令行选项

| 参数 | 长参数 | 说明 |
| --- | --- | --- |
| `-h` | `--help` | 显示帮助 |
| `-V` | `--version` | 显示版本 |
| **`-y`** | **`--copy` / `--clip`** | **把结果复制到系统剪贴板** |
| **`-w`** | **`--wan`** | **查询外网 IP（唯一的联网操作，默认关闭）** |
| `-q` | `--quiet` | 只输出 IP / MAC / 硬盘序列号三项 |
| `-j` | `--json` | 输出 JSON（UTF-8，无 BOM） |
| `-c` | `--csv` / `--kv` | 输出 `key=value` 列表 |
| `-m` | `--machine-id` | 只输出机器码 |
| `-k` | `--key NAME` | 只输出一项：`ip` `wan` `mac` `disk` `host` `os` `arch` `id` |
| `-4` | `--no-ipv6` | 不输出 IPv6 |
| `-g` | `--gbk` | 强制 GBK 输出（兼容旧版 cmd / 老式管道） |
| `-o` | `--output FILE` | 结果写入文件（UTF-8） |

复制可以和任何输出格式组合：

```bash
dcGetter --wan                # 报表 + 外网 IP
dcGetter -k wan --wan         # 只取外网 IP
dcGetter -y                  # 报表复制走
dcGetter -y -q               # 只复制三项关键信息，适合发给客服
dcGetter -y -j               # JSON 复制走，适合粘进接口调试工具
dcGetter -y -k mac           # 只复制 MAC
```

在脚本里取值：

```bash
MAC=$(dcGetter -k mac)
ID=$(dcGetter -k id)
dcGetter -o /var/log/machine-info.txt   # 落盘，不需要剪贴板
```

```bat
@echo off
for /f %%i in ('dcGetter.exe -k mac') do set MAC=%%i
echo MAC = %MAC%
```

PowerShell：

```powershell
$info = dcGetter.exe -j | ConvertFrom-Json
$info.primary.mac
$info.machine_id
```

## 离线部署

内网机器通常不能 `apt install`、不能连外网、也没有管理员权限装软件。
下面是几种实际可用的落地方式。

### 方式一：直接拷贝二进制（推荐）

```bash
# 在有网机器上下载对应架构的静态二进制
# 拷进内网后：
chmod +x dcGetter-linux-amd64
./dcGetter-linux-amd64 -o /tmp/info.txt
```

Linux 版是静态链接的，**不依赖 glibc 版本、不需要任何 .so**，
`ldd` 会告诉你 "not a dynamic executable"。这是内网环境最省事的路径。

### 方式二：批量收集上报

在每台机器上跑一次，把结果写到共享目录：

```bat
:: Windows，放到开机脚本或运维工具里
dcGetter.exe -c -o "\\fileserver\asset\%COMPUTERNAME%.txt"
```

```bash
# Linux，配合 pdsh / ansible 之类已有的运维通道
dcGetter-linux-amd64 -c -o /var/tmp/info-$(hostname).txt
```

输出是纯文本 `key=value`，用 Excel 或脚本二次处理都很方便。

### 方式三：剪贴板不可用时

Linux 纯命令行（无桌面环境）或 SSH 会话里没有剪贴板概念。
此时 `-y` 会明确告诉你失败原因，并建议改用 `-o`：

```text
[复制失败] 未找到剪贴板工具 (xclip / xsel / wl-copy)
           请安装其中一个，或用 -o 输出到文件
```

如果内网允许从离线包安装，`xclip` 的 deb / rpm 都只有几十 KB，
UOS 和麒麟的安装镜像里一般都有。桌面上装了它，`-y` 就能用。

## 关于"读不到硬盘序列号"

这是最常见的问题，原因通常是权限和硬件本身，而不是程序 bug：

| 现象 | 原因 | 处理 |
| --- | --- | --- |
| 显示 `(卷序列号)` | 没有管理员权限，`IOCTL_STORAGE_QUERY_PROPERTY` 被拒 | 以管理员身份运行 |
| 序列号是空 | USB 硬盘盒 / RAID 卡没有把 ATA 序列号透传给系统 | 换直连 SATA/NVMe，或用 `smartctl -i` 确认 |
| 一整块硬盘没列出来 | 虚拟磁盘、iSCSI、部分加密盘不响应查询 | 属正常现象，跳过 |
| 序列号全 0 | 少数 OEM 硬盘的固件没写序列号 | 只能以卷序列号或机器码作为替代 |

Linux 下没有权限问题，`/sys/block/*/device/serial` 是全局可读的。

## 支持的平台

| 平台 | 版本 | 架构 | 产物 |
| --- | --- | --- | --- |
| Windows | XP SP3 / Vista / 7 / 8 / 8.1 / 10 / 11 / Server 2003-2022 | x86 | `dcGetter.exe` |
| Windows | 7 及以上 | x64 | `dcGetter-x64.exe` |
| 统信 UOS | 20 / 21 / 家庭版 / 服务器版 | amd64 arm64 mips64el loongarch64 | `dcGetter-linux-*` |
| 麒麟 | 银河麒麟 V10 / 中标麒麟 V7 | amd64 arm64 mips64el loongarch64 | `dcGetter-linux-*` |
| 其他 Linux | 任意 glibc 2.17+ 或 musl 发行版 | 同上 | `dcGetter-linux-*` |

> **所有 Linux 产物都是静态链接的**（`ldd` 显示 "not a dynamic executable"），
> 不依赖 glibc 版本，可任意拷贝到内网机器运行。

> `dcGetter.exe` 在 64 位系统上以 WOW64 运行，采集到的 IP、MAC、硬盘序列号
> 与 64 位版本完全一致。只有要在纯 64 位 PE 环境里跑时才需要 `dcGetter-x64.exe`。

## 从源码构建

需要 C99 编译器。

```bash
make windows       # dist/dcGetter.exe + dcGetter-gui.exe   32 位, XP..11
make windows64     # dist/dcGetter-x64.exe
make linux         # dist/dcGetter           本机架构
make cross         # dist/dcGetter-linux-*   amd64/arm64/mips64el/loongarch64
make check         # 校验 PE 头: 子系统 5.1 + 只导入 msvcrt
make dist          # 全部产物 + SHA256SUMS
```

### 32 位 Windows 必须用 msvcrt 工具链

这是整个项目最关键的一条构建约束：

```bash
# zig 自带的 mingw 用的是 UCRT，编出来的 exe 在 XP 上直接报
# "不是有效的 Win32 应用程序"，因为 UCRT 是 Win10 才有的组件。
# 必须用为 msvcrt 构建的 i686 mingw-w64：
i686-w64-mingw32-gcc -O2 -std=c99 -D__USE_MINGW_ANSI_STDIO=0 \
    -D_WIN32_WINNT=0x0600 -o dcGetter.exe \
    src/main.c src/dcg_util.c src/dcg_report.c src/dcg_win32.c \
    -lws2_32 -liphlpapi -lole32 \
    -Wl,--major-subsystem-version,5 -Wl,--minor-subsystem-version,1 \
    -static-libgcc
```

`-D__USE_MINGW_ANSI_STDIO=0` 也是必要的：不关掉 mingw 的 ANSI stdio 包装层，
`%I64u` 之类的格式串在运行时会与真正的 msvcrt 语义错位。

用 `make check` 或直接跑检查脚本确认：

```bash
python tools/pe_check.py dist/dcGetter.exe
```

```text
subsystem ver   : 5.1   <-- XP is 5.1
imports         : IPHLPAPI.DLL, KERNEL32.dll, msvcrt.dll, USER32.dll
note  : links msvcrt.dll (XP compatible)
RESULT          : OK - loadable on Windows XP .. 11
```

只要导入表里出现 `api-ms-win-crt-*.dll`，这个 exe 在 XP 上就一定起不来。

Linux 端：

```bash
gcc -O2 -std=c99 -o dcGetter src/main.c src/dcg_util.c src/dcg_report.c src/dcg_linux.c

# 静态 + 跨架构
zig cc -target x86_64-linux-musl   -o dcGetter-linux-amd64      src/*.c
zig cc -target aarch64-linux-musl  -o dcGetter-linux-arm64      src/*.c
# mips64el 必须用 muslabi64: gnuabi64 会动态链接到 /lib64/ld.so.1,
# 龙芯上的麒麟/UOS 大多没有这个路径, 拷过去直接起不来。
zig cc -target mips64el-linux-muslabi64 -o dcGetter-linux-mips64el src/*.c
zig cc -target loongarch64-linux-musl  -o dcGetter-linux-loongarch64 src/*.c
```

## 项目结构

```text
dcGetter/
├── src/
│   ├── dcg.h            公共类型与接口
│   ├── main.c           命令行解析 + 输出调度 + 剪贴板
│   ├── dcg_report.c     报表 / JSON / KV 渲染（写入内存缓冲）
│   ├── dcg_util.c       字符串、SHA-256、UTF-8 输出层
│   ├── dcg_win32.c      Windows 后端 (XP..11) + 剪贴板
│   ├── dcg_linux.c      Linux 后端 (UOS / 麒麟 / 通用) + 剪贴板
│   └── dcg_gui.c        Windows 图形界面 (纯 Win32 + GDI 自绘)
├── windows/
│   ├── dcGetter.rc      版本资源
│   └── dcGetter.manifest 清单 (asInvoker + DPI)
├── docs/
│   └── screenshot.png   界面截图
├── tools/
│   ├── pe_check.py      PE 兼容性自检 (子系统版本 + 导入表)
│   ├── collect.bat/.sh  内网批量采集脚本
│   ├── shot.py          截取窗口 (开发调试用)
│   └── uiclick.py       模拟鼠标点击 (开发调试用)
├── Makefile
└── README.md
```

报告先渲染进内存缓冲，再一次性写屏幕/文件/剪贴板，所以复制的内容
和屏幕上的内容**逐字节一致**，不会出现"复制少了最后一行"这种事。

## 实现要点

踩过的坑，记下来避免重复：

1. **通用 C 运行库（UCRT）会杀死 XP 兼容性**。`api-ms-win-crt-*` 是 Win10 组件，
   导入它等于放弃 XP。必须链接 `msvcrt.dll`，并且关掉 mingw 的 ANSI stdio 包装。
2. **老 msvcrt 不支持 `vsnprintf(NULL, 0, ...)`**。用两遍式算长度会直接段错误。
   改成先格式化进栈缓冲，溢出才扩容。
3. **`GetAdaptersAddresses` 在 XP 上不可用，且结构体 ABI 不同**。XP 里
   `PhysicalAddress` 是内联数组，Vista 起变成指针。程序按运行期主版本号分流，
   XP 只走 `GetAdaptersInfo`。
4. **函数指针签名写错会静默破坏栈**。`GetAdaptersAddresses` 是 5 个参数
   （`Family, Flags, Reserved, AdapterAddresses, SizePointer`），
   我最初按 6 个写，`-O0` 侥幸能跑，`-O2` 立刻段错误 —— 因为调用约定把
   第 6 个参数压栈后没有出栈，返回地址错位。这类 bug 只在优化后暴露。
5. **PE 子系统版本**。默认链接出来是 6.0，XP 会拒绝加载。
   必须显式指定 5.1。
6. **`GetVersionEx` 在 Win8.1 之后被版本谎言化**。改用
   `ntdll!RtlGetVersion`，`GetProcAddress` 动态取，取不到再退回老 API。
7. **硬盘描述符里的字符串是偏移量**。`STORAGE_DEVICE_DESCRIPTOR` 的
   `SerialNumberOffset` 相对缓冲区头部，缓冲区释放后失效，必须提前拷出。
8. **中文输出**。不要改控制台代码页（会影响用户其他程序），
   直接转 UTF-16 后 `WriteConsoleW`，最稳。
9. **剪贴板需要双格式**。Windows 上同时写 `CF_UNICODETEXT` 和 `CF_TEXT`，
   前者给现代程序，后者给 XP 时代的 ANSI 程序。另外控制台进程退出后
   剪贴板可能被清空，所以复制后稍等片刻再退出。
10. **Linux 网卡的 `carrier` 文件**。接口 down 时读它返回 `EINVAL`，
    要当成"未连接"，不是错误。
11. **GUI 不用 comctl32 v6**。用了它就得在清单里声明依赖，而 XP 上没有该
    版本，窗口会退化成 Win95 风格。全部自绘 + 双缓冲，XP 到 11 观感一致，
    也不会因鼠标移动闪烁。
12. **链接的宽高必须实测**。最初我用一个固定宽度画 URL，结果
    `d.5300.cn` 被截断成 `d?5300.cn`。改为 `GetTextExtentPoint32W` 逐段
    测量、标签和网址各用一个矩形，才彻底正确。
13. **`wWinMain` 需要 `-municode`**。否则链接器找的是 `WinMain@16`，
    报 undefined reference。
14. **快捷键要检查 `GetKeyState`**。`WM_KEYDOWN` 的 `Ctrl+C` 不能只看
    虚拟键码，否则单独按 C 也会触发复制。

## 常见问题

**Q：会不会联网上传我的信息？**
不会。程序里没有任何 `connect()` / `send()` 调用（`ws2_32` 只用来读网卡地址）。
断网运行结果完全一样，可以自己拔网线验证。

**Q：`-y` 复制之后粘不出来？**
Windows 上请确认程序正常退出（双击运行时它会在复制完成后停一下等回车）。
Linux 上先确认桌面有 `xclip` / `xsel` / `wl-copy`；纯命令行没有剪贴板，用 `-o`。

**Q：为什么 MAC 地址和 `ipconfig /all` 里的不一样？**
dcGetter 优先选**已连接的有线物理网卡**。`ipconfig` 会把所有适配器
（含虚拟网卡、蓝牙 PAN、VPN）都列出来，顺序也不固定。
用 `-j` 可以看到完整列表，第 0 项就是程序选出的主网卡。

**Q：机器码换了电脑还是同一个？**
不会。机器码基于主机名 + MAC + 硬盘序列号的 SHA-256。
但如果你**同时**改了主机名、换了主板网卡、换了系统盘，
那它就是一台"新机器"——这正是授权场景期望的行为。

**Q：能静默运行吗？**
可以。用 `-j`、`-c`、`-o`、`-y` 时都不会等待回车，适合批处理。
只有**双击**（自己独占控制台）时才在结尾停一下等回车。

**Q：XP 上跑中文会乱码吗？**
不会。程序内部是 UTF-8，输出时转 UTF-16 交给 `WriteConsoleW`，
和系统代码页无关。重定向到文件时写的是 UTF-8，
用支持 UTF-8 的编辑器打开（记事本在 Win10 1903 之后默认支持）。

## 相关项目

- GitHub：<https://github.com/dengcao/dcGetter>
- Gitee：<https://gitee.com/dengzhenhua/dcGetter>
- 官方网站：<http://d.5300.cn>

## 许可证

[MIT](LICENSE) © 2026 [dengzhenhua](http://d.5300.cn)

可自由用于商业项目，保留版权声明即可。
