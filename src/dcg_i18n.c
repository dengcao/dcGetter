/*
 * dcGetter - user interface strings (Chinese / English).
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#include "dcg_i18n.h"

static lang_t g_lang = L_ZH;

static const wchar_t *const TABLE[L_COUNT][T_COUNT] = {
/* ------------------------------------------------------------------ ZH */
{
    L"\u83b7\u53d6\u672c\u673a\u4fe1\u606f",                  /* 获取本机信息 */

    L"\u5185\u7f51 IP \u5730\u5740",                          /* 内网 IP 地址 */
    L"\u5916\u7f51 IP \u5730\u5740",                          /* 外网 IP 地址 */
    L"\u7f51\u5361",                                          /* 网卡 */
    L"\u786c\u76d8\u5e8f\u5217\u53f7",                        /* 硬盘序列号 */

    L"\u672a\u68c0\u6d4b\u5230\u5df2\u8fde\u63a5\u7684\u7f51\u5361",
    L"\u6b63\u5728\u67e5\u8be2\u2026",
    L"\u65e0\u6cd5\u8bbf\u95ee\u5916\u7f51",
    L"\u5df2\u5173\u95ed\u5916\u7f51\u67e5\u8be2",
    L"\u65e0\u6cd5\u5224\u65ad\u7f51\u7edc\u72b6\u6001",
    L"\u672a\u68c0\u6d4b\u5230\u7f51\u5361",
    L"\u672a\u8bfb\u53d6\u5230\u786c\u76d8\uff08\u53ef\u80fd\u9700\u8981\u7ba1\u7406\u5458\u6743\u9650\uff09",

    L"\u590d\u5236",                                          /* 复制 */
    L"\u5df2\u590d\u5236",                                    /* 已复制 */
    L"\u590d\u5236\u5168\u90e8",                              /* 复制全部 */
    L"\u5237\u65b0",                                          /* 刷新 */
    L"\u53e6\u5b58\u4e3a",                                    /* 另存为 */
    L"EN",                                                    /* language toggle */
    L"\u8bbe\u7f6e",                                          /* 设置 */

    L"\u5df2\u590d\u5236\u5230\u526a\u8d34\u677f",            /* 已复制到剪贴板 */
    L"\u5df2\u5237\u65b0",                                    /* 已刷新 */
    L"\u5df2\u4fdd\u5b58",                                    /* 已保存 */
    L"\u65e0\u6cd5\u5199\u5165\u8be5\u6587\u4ef6",            /* 无法写入该文件 */
    L"\u65e0\u6cd5\u8bbf\u95ee\u526a\u8d34\u677f\uff0c\u8bf7\u91cd\u8bd5",
    L"\u526a\u8d34\u677f\u88ab\u5176\u4ed6\u7a0b\u5e8f\u5360\u7528\uff0c\u8bf7\u91cd\u8bd5",
    L"\u5185\u5b58\u4e0d\u8db3",                              /* 内存不足 */
    L"\u5df2\u5728\u6d4f\u89c8\u5668\u4e2d\u6253\u5f00",
    L"\u65e0\u6cd5\u6253\u5f00\u6d4f\u89c8\u5668",
    L"\u672a\u83b7\u53d6\u5230\u5916\u7f51 IP",               /* 未获取到外网 IP */
    L"\u6ca1\u6709\u53ef\u590d\u5236\u7684\u5185\u5bb9",

    L"\u5168\u90e8\u5904\u7406\u90fd\u5728\u672c\u673a\u5b8c\u6210\uff0c\u4e0d\u4e0a\u4f20\u4efb\u4f55\u6570\u636e",
    L"\u4ec5\u5916\u7f51 IP \u67e5\u8be2\u4f1a\u8bbf\u95ee\u7f51\u7edc\uff0c\u4e0d\u4e0a\u4f20\u4efb\u4f55\u672c\u673a\u4fe1\u606f",
    L"\u5b98\u7f51",                    /* 官网 */
    L"\u5f00\u6e90\u4ed3\u5e93",       /* 开源仓库 */

    L"\u8bbe\u7f6e",                                          /* 设置 */
    L"\u67e5\u8be2\u5916\u7f51 IP",                           /* 查询外网 IP */
    L"\u6709\u7f51\u65f6\u81ea\u52a8\u83b7\u53d6\uff1b\u65e0\u7f51\u65f6\u53ea\u663e\u793a\u5185\u7f51 IP",
    L"\u754c\u9762\u8bed\u8a00",                              /* 界面语言 */
    L"\u786e\u5b9a",                                          /* 确定 */

    L"\u6587\u672c\u6587\u4ef6 (*.txt)",                      /* 文本文件 */
    L"dcGetter \u672c\u673a\u4fe1\u606f",                     /* dcGetter 本机信息 */
    L"\u4e3b\u673a\u540d",
    L"\u64cd\u4f5c\u7cfb\u7edf",
    L"\u91c7\u96c6\u65f6\u95f4",
    L"\u5185\u7f51 IP",
    L"\u5916\u7f51 IP",
    L"\u672c\u673a\u6807\u8bc6",
    L"\u5168\u90e8\u7f51\u5361",
    L"\u786c\u76d8",

    L"\u8fd8\u6709 %d \u4e2a",                                /* 还有 %d 个 */
    L"\u8fd8\u6709 %d \u5757",                                /* 还有 %d 块 */
},
/* ------------------------------------------------------------------ EN */
{
    L"Local machine info",

    L"LAN IP address",
    L"Public IP address",
    L"Network adapter",
    L"Disk serial number",

    L"No connected adapter found",
    L"Looking up\u2026",
    L"Cannot reach the internet",
    L"Public IP lookup is off",
    L"Cannot determine the network state",
    L"No adapter found",
    L"No disk found (administrator rights may be required)",

    L"Copy",
    L"Copied",
    L"Copy all",
    L"Refresh",
    L"Save as",
    L"\u4e2d\u6587",
    L"Settings",

    L"Copied to clipboard",
    L"Refreshed",
    L"Saved",
    L"Cannot write that file",
    L"Cannot open the clipboard, please retry",
    L"The clipboard is in use by another program, please retry",
    L"Out of memory",
    L"Opened in your browser",
    L"Cannot open a browser",
    L"Public IP not available",
    L"Nothing to copy",

    L"Everything runs locally, nothing is uploaded",
    L"Only the public IP lookup uses the network, no local data is sent",
    L"Website",
    L"Source code",

    L"Settings",
    L"Look up the public IP automatically",
    L"When online it is fetched; offline only the LAN IP is shown",
    L"Interface language",
    L"OK",
    L"Internet reachable",
    L"Not connected to the internet",

    L"Text file (*.txt)",
    L"dcGetter machine info",
    L"Host name",
    L"Operating system",
    L"Collected at",
    L"LAN IP",
    L"Public IP",
    L"Machine ID",
    L"All adapters",
    L"Disks",

    L"%d more",
    L"%d more",
}
};

void i18n_set(lang_t lang)
{
    if (lang >= 0 && lang < L_COUNT) g_lang = lang;
}

lang_t i18n_get(void)
{
    return g_lang;
}

const wchar_t *tr(text_id_t id)
{
    if (id < 0 || id >= T_COUNT) return L"";
    return TABLE[g_lang][id];
}
