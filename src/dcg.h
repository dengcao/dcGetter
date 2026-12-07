/*
 * dcGetter - collect local hardware identity (IP / MAC / disk serial)
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#ifndef DCG_H
#define DCG_H

#include <stddef.h>
#include <stdio.h>

#define DCG_NAME    "dcGetter"
#define DCG_VERSION "1.0.0"
#define DCG_HOME    "http://d.5300.cn"

#define MAX_NICS   32
#define MAX_DISKS  32
#define MAX_ADDR   6

/*
 * printf conversion for 64-bit unsigned.
 *
 * The msvcrt.dll shipped with Windows XP predates C99 and only understands
 * the Microsoft-specific "%I64u".  mingw-w64 normally hides that behind an
 * ANSI stdio wrapper, but we disable the wrapper (see the build flags) so
 * that what the compiler checks is exactly what msvcrt executes.
 */
#if defined(_WIN32)
#define DCG_U64 "%I64u"
#else
#define DCG_U64 "%llu"
#endif

/* nic flags */
#define NIC_UP        0x01u
#define NIC_LOOPBACK  0x02u
#define NIC_WIRELESS  0x04u
#define NIC_VIRTUAL   0x08u
#define NIC_NO_MAC    0x10u

typedef struct {
    char     name[64];              /* interface name / adapter GUID      */
    char     desc[192];             /* friendly name / description        */
    char     kind[32];              /* media kind text                    */
    char     mac[32];               /* XX-XX-XX-XX-XX-XX                  */
    int      n4;
    char     ipv4[MAX_ADDR][48];
    int      n6;
    char     ipv6[MAX_ADDR][64];
    unsigned flags;
} nic_t;

typedef struct {
    char     dev[64];               /* PHYSICALDRIVE0 / /dev/sda          */
    char     model[96];
    char     serial[96];
    char     bus[32];
    unsigned long long bytes;
    int      serial_from_volume;    /* 1 = volume serial fallback         */
} disk_t;

typedef struct {
    char host[128];
    char os[128];
    char arch[16];
    char generated[24];
    char machine_id[32];            /* short id, group formatted          */
    char machine_id_full[72];       /* full sha-256 hex                   */
    char wan_ip[64];                /* public IP, empty when offline      */
    int  nic_count;
    nic_t  nics[MAX_NICS];
    int  disk_count;
    disk_t disks[MAX_DISKS];
} info_t;

/* ---- string helpers (dcg_util.c) -------------------------------------- */
void   dcg_trim(char *s);
void   dcg_upper(char *s);
size_t dcg_copy(char *dst, size_t dstsz, const char *src);
void   dcg_append(char *dst, size_t dstsz, const char *src);
void   dcg_normalize_key(char *dst, size_t dstsz, const char *src);
void   dcg_human_size(unsigned long long bytes, char *out, size_t outsz);
void   dcg_now_string(char *buf, size_t n);
void   dcg_sha256_hex(const void *data, size_t len, char *out /* 65 */);
void   dcg_machine_id(info_t *info);

/* ---- report rendering (dcg_report.c) -------------------------------- */
typedef struct {
    char  *data;
    size_t len;
    size_t cap;
    int    oom;
} sbuf_t;

void   sbuf_init(sbuf_t *b);
void   sbuf_free(sbuf_t *b);
void   sbuf_puts(sbuf_t *b, const char *s);
void   sbuf_printf(sbuf_t *b, const char *fmt, ...);

void   render_help(sbuf_t *b);
void   render_text(sbuf_t *b, const info_t *info, int quiet, int show_v6);
void   render_kv(sbuf_t *b, const info_t *info);
void   render_json(sbuf_t *b, const info_t *info, int show_v6);
int    render_one(sbuf_t *b, const info_t *info, const char *key);

/* ---- output layer (dcg_util.c) --------------------------------------- */
#define DCG_OUT_AUTO 0          /* console -> wide API, file -> UTF-8    */
#define DCG_OUT_UTF8 1          /* always UTF-8 bytes                    */
#define DCG_OUT_GBK  2          /* always GB18030 bytes (legacy .bat)     */

void   dcg_out_init(FILE *fp, int mode);
void   dcg_out(const char *utf8);
void   dcg_outf(const char *fmt, ...);
void   dcg_flush(void);

/* ---- platform back end (dcg_win32.c / dcg_linux.c) -------------------- */
int    plat_collect(info_t *info);

/* Copy UTF-8 text to the system clipboard. Returns 1 on success. */
int    plat_clipboard_put(const char *utf8);

/* ---- public IP lookup (dcg_wan.c) ------------------------------------ */
/*
 * The ONLY function in the program that opens a network connection.
 * Returns 1 and fills out with a dotted quad, or 0 when unreachable - which
 * on an air-gapped machine is the expected result, not an error.
 */
int    dcg_wan_ip(char *out, size_t outsz, int timeout_ms);

/* 1 when the machine appears to have a route to the internet. */
int    dcg_wan_available(void);

#endif /* DCG_H */
