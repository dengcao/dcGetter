/*
 * dcGetter - report rendering.
 *
 * Every renderer writes into an sbuf_t instead of stdout, so the same text
 * can be printed and copied to the clipboard in one pass.
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#include "dcg.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* growable buffer                                                     */
/* ------------------------------------------------------------------ */

void sbuf_init(sbuf_t *b)
{
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->oom = 0;
}

void sbuf_free(sbuf_t *b)
{
    free(b->data);
    b->data = NULL;
    b->len = b->cap = 0;
}

static void sbuf_add(sbuf_t *b, const char *s, size_t n)
{
    if (b->oom || !s || !n) return;
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 8192;
        char  *p;
        while (cap < b->len + n + 1) cap *= 2;
        p = (char *)realloc(b->data, cap);
        if (!p) { b->oom = 1; return; }
        b->data = p;
        b->cap = cap;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

void sbuf_puts(sbuf_t *b, const char *s)
{
    if (s) sbuf_add(b, s, strlen(s));
}

void sbuf_printf(sbuf_t *b, const char *fmt, ...)
{
    char    stack[1024];
    va_list ap;
    int     n;

    if (b->oom) return;

    /* A two-pass vsnprintf(NULL, 0, ...) is used on POSIX, but the old
     * msvcrt.dll that XP ships does not support a NULL buffer: it faults.
     * So format into a stack buffer first and only grow on overflow. */
    va_start(ap, fmt);
    n = vsnprintf(stack, sizeof(stack), fmt, ap);
    va_end(ap);

    if (n >= 0 && (size_t)n < sizeof(stack)) {
        sbuf_add(b, stack, (size_t)n);
        return;
    }

    if (n < 0) {
        /* pre-C99 msvcrt returns -1 on truncation; grow until it fits */
        size_t cap = sizeof(stack) * 2;
        while (cap <= 1024 * 1024) {
            char *heap = (char *)malloc(cap);
            if (!heap) { b->oom = 1; return; }
            va_start(ap, fmt);
            n = vsnprintf(heap, cap, fmt, ap);
            va_end(ap);
            if (n >= 0 && (size_t)n < cap) {
                sbuf_add(b, heap, (size_t)n);
                free(heap);
                return;
            }
            free(heap);
            cap *= 2;
        }
        b->oom = 1;
        return;
    }

    {
        char *heap = (char *)malloc((size_t)n + 1);
        if (!heap) { b->oom = 1; return; }
        va_start(ap, fmt);
        vsnprintf(heap, (size_t)n + 1, fmt, ap);
        va_end(ap);
        sbuf_add(b, heap, (size_t)n);
        free(heap);
    }
}

/* ------------------------------------------------------------------ */
/* JSON escaping                                                       */
/* ------------------------------------------------------------------ */

static void json_escape(const char *s, sbuf_t *b)
{
    if (!s) { sbuf_puts(b, "\"\""); return; }
    sbuf_puts(b, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        switch (c) {
        case '"':  sbuf_puts(b, "\\\""); break;
        case '\\': sbuf_puts(b, "\\\\"); break;
        case '\n': sbuf_puts(b, "\\n");  break;
        case '\r': sbuf_puts(b, "\\r");  break;
        case '\t': sbuf_puts(b, "\\t");  break;
        default:
            if (c < 0x20) {
                sbuf_printf(b, "\\u%04x", (unsigned)c);
            } else {
                sbuf_add(b, (const char *)&c, 1);
            }
        }
    }
    sbuf_puts(b, "\"");
}

static void json_kv(sbuf_t *b, int indent, const char *key, const char *val,
                    int comma)
{
    int i;
    for (i = 0; i < indent; i++) sbuf_puts(b, " ");
    sbuf_printf(b, "\"%s\": ", key);
    json_escape(val, b);
    sbuf_puts(b, comma ? ",\n" : "\n");
}

/* ------------------------------------------------------------------ */
/* help                                                                */
/* ------------------------------------------------------------------ */

void render_help(sbuf_t *b)
{
    sbuf_printf(b, "%s %s - 本机信息采集工具 / local machine info collector\n",
                DCG_NAME, DCG_VERSION);
    sbuf_printf(b, "官网: %s\n\n", DCG_HOME);
    sbuf_puts(b, "用法:\n");
    sbuf_puts(b, "  dcGetter [选项]\n\n");
    sbuf_puts(b, "选项:\n");
    sbuf_puts(b, "  -h, --help          显示本帮助\n");
    sbuf_puts(b, "  -V, --version       显示版本信息\n");
    sbuf_puts(b, "  -q, --quiet         只输出 IP / MAC / 硬盘序列号三项\n");
    sbuf_puts(b, "  -j, --json          以 JSON 格式输出（UTF-8）\n");
    sbuf_puts(b, "  -c, --csv           以 key=value 形式输出，便于脚本解析\n");
    sbuf_puts(b, "  -y, --copy          把结果复制到系统剪贴板\n");
    sbuf_puts(b, "  -m, --machine-id    只输出本机稳定标识\n");
    sbuf_puts(b, "  -k, --key NAME      只输出指定项: ip | mac | disk | host | os | arch | id\n");
    sbuf_puts(b, "  -4, --no-ipv6       不输出 IPv6 地址\n");
    sbuf_puts(b, "  -g, --gbk           强制以 GBK 编码输出（旧版 cmd / 管道用）\n");
    sbuf_puts(b, "  -o, --output FILE   结果写入文件（默认 UTF-8）\n");
    sbuf_puts(b, "\n");
    sbuf_puts(b, "示例:\n");
    sbuf_puts(b, "  dcGetter                直接双击运行，看人类可读报告\n");
    sbuf_puts(b, "  dcGetter -y             看完顺手复制，直接粘贴给别人\n");
    sbuf_puts(b, "  dcGetter -j             输出 JSON，交给上层系统解析\n");
    sbuf_puts(b, "  dcGetter -k mac         只取首个物理网卡的 MAC\n");
    sbuf_puts(b, "  dcGetter -c -o info.txt 输出 key=value 到文件\n");
}

/* ------------------------------------------------------------------ */
/* plain text report                                                   */
/* ------------------------------------------------------------------ */

void render_text(sbuf_t *b, const info_t *info, int quiet, int show_v6)
{
    int i;
    char human[32];

    sbuf_printf(b, "%s %s  本机信息\n", DCG_NAME, DCG_VERSION);
    sbuf_puts(b, "========================================\n");

    if (!quiet) {
        sbuf_printf(b, "主机名   : %s\n", info->host);
        sbuf_printf(b, "操作系统 : %s\n", info->os);
        sbuf_printf(b, "架构     : %s\n", info->arch);
        sbuf_printf(b, "采集时间 : %s\n", info->generated);
        sbuf_puts(b, "\n");
    }

    if (quiet && info->wan_ip[0]) {
        sbuf_printf(b, "外网 IP: %s\n", info->wan_ip);
    } else if (!quiet && info->wan_ip[0]) {
        sbuf_printf(b, "外网 IP  : %s\n\n", info->wan_ip);
    }

    sbuf_puts(b, "【IP 地址】\n");
    if (info->nic_count == 0)
        sbuf_puts(b, "  未检测到可用网卡\n");

    for (i = 0; i < info->nic_count; i++) {
        const nic_t *n = &info->nics[i];
        int j;

        if (quiet && i > 0) continue;

        if (!quiet) {
            sbuf_printf(b, "  [%d] %s  (%s%s)\n", i, n->desc, n->kind,
                        (n->flags & NIC_UP) ? ", 已连接" : ", 未连接");
            sbuf_printf(b, "      MAC : %s\n", n->mac[0] ? n->mac : "--");
        }
        for (j = 0; j < n->n4; j++) {
            if (quiet)
                sbuf_printf(b, "IP   : %s\n", n->ipv4[j]);
            else
                sbuf_printf(b, "      IPv4: %s\n", n->ipv4[j]);
        }
        if (show_v6) {
            for (j = 0; j < n->n6; j++)
                sbuf_printf(b, "      IPv6: %s\n", n->ipv6[j]);
        }
        if (!quiet) sbuf_puts(b, "\n");
    }

    if (!quiet) {
        sbuf_puts(b, "【硬盘序列号】\n");
        if (info->disk_count == 0)
            sbuf_puts(b, "  未读取到硬盘信息（可能需要管理员权限）\n");

        for (i = 0; i < info->disk_count; i++) {
            const disk_t *d = &info->disks[i];
            dcg_human_size(d->bytes, human, sizeof(human));
            sbuf_printf(b, "  [%d] %s  %s  %s\n", i, d->dev,
                        d->model[0] ? d->model : "--", d->bus);
            sbuf_printf(b, "      序列号: %s%s\n", d->serial,
                        d->serial_from_volume ? "  (卷序列号)" : "");
            if (d->bytes)
                sbuf_printf(b, "      容量  : %s\n", human);
        }

        sbuf_puts(b, "\n【本机标识】\n");
        sbuf_printf(b, "  ID   : %s\n", info->machine_id);
        sbuf_printf(b, "  ID64 : %s\n", info->machine_id_full);
        sbuf_puts(b, "\n");
        sbuf_printf(b, "提示: 硬盘序列号在部分系统上需要管理员权限才能读取。\n");
        sbuf_printf(b, "      %s\n", DCG_HOME);
    }
}

/* ------------------------------------------------------------------ */
/* key=value report                                                    */
/* ------------------------------------------------------------------ */

void render_kv(sbuf_t *b, const info_t *info)
{
    int i, j;

    sbuf_printf(b, "name=%s\n", DCG_NAME);
    sbuf_printf(b, "version=%s\n", DCG_VERSION);
    sbuf_printf(b, "host=%s\n", info->host);
    sbuf_printf(b, "os=%s\n", info->os);
    sbuf_printf(b, "arch=%s\n", info->arch);
    sbuf_printf(b, "time=%s\n", info->generated);
    sbuf_printf(b, "wan_ip=%s\n", info->wan_ip);
    sbuf_printf(b, "machine_id=%s\n", info->machine_id);
    sbuf_printf(b, "machine_id_full=%s\n", info->machine_id_full);

    if (info->nic_count > 0) {
        const nic_t *n = &info->nics[0];
        sbuf_printf(b, "mac=%s\n", n->mac);
        sbuf_printf(b, "mac_name=%s\n", n->desc);
        sbuf_printf(b, "ip=%s\n", n->n4 > 0 ? n->ipv4[0] : "");
        for (i = 0; i < n->n4; i++)
            sbuf_printf(b, "ipv4.%d=%s\n", i, n->ipv4[i]);
        for (i = 0; i < n->n6; i++)
            sbuf_printf(b, "ipv6.%d=%s\n", i, n->ipv6[i]);
    } else {
        sbuf_puts(b, "mac=\nip=\n");
    }

    if (info->disk_count > 0)
        sbuf_printf(b, "disk_serial=%s\n", info->disks[0].serial);
    else
        sbuf_puts(b, "disk_serial=\n");

    for (i = 0; i < info->disk_count; i++) {
        sbuf_printf(b, "disk.%d.dev=%s\n", i, info->disks[i].dev);
        sbuf_printf(b, "disk.%d.model=%s\n", i, info->disks[i].model);
        sbuf_printf(b, "disk.%d.serial=%s\n", i, info->disks[i].serial);
        sbuf_printf(b, "disk.%d.bus=%s\n", i, info->disks[i].bus);
    }

    for (i = 0; i < info->nic_count; i++) {
        sbuf_printf(b, "nic.%d.name=%s\n", i, info->nics[i].desc);
        sbuf_printf(b, "nic.%d.mac=%s\n", i, info->nics[i].mac);
        for (j = 0; j < info->nics[i].n4; j++)
            sbuf_printf(b, "nic.%d.ipv4.%d=%s\n", i, j, info->nics[i].ipv4[j]);
    }
}

/* ------------------------------------------------------------------ */
/* JSON report                                                         */
/* ------------------------------------------------------------------ */

void render_json(sbuf_t *b, const info_t *info, int show_v6)
{
    int i, j;

    sbuf_puts(b, "{\n");
    json_kv(b, 2, "name", DCG_NAME, 1);
    json_kv(b, 2, "version", DCG_VERSION, 1);
    json_kv(b, 2, "host", info->host, 1);
    json_kv(b, 2, "os", info->os, 1);
    json_kv(b, 2, "arch", info->arch, 1);
    json_kv(b, 2, "time", info->generated, 1);
    json_kv(b, 2, "wan_ip", info->wan_ip, 1);
    json_kv(b, 2, "machine_id", info->machine_id, 1);
    json_kv(b, 2, "machine_id_full", info->machine_id_full, 1);

    sbuf_puts(b, "  \"nics\": [\n");
    for (i = 0; i < info->nic_count; i++) {
        const nic_t *n = &info->nics[i];

        sbuf_puts(b, "    {\n");
        json_kv(b, 6, "name", n->desc, 1);
        json_kv(b, 6, "device", n->name, 1);
        json_kv(b, 6, "kind", n->kind, 1);
        json_kv(b, 6, "mac", n->mac, 1);
        sbuf_printf(b, "      \"up\": %s,\n", (n->flags & NIC_UP) ? "true" : "false");
        sbuf_printf(b, "      \"loopback\": %s,\n",
                    (n->flags & NIC_LOOPBACK) ? "true" : "false");
        sbuf_printf(b, "      \"virtual\": %s,\n",
                    (n->flags & NIC_VIRTUAL) ? "true" : "false");

        sbuf_puts(b, "      \"ipv4\": [");
        for (j = 0; j < n->n4; j++) {
            if (j) sbuf_puts(b, ", ");
            json_escape(n->ipv4[j], b);
        }
        sbuf_puts(b, "]");

        if (show_v6) {
            sbuf_puts(b, ",\n      \"ipv6\": [");
            for (j = 0; j < n->n6; j++) {
                if (j) sbuf_puts(b, ", ");
                json_escape(n->ipv6[j], b);
            }
            sbuf_puts(b, "]");
        }
        sbuf_printf(b, "\n    }%s\n", (i + 1 < info->nic_count) ? "," : "");
    }
    sbuf_puts(b, "  ],\n");

    sbuf_puts(b, "  \"disks\": [\n");
    for (i = 0; i < info->disk_count; i++) {
        const disk_t *d = &info->disks[i];

        sbuf_puts(b, "    {\n");
        json_kv(b, 6, "device", d->dev, 1);
        json_kv(b, 6, "model", d->model, 1);
        json_kv(b, 6, "serial", d->serial, 1);
        json_kv(b, 6, "bus", d->bus, 1);
        sbuf_printf(b, "      \"bytes\": " DCG_U64 ",\n", d->bytes);
        sbuf_printf(b, "      \"serial_from_volume\": %s\n",
                    d->serial_from_volume ? "true" : "false");
        sbuf_printf(b, "    }%s\n", (i + 1 < info->disk_count) ? "," : "");
    }
    sbuf_puts(b, "  ],\n");

    sbuf_puts(b, "  \"primary\": {\n");
    json_kv(b, 4, "ip",
            (info->nic_count > 0 && info->nics[0].n4 > 0) ? info->nics[0].ipv4[0] : "",
            1);
    json_kv(b, 4, "mac", info->nic_count > 0 ? info->nics[0].mac : "", 1);
    json_kv(b, 4, "disk_serial", info->disk_count > 0 ? info->disks[0].serial : "", 1);
    json_kv(b, 4, "wan_ip", info->wan_ip, 0);
    sbuf_puts(b, "  }\n}\n");
}

/* ------------------------------------------------------------------ */
/* single field                                                        */
/* ------------------------------------------------------------------ */

int render_one(sbuf_t *b, const info_t *info, const char *key)
{
    if (!strcmp(key, "ip") || !strcmp(key, "ipv4")) {
        int i, j;
        for (i = 0; i < info->nic_count; i++) {
            if (info->nics[i].flags & NIC_LOOPBACK) continue;
            for (j = 0; j < info->nics[i].n4; j++) {
                if (!strncmp(info->nics[i].ipv4[j], "169.254.", 8)) continue;
                sbuf_printf(b, "%s\n", info->nics[i].ipv4[j]);
                return 1;
            }
        }
        sbuf_puts(b, "0.0.0.0\n");
        return 1;
    }
    if (!strcmp(key, "mac")) {
        sbuf_printf(b, "%s\n", info->nic_count > 0 ? info->nics[0].mac : "");
        return 1;
    }
    if (!strcmp(key, "disk") || !strcmp(key, "disk_serial")) {
        sbuf_printf(b, "%s\n", info->disk_count > 0 ? info->disks[0].serial : "");
        return 1;
    }
    if (!strcmp(key, "wan") || !strcmp(key, "wan_ip")) {
        sbuf_printf(b, "%s\n", info->wan_ip);
        return 1;
    }
    if (!strcmp(key, "host")) { sbuf_printf(b, "%s\n", info->host); return 1; }
    if (!strcmp(key, "os"))   { sbuf_printf(b, "%s\n", info->os);   return 1; }
    if (!strcmp(key, "arch")) { sbuf_printf(b, "%s\n", info->arch); return 1; }
    if (!strcmp(key, "id") || !strcmp(key, "machine_id")) {
        sbuf_printf(b, "%s\n", info->machine_id);
        return 1;
    }
    return 0;
}
