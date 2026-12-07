/*
 * dcGetter - public (WAN) IP lookup.
 *
 * This is the only part of the program that touches the network, and it is
 * deliberately isolated in its own file so that claim stays auditable: run
 * the CLI without --wan and not a single connection is made.
 *
 * Design constraints
 * ------------------
 *  - Windows XP must work, so plain HTTP is preferred over HTTPS: XP's
 *    WinINet only speaks TLS 1.0 and most public endpoints now require 1.2.
 *  - Corporate intranets often need the system proxy, so WinINet is used
 *    with INTERNET_OPEN_TYPE_PRECONFIG rather than raw sockets.
 *  - An air-gapped machine has no public IP at all; every endpoint failing
 *    is a normal outcome, not an error, and the call must return quickly.
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
/* popen/pclose are POSIX and -std=c99 hides them unless this comes first,
 * before any system header.  Harmless on Windows, where it is ignored. */
#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "dcg.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Endpoints that answer with a bare IPv4 address, ordered so that a Chinese
 * network reaches a working one first.  Plain HTTP on purpose (see above).
 */
static const char *g_wan_urls[] = {
    "http://ip.3322.net/",
    "http://ifconfig.me/ip",
    "http://api.ipify.org/",
    "http://ipv4.icanhazip.com/",
    NULL
};

/*
 * Pull the first syntactically valid dotted quad out of a response body.
 *
 * The scanner must not stop at the first run of digits: many endpoints wrap
 * the address in HTML, and a naive "digits then dot" scan happily returns a
 * fragment such as "110" from "110.242.68.66".  So a candidate is only
 * accepted when it is followed by a non-address byte and contains exactly
 * four valid octets.
 */
static int extract_ipv4(const char *body, size_t len, char *out, size_t outsz)
{
    size_t i = 0;

    out[0] = '\0';

    while (i < len) {
        size_t j = i;
        size_t n = 0;
        char   cand[24];
        int    dots = 0;

        /* collect a maximal run of digits and dots */
        while (j < len && (isdigit((unsigned char)body[j]) || body[j] == '.')) {
            if (body[j] == '.') dots++;
            if (n + 1 < sizeof(cand)) cand[n++] = body[j];
            j++;
        }
        cand[n] = '\0';

        if (dots == 3 && n >= 7 && n <= 15) {
            int   octets = 0;
            int   ok = 1;
            const char *p = cand;

            while (p && *p) {
                const char *dot = strchr(p, '.');
                char *end;
                long  v;

                if (!isdigit((unsigned char)*p)) { ok = 0; break; }
                v = strtol(p, &end, 10);
                if (*end != '\0' && *end != '.') { ok = 0; break; }
                if (v < 0 || v > 255) { ok = 0; break; }
                octets++;
                if (!dot) break;
                p = dot + 1;
            }
            /* must be exactly four octets and end on a boundary */
            if (ok && octets == 4 && (j >= len || !isdigit((unsigned char)body[j])))
            {
                dcg_copy(out, outsz, cand);
                return 1;
            }
        }
        i = (j > i) ? j : i + 1;
    }
    return 0;
}

#ifdef _WIN32

#include <windows.h>
#include <wininet.h>

/*
 * Cheap reachability probe: InternetGetConnectedState reports whether the
 * stack believes it has any route out.  A machine on a LAN-only switch
 * returns FALSE here, which lets the UI skip the lookup entirely instead of
 * waiting out a timeout on every card refresh.
 */
int dcg_wan_available(void)
{
    DWORD flags = 0;
    return InternetGetConnectedState(&flags, 0) ? 1 : 0;
}

int dcg_wan_ip(char *out, size_t outsz, int timeout_ms)
{
    HINTERNET hnet;
    int       i;

    if (!out || !outsz) return 0;
    out[0] = '\0';
    if (timeout_ms <= 0) timeout_ms = 2000;

    hnet = InternetOpenA("dcGetter/1.0",
                         INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hnet) return 0;

    InternetSetOptionA(hnet, INTERNET_OPTION_CONNECT_TIMEOUT,
                       &timeout_ms, sizeof(timeout_ms));
    InternetSetOptionA(hnet, INTERNET_OPTION_SEND_TIMEOUT,
                       &timeout_ms, sizeof(timeout_ms));
    InternetSetOptionA(hnet, INTERNET_OPTION_RECEIVE_TIMEOUT,
                       &timeout_ms, sizeof(timeout_ms));

    for (i = 0; g_wan_urls[i]; i++) {
        HINTERNET hurl;
        char      body[512];
        DWORD     total = 0;

        hurl = InternetOpenUrlA(hnet, g_wan_urls[i], NULL, 0,
                                INTERNET_FLAG_RELOAD |
                                INTERNET_FLAG_NO_CACHE_WRITE |
                                INTERNET_FLAG_NO_UI,
                                0);
        if (!hurl) continue;

        for (;;) {
            DWORD got = 0;
            if (total >= sizeof(body) - 1) break;
            if (!InternetReadFile(hurl, body + total,
                                  (DWORD)(sizeof(body) - 1 - total), &got))
                break;
            if (got == 0) break;
            total += got;
        }
        body[total] = '\0';
        InternetCloseHandle(hurl);

        if (extract_ipv4(body, total, out, outsz)) {
            InternetCloseHandle(hnet);
            return 1;
        }
    }

    InternetCloseHandle(hnet);
    return 0;
}

#else /* !_WIN32 */

int dcg_wan_available(void)
{
    /* No cheap portable probe; let the lookup itself decide. */
    return 1;
}

/*
 * On Linux the lookup shells out to curl or wget.  The GUI is Windows only,
 * so this path exists for the CLI, where a helper is a reasonable price for
 * not pulling a TLS stack into a static binary.
 */
int dcg_wan_ip(char *out, size_t outsz, int timeout_ms)
{
    static const char *cmds[] = {
        "curl -fsS --max-time %d %s 2>/dev/null",
        "wget -q -T %d -O - %s 2>/dev/null",
        NULL
    };
    int i, k;

    if (!out || !outsz) return 0;
    out[0] = '\0';
    if (timeout_ms <= 0) timeout_ms = 2000;

    for (k = 0; g_wan_urls[k]; k++) {
        for (i = 0; cmds[i]; i++) {
            char  cmd[512];
            char  body[512];
            FILE *p;
            size_t total = 0;

            snprintf(cmd, sizeof(cmd), cmds[i],
                     (timeout_ms + 999) / 1000, g_wan_urls[k]);
            p = popen(cmd, "r");
            if (!p) continue;
            total = fread(body, 1, sizeof(body) - 1, p);
            pclose(p);
            body[total] = '\0';

            if (extract_ipv4(body, total, out, outsz)) return 1;
        }
    }
    return 0;
}

#endif
