/*
 * dcGetter - string helpers, SHA-256 and console output layer.
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#include "dcg.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

/* ------------------------------------------------------------------ */
/* string helpers                                                      */
/* ------------------------------------------------------------------ */

void dcg_trim(char *s)
{
    char  *p;
    char  *q;
    size_t n;

    if (!s) return;
    n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t' ||
                 s[n - 1] == '\r' || s[n - 1] == '\n' ||
                 s[n - 1] == '"'))
        s[--n] = '\0';
    p = s;
    while (*p == ' ' || *p == '\t' || *p == '"') p++;
    if (p != s) {
        q = s;
        while ((*q++ = *p++) != '\0') { }
    }
}

void dcg_upper(char *s)
{
    if (!s) return;
    for (; *s; s++) *s = (char)toupper((unsigned char)*s);
}

size_t dcg_copy(char *dst, size_t dstsz, const char *src)
{
    size_t n;

    if (!dst || dstsz == 0) return 0;
    if (!src) src = "";
    n = strlen(src);
    if (n >= dstsz) n = dstsz - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
    return n;
}

void dcg_append(char *dst, size_t dstsz, const char *src)
{
    size_t have;

    if (!dst || dstsz == 0 || !src) return;
    have = strlen(dst);
    if (have + 1 < dstsz) dcg_copy(dst + have, dstsz - have, src);
}

/* Lower-case, keep [0-9a-z] only — used to build the machine id. */
void dcg_normalize_key(char *dst, size_t dstsz, const char *src)
{
    size_t w = 0;

    if (!dst || dstsz == 0) return;
    dst[0] = '\0';
    if (!src) return;
    for (; *src && w + 1 < dstsz; src++) {
        unsigned char c = (unsigned char)*src;
        if (isalnum(c)) dst[w++] = (char)tolower(c);
    }
    dst[w] = '\0';
}

void dcg_human_size(unsigned long long bytes, char *out, size_t outsz)
{
    static const char *unit[] = { "B", "KB", "MB", "GB", "TB", "PB" };
    double v = (double)bytes;
    int i = 0;

    while (v >= 1024.0 && i < 5) {
        v /= 1024.0;
        i++;
    }
    if (i == 0)
        snprintf(out, outsz, DCG_U64 " %s", bytes, unit[i]);
    else
        snprintf(out, outsz, "%.1f %s", v, unit[i]);
}

void dcg_now_string(char *buf, size_t n)
{
    time_t t = time(NULL);
    struct tm *tmv = localtime(&t);

    if (!tmv) {
        dcg_copy(buf, n, "");
        return;
    }
    snprintf(buf, n, "%04d-%02d-%02d %02d:%02d:%02d",
             tmv->tm_year + 1900, tmv->tm_mon + 1, tmv->tm_mday,
             tmv->tm_hour, tmv->tm_min, tmv->tm_sec);
}

/* ------------------------------------------------------------------ */
/* SHA-256 (FIPS 180-4)                                                */
/* ------------------------------------------------------------------ */

typedef struct {
    unsigned int h[8];
    unsigned char buf[64];
    size_t used;
    unsigned long long total;
} sha256_t;

static const unsigned int sha_k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

#define ROR32(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha256_block(sha256_t *c, const unsigned char *p)
{
    unsigned int w[64];
    unsigned int a, b, cc, d, e, f, g, h, t1, t2, s0, s1;
    int i;

    for (i = 0; i < 16; i++)
        w[i] = ((unsigned int)p[i * 4] << 24) |
               ((unsigned int)p[i * 4 + 1] << 16) |
               ((unsigned int)p[i * 4 + 2] << 8) |
               ((unsigned int)p[i * 4 + 3]);
    for (i = 16; i < 64; i++) {
        s0 = ROR32(w[i - 15], 7) ^ ROR32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        s1 = ROR32(w[i - 2], 17) ^ ROR32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }

    a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3];
    e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];

    for (i = 0; i < 64; i++) {
        s1 = ROR32(e, 6) ^ ROR32(e, 11) ^ ROR32(e, 25);
        t1 = h + s1 + ((e & f) ^ ((~e) & g)) + sha_k[i] + w[i];
        s0 = ROR32(a, 2) ^ ROR32(a, 13) ^ ROR32(a, 22);
        t2 = s0 + ((a & b) ^ (a & cc) ^ (b & cc));
        h = g; g = f; f = e; e = d + t1;
        d = cc; cc = b; b = a; a = t1 + t2;
    }

    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d;
    c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void sha256_update(sha256_t *c, const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;

    c->total += (unsigned long long)len;
    if (c->used) {
        size_t need = 64 - c->used;
        if (need > len) need = len;
        memcpy(c->buf + c->used, p, need);
        c->used += need;
        p += need;
        len -= need;
        if (c->used == 64) {
            sha256_block(c, c->buf);
            c->used = 0;
        }
    }
    while (len >= 64) {
        sha256_block(c, p);
        p += 64;
        len -= 64;
    }
    if (len) {
        memcpy(c->buf, p, len);
        c->used = len;
    }
}

void dcg_sha256_hex(const void *data, size_t len, char *out)
{
    static const char hex[] = "0123456789abcdef";
    sha256_t c;
    unsigned char pad[72];
    unsigned long long bits;
    size_t padlen, i;

    c.h[0] = 0x6a09e667u; c.h[1] = 0xbb67ae85u;
    c.h[2] = 0x3c6ef372u; c.h[3] = 0xa54ff53au;
    c.h[4] = 0x510e527fu; c.h[5] = 0x9b05688cu;
    c.h[6] = 0x1f83d9abu; c.h[7] = 0x5be0cd19u;
    c.used = 0;
    c.total = 0;

    sha256_update(&c, data, len);

    bits = c.total * 8ull;
    padlen = (c.used < 56) ? (56 - c.used) : (120 - c.used);
    memset(pad, 0, sizeof(pad));
    pad[0] = 0x80;
    for (i = 0; i < 8; i++)
        pad[padlen + i] = (unsigned char)((bits >> (56 - i * 8)) & 0xff);
    sha256_update(&c, pad, padlen + 8);

    for (i = 0; i < 8; i++) {
        out[i * 8 + 0] = hex[(c.h[i] >> 28) & 0xf];
        out[i * 8 + 1] = hex[(c.h[i] >> 24) & 0xf];
        out[i * 8 + 2] = hex[(c.h[i] >> 20) & 0xf];
        out[i * 8 + 3] = hex[(c.h[i] >> 16) & 0xf];
        out[i * 8 + 4] = hex[(c.h[i] >> 12) & 0xf];
        out[i * 8 + 5] = hex[(c.h[i] >> 8) & 0xf];
        out[i * 8 + 6] = hex[(c.h[i] >> 4) & 0xf];
        out[i * 8 + 7] = hex[c.h[i] & 0xf];
    }
    out[64] = '\0';
}

/* Stable per-machine identifier derived from the collected facts. */
void dcg_machine_id(info_t *info)
{
    char raw[512];
    char hex[72];
    char key[96];
    int  i;

    raw[0] = '\0';
    dcg_normalize_key(key, sizeof(key), info->host);
    dcg_append(raw, sizeof(raw), key);
    dcg_append(raw, sizeof(raw), "|");

    for (i = 0; i < info->nic_count; i++) {
        if (info->nics[i].flags & NIC_NO_MAC) continue;
        dcg_normalize_key(key, sizeof(key), info->nics[i].mac);
        dcg_append(raw, sizeof(raw), key);
        break;
    }
    dcg_append(raw, sizeof(raw), "|");

    for (i = 0; i < info->disk_count; i++) {
        if (info->disks[i].serial_from_volume) continue;
        dcg_normalize_key(key, sizeof(key), info->disks[i].serial);
        dcg_append(raw, sizeof(raw), key);
        break;
    }

    dcg_sha256_hex(raw, strlen(raw), hex);
    dcg_upper(hex);
    dcg_copy(info->machine_id_full, sizeof(info->machine_id_full), hex);
    snprintf(info->machine_id, sizeof(info->machine_id),
             "%.4s-%.4s-%.4s-%.4s", hex, hex + 4, hex + 8, hex + 12);
}

/* ------------------------------------------------------------------ */
/* output layer: all internal strings are UTF-8, converted at the end   */
/* ------------------------------------------------------------------ */

static FILE *g_fp;
static char  g_line[8192];
static int   g_mode = DCG_OUT_AUTO;
#ifdef _WIN32
static int   g_console = -1;
#endif

void dcg_out_init(FILE *fp, int mode)
{
    g_fp = fp ? fp : stdout;
    g_mode = mode;
    g_line[0] = '\0';
#ifdef _WIN32
    g_console = -1;
#endif
}

#ifdef _WIN32
/* UTF-8 -> UTF-16 -> WriteConsoleW, so an old 936 code page console can
 * still show the Chinese text without changing the console code page. */
static void emit_wide(const char *s)
{
    int      need;
    wchar_t *w;

    need = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (need <= 0) {
        fwrite(s, 1, strlen(s), g_fp);
        return;
    }
    w = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
    if (!w) {
        fwrite(s, 1, strlen(s), g_fp);
        return;
    }
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, w, need) > 0)
        WriteConsoleW(GetStdHandle(STD_OUTPUT_HANDLE), w,
                      (DWORD)(need - 1), NULL, NULL);
    else
        fwrite(s, 1, strlen(s), g_fp);
    free(w);
}

static void emit_gbk(const char *s)
{
    int   need;
    char *b;

    need = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (need <= 0) {
        fwrite(s, 1, strlen(s), g_fp);
        return;
    }
    {
        wchar_t *w = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
        int g;
        if (!w) {
            fwrite(s, 1, strlen(s), g_fp);
            return;
        }
        MultiByteToWideChar(CP_UTF8, 0, s, -1, w, need);
        g = WideCharToMultiByte(936, 0, w, -1, NULL, 0, NULL, NULL);
        if (g <= 0) {
            fwrite(s, 1, strlen(s), g_fp);
            free(w);
            return;
        }
        b = (char *)malloc((size_t)g);
        if (b) {
            WideCharToMultiByte(936, 0, w, -1, b, g, NULL, NULL);
            fwrite(b, 1, (size_t)(g - 1), g_fp);
            free(b);
        }
        free(w);
    }
}
#endif

void dcg_out(const char *utf8)
{
    if (!utf8 || !*utf8) return;

#ifdef _WIN32
    if (g_mode == DCG_OUT_GBK) {
        emit_gbk(utf8);
        return;
    }
    if (g_mode == DCG_OUT_AUTO) {
        if (g_console < 0) {
            DWORD m;
            g_console = GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &m) ? 1 : 0;
        }
        if (g_console) {
            emit_wide(utf8);
            return;
        }
    }
#endif
    fwrite(utf8, 1, strlen(utf8), g_fp);
}

void dcg_outf(const char *fmt, ...)
{
    va_list ap;
    int     n;

    va_start(ap, fmt);
    n = vsnprintf(g_line, sizeof(g_line), fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= sizeof(g_line)) g_line[sizeof(g_line) - 1] = '\0';
    dcg_out(g_line);
}

void dcg_flush(void)
{
    if (g_fp) fflush(g_fp);
}
