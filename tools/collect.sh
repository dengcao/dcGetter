#!/bin/sh
# =====================================================================
#  dcGetter - 内网批量采集脚本 (Linux / 统信 UOS / 麒麟)
#
#  用法:
#     ./collect.sh                  输出到当前目录
#     ./collect.sh /mnt/share/asset 输出到共享目录
#
#  每台机器生成一个 <主机名>.txt
# =====================================================================
set -u

OUTDIR="${1:-$(pwd)}"
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

# 挑选与本机架构匹配的二进制
ARCH=$(uname -m)
case "$ARCH" in
    x86_64|amd64)   BIN="$DIR/dcGetter-linux-amd64" ;;
    aarch64|arm64)  BIN="$DIR/dcGetter-linux-arm64" ;;
    mips64)         BIN="$DIR/dcGetter-linux-mips64el" ;;
    loongarch64)    BIN="$DIR/dcGetter-linux-loongarch64" ;;
    *)              BIN="$DIR/dcGetter" ;;
esac

if [ ! -x "$BIN" ]; then
    echo "[错误] 找不到可执行文件: $BIN" >&2
    echo "       请把对应的 dcGetter-linux-* 与脚本放在同一目录, 并 chmod +x" >&2
    exit 1
fi

HOST=$("$BIN" -k host 2>/dev/null)
[ -n "$HOST" ] || HOST="unknown"

TARGET="$OUTDIR/$HOST.txt"

if "$BIN" -c -o "$TARGET"; then
    echo "[完成] $HOST  ->  $TARGET"
else
    echo "[失败] 无法写入 $TARGET" >&2
    exit 1
fi
