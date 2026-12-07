/*
 * dcGetter - Windows graphical front end.
 *
 * Pure Win32 + GDI, no comctl32 v6, no GDI+, no MSIMG32: everything used
 * here exists on Windows XP.  The UI is drawn by hand so that the same
 * binary looks identical from XP through 11 instead of falling back to the
 * grey Windows 95 widgets that an unthemed common-controls build produces.
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#define WIN32_LEAN_AND_MEAN

#include "dcg.h"

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* palette                                                             */
/* ------------------------------------------------------------------ */

static COLORREF C_BG;         /* window background          */
static COLORREF C_CARD;       /* card face                  */
static COLORREF C_BORDER;     /* card border                */
static COLORREF C_TEXT;       /* primary text               */
static COLORREF C_MUTED;      /* secondary text             */
static COLORREF C_ACCENT;     /* primary button             */
static COLORREF C_ACCENT_HI;  /* primary button, hovered    */
static COLORREF C_ACCENT_LO;  /* primary button, pressed    */
static COLORREF C_GHOST;      /* secondary button face      */
static COLORREF C_GHOST_HI;   /* secondary button, hovered  */
static COLORREF C_GHOST_LO;   /* secondary button, pressed  */
static COLORREF C_OK;         /* success green              */

static void init_palette(void)
{
    C_BG        = RGB(0xF4, 0xF5, 0xF7);
    C_CARD      = RGB(0xFF, 0xFF, 0xFF);
    C_BORDER    = RGB(0xE2, 0xE5, 0xEA);
    C_TEXT      = RGB(0x1B, 0x1F, 0x24);
    C_MUTED     = RGB(0x6B, 0x72, 0x80);
    C_ACCENT    = RGB(0x25, 0x63, 0xEB);
    C_ACCENT_HI = RGB(0x1D, 0x4E, 0xD8);
    C_ACCENT_LO = RGB(0x1E, 0x40, 0xAF);
    C_GHOST     = RGB(0xFF, 0xFF, 0xFF);
    C_GHOST_HI  = RGB(0xF0, 0xF2, 0xF5);
    C_GHOST_LO  = RGB(0xE4, 0xE7, 0xEC);
    C_OK        = RGB(0x15, 0x80, 0x3D);
}

/* ------------------------------------------------------------------ */
/* geometry (logical pixels, scaled by the DPI factor)                 */
/* ------------------------------------------------------------------ */

#define WIN_W      588
#define PAD        24
#define CARD_H     88
#define CARD_GAP   12
#define TOP_Y      100
#define BTN_H      38
#define WIN_H      556

#define CARD_W     (WIN_W - PAD * 2)

#define CARD1_Y    TOP_Y
#define CARD2_Y    (CARD1_Y + CARD_H + CARD_GAP)
#define CARD3_Y    (CARD2_Y + CARD_H + CARD_GAP)

#define ACTION_Y   (CARD3_Y + CARD_H + 26)

/* ------------------------------------------------------------------ */
/* buttons                                                             */
/* ------------------------------------------------------------------ */

enum {
    BTN_COPY_IP = 0,
    BTN_COPY_MAC,
    BTN_COPY_DISK,
    BTN_COPY_ALL,
    BTN_REFRESH,
    BTN_SAVE,
    BTN_COUNT
};

typedef struct {
    RECT  rc;
    int   primary;        /* 1 = filled accent button        */
    int   compact;        /* 1 = small in-card button        */
    const wchar_t *label; /* overridden while showing feedback */
} button_t;

/* Clickable links in the footer. */
typedef struct {
    RECT          label_rc;   /* the visible short name, e.g. "官网"      */
    RECT          url_rc;     /* the URL text right after it              */
    RECT          hit_rc;     /* union of both, for hit testing           */
    const wchar_t *text;
    const wchar_t *url;       /* full URL, used for ShellExecute          */
    const wchar_t *shown;     /* URL without the scheme, used for drawing */
} link_t;

#define LINK_HOME   0
#define LINK_GITHUB 1
#define LINK_COUNT  2

/* hit_test() returns BTN_*, or LINK_HIT_BASE + LINK_* for the footer links. */
#define LINK_HIT_BASE 100

typedef struct {
    info_t   info;
    int      scale;        /* 100 = 1.0 */
    int      hover;
    int      pressed;
    int      tracking;     /* TrackMouseEvent armed */
    int      flash;        /* button index showing "copied" */
    int      hover_link;   /* LINK_* under the cursor, or -1 */
    HFONT    f_title;
    HFONT    f_sub;
    HFONT    f_label;
    HFONT    f_value;
    HFONT    f_small;
    HFONT    f_btn;
    HFONT    f_btn_sm;

    /* pre-converted UTF-16 copies of the fields we draw */
    wchar_t  w_host[128];
    wchar_t  w_os[128];
    wchar_t  w_time[32];
    wchar_t  w_ip[64];
    wchar_t  w_ip_hint[200];
    wchar_t  w_mac[40];
    wchar_t  w_mac_hint[200];
    wchar_t  w_disk[96];
    wchar_t  w_disk_hint[200];
    wchar_t  w_status[256];
    COLORREF status_color;
} gui_t;

static gui_t g;

/* ------------------------------------------------------------------ */
/* helpers                                                             */
/* ------------------------------------------------------------------ */

static void u8_to_w(const char *src, wchar_t *dst, int cch)
{
    if (!dst || cch <= 0) return;
    dst[0] = 0;
    if (!src || !*src) return;
    MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, cch);
    dst[cch - 1] = 0;
}

static int S(int v)
{
    return (v * g.scale) / 100;
}

static int CALLBACK font_enum_cb(const LOGFONTW *lf, const TEXTMETRICW *tm,
                                 DWORD type, LPARAM param)
{
    (void)lf; (void)tm; (void)type;
    *(int *)param = 1;
    return 0;
}

static int font_exists(const wchar_t *face)
{
    HDC      hdc = GetDC(NULL);
    LOGFONTW lf;
    int      found = 0;

    if (!hdc) return 0;
    memset(&lf, 0, sizeof(lf));
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);

    EnumFontFamiliesExW(hdc, &lf, font_enum_cb, (LPARAM)&found, 0);
    ReleaseDC(NULL, hdc);
    return found;
}

static HFONT make_font(const wchar_t *face, int pt, int bold)
{
    LOGFONTW lf;

    memset(&lf, 0, sizeof(lf));
    lf.lfHeight = -MulDiv(pt, GetDeviceCaps(GetDC(NULL), LOGPIXELSY), 72);
    lf.lfWeight = bold ? FW_SEMIBOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    /* DEFAULT_QUALITY lets each OS pick its own renderer: XP without
     * ClearType, Vista+ with it.  Hardcoding CLEARTYPE_QUALITY would be
     * ignored on XP and is not worth the risk. */
    lf.lfQuality = DEFAULT_QUALITY;
    lf.lfOutPrecision = OUT_TT_PRECIS;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    return CreateFontIndirectW(&lf);
}

static void build_fonts(void)
{
    const wchar_t *ui_face;
    const wchar_t *mono_face;

    /* 微软雅黑 on Vista+, 宋体 on XP.  Consolas on Vista+, Courier New on XP. */
    ui_face = font_exists(L"Microsoft YaHei UI") ? L"Microsoft YaHei UI"
            : font_exists(L"Microsoft YaHei")    ? L"Microsoft YaHei"
            : L"SimSun";
    mono_face = font_exists(L"Consolas") ? L"Consolas" : L"Courier New";

    g.f_title  = make_font(ui_face, 21, 1);
    g.f_sub    = make_font(ui_face, 9,  0);
    g.f_label  = make_font(ui_face, 9,  0);
    g.f_small  = make_font(ui_face, 8,  0);
    g.f_btn    = make_font(ui_face, 10, 1);
    g.f_btn_sm = make_font(ui_face, 9,  0);

    /* The values are the point of the whole window: monospace, larger. */
    g.f_value  = make_font(mono_face, 15, 1);
}

static void destroy_fonts(void)
{
    HFONT *f[] = { &g.f_title, &g.f_sub, &g.f_label, &g.f_value,
                   &g.f_small, &g.f_btn, &g.f_btn_sm };
    int i;
    for (i = 0; i < (int)(sizeof(f) / sizeof(f[0])); i++) {
        if (*f[i]) { DeleteObject(*f[i]); *f[i] = NULL; }
    }
}

/* ------------------------------------------------------------------ */
/* layout                                                              */
/* ------------------------------------------------------------------ */

static void layout(button_t btn[BTN_COUNT])
{
    int btn_w = S(74);
    int btn_h = S(30);
    int pad   = S(PAD);

    memset(btn, 0, sizeof(button_t) * BTN_COUNT);

    /* in-card copy buttons, right aligned */
    btn[BTN_COPY_IP].rc.left   = pad + S(CARD_W) - S(16) - btn_w;
    btn[BTN_COPY_IP].rc.top    = S(CARD1_Y) + (S(CARD_H) - btn_h) / 2;
    btn[BTN_COPY_MAC].rc       = btn[BTN_COPY_IP].rc;
    btn[BTN_COPY_MAC].rc.top   = S(CARD2_Y) + (S(CARD_H) - btn_h) / 2;
    btn[BTN_COPY_DISK].rc      = btn[BTN_COPY_IP].rc;
    btn[BTN_COPY_DISK].rc.top  = S(CARD3_Y) + (S(CARD_H) - btn_h) / 2;

    {
        int i;
        for (i = BTN_COPY_IP; i <= BTN_COPY_DISK; i++) {
            btn[i].rc.right  = btn[i].rc.left + btn_w;
            btn[i].rc.bottom = btn[i].rc.top + btn_h;
            btn[i].compact  = 1;
            btn[i].label    = L"复制";
        }
    }

    /* action row */
    btn[BTN_COPY_ALL].rc.left   = pad;
    btn[BTN_COPY_ALL].rc.top    = S(ACTION_Y);
    btn[BTN_COPY_ALL].rc.right  = pad + S(190);
    btn[BTN_COPY_ALL].rc.bottom = S(ACTION_Y) + S(BTN_H);
    btn[BTN_COPY_ALL].primary   = 1;
    btn[BTN_COPY_ALL].label     = L"复制全部";

    btn[BTN_REFRESH].rc.left   = btn[BTN_COPY_ALL].rc.right + S(10);
    btn[BTN_REFRESH].rc.top    = S(ACTION_Y);
    btn[BTN_REFRESH].rc.right  = btn[BTN_REFRESH].rc.left + S(96);
    btn[BTN_REFRESH].rc.bottom = S(ACTION_Y) + S(BTN_H);
    btn[BTN_REFRESH].label     = L"刷新";

    btn[BTN_SAVE].rc.left   = btn[BTN_REFRESH].rc.right + S(10);
    btn[BTN_SAVE].rc.top    = S(ACTION_Y);
    btn[BTN_SAVE].rc.right  = btn[BTN_SAVE].rc.left + S(104);
    btn[BTN_SAVE].rc.bottom = S(ACTION_Y) + S(BTN_H);
    btn[BTN_SAVE].label     = L"另存为";

    (void)btn_w; (void)btn_h;
}

/*
 * Footer links, laid out on the last row.  Every rectangle comes from a real
 * GetTextExtentPoint32W measurement: guessing a width here is how the URL
 * ended up clipped in an earlier revision.
 */
static void layout_links(link_t link[LINK_COUNT], HWND hwnd)
{
    RECT    client;
    HDC     hdc;
    HGDIOBJ old;
    int     y, h, pad = S(PAD), x;

    GetClientRect(hwnd, &client);
    memset(link, 0, sizeof(link_t) * LINK_COUNT);

    link[LINK_HOME].text   = L"官网";
    link[LINK_HOME].url    = L"http://d.5300.cn";
    link[LINK_HOME].shown  = L"d.5300.cn";
    link[LINK_GITHUB].text = L"GitHub";
    link[LINK_GITHUB].url  = L"https://github.com/dengcao/dcGetter";
    link[LINK_GITHUB].shown = L"github.com/dengcao/dcGetter";

    h   = S(16);
    y   = client.bottom - S(38);
    hdc = GetDC(hwnd);
    old = SelectObject(hdc, g.f_small);

    x = pad;
    {
        int i;
        for (i = 0; i < LINK_COUNT; i++) {
            SIZE ls, us;
            int  gap = S(5);

            GetTextExtentPoint32W(hdc, link[i].text,
                                  (int)wcslen(link[i].text), &ls);
            GetTextExtentPoint32W(hdc, link[i].shown,
                                  (int)wcslen(link[i].shown), &us);

            /* a little breathing room so neighbouring links never touch */
            if (i) x += S(18);

            SetRect(&link[i].label_rc, x, y, x + ls.cx, y + h);
            x += ls.cx + gap;
            SetRect(&link[i].url_rc, x, y, x + us.cx, y + h);
            x += us.cx;

            UnionRect(&link[i].hit_rc, &link[i].label_rc, &link[i].url_rc);
        }
    }

    SelectObject(hdc, old);
    ReleaseDC(hwnd, hdc);
}

/* ------------------------------------------------------------------ */
/* data collection                                                     */
/* ------------------------------------------------------------------ */

static void collect(void)
{
    memset(&g.info, 0, sizeof(g.info));
    plat_collect(&g.info);
    dcg_now_string(g.info.generated, sizeof(g.info.generated));
    dcg_machine_id(&g.info);

    u8_to_w(g.info.host, g.w_host, 128);
    u8_to_w(g.info.os, g.w_os, 128);
    u8_to_w(g.info.generated, g.w_time, 32);

    /* IP: first usable address of the primary adapter */
    {
        int i, j;
        const char *ip = NULL;
        const char *hint = NULL;

        for (i = 0; i < g.info.nic_count && !ip; i++) {
            if (g.info.nics[i].flags & NIC_LOOPBACK) continue;
            for (j = 0; j < g.info.nics[i].n4; j++) {
                if (!strncmp(g.info.nics[i].ipv4[j], "169.254.", 8)) continue;
                ip = g.info.nics[i].ipv4[j];
                hint = g.info.nics[i].desc;
                break;
            }
        }
        u8_to_w(ip ? ip : "--", g.w_ip, 64);
        u8_to_w(hint ? hint : "未检测到已连接的网卡", g.w_ip_hint, 200);
    }

    /* MAC + the adapter it came from */
    if (g.info.nic_count > 0) {
        u8_to_w(g.info.nics[0].mac, g.w_mac, 40);
        u8_to_w(g.info.nics[0].desc, g.w_mac_hint, 200);
    } else {
        u8_to_w("--", g.w_mac, 40);
        u8_to_w("未检测到网卡", g.w_mac_hint, 200);
    }

    /* disk serial + model */
    if (g.info.disk_count > 0) {
        const disk_t *d = &g.info.disks[0];
        u8_to_w(d->serial, g.w_disk, 96);
        if (d->serial_from_volume)
            u8_to_w("卷序列号（以管理员身份运行可读取硬盘出厂序列号）",
                    g.w_disk_hint, 200);
        else
            u8_to_w(d->model, g.w_disk_hint, 200);
    } else {
        u8_to_w("--", g.w_disk, 96);
        u8_to_w("未读取到硬盘（可能需要管理员权限）", g.w_disk_hint, 200);
    }
}

/* ------------------------------------------------------------------ */
/* clipboard                                                           */
/* ------------------------------------------------------------------ */

static void set_status(const wchar_t *text, COLORREF color)
{
    wcsncpy(g.w_status, text, 255);
    g.w_status[255] = 0;
    g.status_color = color;
}

static void copy_text(HWND hwnd, const wchar_t *text, int btn_index)
{
    size_t len = wcslen(text);
    HGLOBAL h;
    wchar_t *d;

    if (len == 0) {
        set_status(L"没有可复制的内容", RGB(0xB4, 0x23, 0x18));
        return;
    }

    h = GlobalAlloc(GMEM_MOVEABLE, (len + 1) * sizeof(wchar_t));
    if (!h) {
        set_status(L"内存不足，复制失败", RGB(0xB4, 0x23, 0x18));
        return;
    }
    d = (wchar_t *)GlobalLock(h);
    memcpy(d, text, (len + 1) * sizeof(wchar_t));
    GlobalUnlock(h);

    if (!OpenClipboard(hwnd)) {
        GlobalFree(h);
        set_status(L"无法访问剪贴板，请重试", RGB(0xB4, 0x23, 0x18));
        return;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, h)) {
        GlobalFree(h);
        CloseClipboard();
        set_status(L"写入剪贴板失败", RGB(0xB4, 0x23, 0x18));
        return;
    }
    CloseClipboard();

    g.flash = btn_index;
    set_status(L"已复制到剪贴板", C_OK);
    SetTimer(hwnd, 1, 2000, NULL);
}

/* Build the full plain-text report, same shape as the CLI's output. */
static void build_report(wchar_t *out, int cch)
{
    int i, j, n = 0;

    n += _snwprintf(out + n, cch - n, L"dcGetter 本机信息\r\n");
    n += _snwprintf(out + n, cch - n, L"主机名: %s\r\n", g.w_host);
    n += _snwprintf(out + n, cch - n, L"操作系统: %s\r\n", g.w_os);
    n += _snwprintf(out + n, cch - n, L"采集时间: %s\r\n\r\n", g.w_time);

    n += _snwprintf(out + n, cch - n, L"IP 地址: %s\r\n", g.w_ip);
    n += _snwprintf(out + n, cch - n, L"MAC 地址: %s\r\n", g.w_mac);
    n += _snwprintf(out + n, cch - n, L"硬盘序列号: %s\r\n", g.w_disk);

    /* every adapter, so the receiver can see the full picture */
    if (g.info.nic_count > 1) {
        n += _snwprintf(out + n, cch - n, L"\r\n全部网卡:\r\n");
        for (i = 0; i < g.info.nic_count && n < cch - 200; i++) {
            wchar_t desc[200], mac[40], ip[64];
            u8_to_w(g.info.nics[i].desc, desc, 200);
            u8_to_w(g.info.nics[i].mac, mac, 40);
            u8_to_w(g.info.nics[i].n4 > 0 ? g.info.nics[i].ipv4[0] : "",
                    ip, 64);
            n += _snwprintf(out + n, cch - n, L"  %s  %s  %s\r\n",
                            desc, mac, ip);
            for (j = 1; j < g.info.nics[i].n4 && n < cch - 80; j++) {
                u8_to_w(g.info.nics[i].ipv4[j], ip, 64);
                n += _snwprintf(out + n, cch - n, L"    %s\r\n", ip);
            }
        }
    }

    if (g.info.disk_count > 0 && n < cch - 200) {
        n += _snwprintf(out + n, cch - n, L"\r\n硬盘:\r\n");
        for (i = 0; i < g.info.disk_count && n < cch - 160; i++) {
            wchar_t model[96], ser[96], bus[32];
            u8_to_w(g.info.disks[i].model, model, 96);
            u8_to_w(g.info.disks[i].serial, ser, 96);
            u8_to_w(g.info.disks[i].bus, bus, 32);
            n += _snwprintf(out + n, cch - n, L"  %s  %s  %s\r\n",
                            model, ser, bus);
        }
    }

    if (n < cch - 80) {
        wchar_t mid[40];
        u8_to_w(g.info.machine_id, mid, 40);
        n += _snwprintf(out + n, cch - n, L"\r\n本机标识: %s\r\n", mid);
    }
    if (n < cch - 40)
        n += _snwprintf(out + n, cch - n, L"%s\r\n", L"http://d.5300.cn");

    out[cch - 1] = 0;
}

/* ------------------------------------------------------------------ */
/* drawing primitives                                                  */
/* ------------------------------------------------------------------ */

static void fill_round_rect(HDC hdc, RECT rc, int radius, COLORREF fill,
                            COLORREF border)
{
    HBRUSH  br = CreateSolidBrush(fill);
    HPEN    pen;
    HGDIOBJ ob, op;

    pen = CreatePen(PS_SOLID, 1, border);
    ob = SelectObject(hdc, br);
    op = SelectObject(hdc, pen);

    /* RoundRect paints with the brush inside and the pen on the outline;
     * passing one pixel more keeps the right/bottom edge visible. */
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom,
              radius * 2, radius * 2);

    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

static void draw_text(HDC hdc, HFONT f, COLORREF color, const wchar_t *s,
                      RECT rc, UINT flags)
{
    HGDIOBJ old = SelectObject(hdc, f);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, color);
    DrawTextW(hdc, s, -1, &rc, flags);
    SelectObject(hdc, old);
}

/* ------------------------------------------------------------------ */
/* painting                                                            */
/* ------------------------------------------------------------------ */

static void paint_card(HDC hdc, int top, const wchar_t *label,
                       const wchar_t *value, const wchar_t *hint,
                       const button_t *btn)
{
    RECT rc, tr;
    int  pad = S(PAD);

    SetRect(&rc, pad, S(top), pad + S(CARD_W), S(top) + S(CARD_H));
    fill_round_rect(hdc, rc, S(10), C_CARD, C_BORDER);

    /* label */
    SetRect(&tr, rc.left + S(18), rc.top + S(12),
            rc.right - S(100), rc.top + S(32));
    draw_text(hdc, g.f_label, C_MUTED, label, tr,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER);

    /* value: the star of the show */
    SetRect(&tr, rc.left + S(18), rc.top + S(30),
            rc.right - S(96), rc.top + S(68));
    draw_text(hdc, g.f_value, C_TEXT, value, tr,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS |
              DT_NOPREFIX);

    /* hint under the value, clipped so it never collides with the button */
    SetRect(&tr, rc.left + S(18), rc.top + S(68),
            rc.right - S(96), rc.bottom - S(4));
    draw_text(hdc, g.f_small, C_MUTED, hint, tr,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS |
              DT_NOPREFIX);

    (void)btn;
}

static void paint_button(HDC hdc, const button_t *b, int index)
{
    COLORREF face, text;
    int      radius = S(b->compact ? 6 : 8);
    const wchar_t *label = b->label;

    if (g.flash == index && !b->primary)
        label = L"已复制";

    if (b->primary) {
        face = C_ACCENT;
        text = RGB(0xFF, 0xFF, 0xFF);
        if (g.pressed == index)      face = C_ACCENT_LO;
        else if (g.hover == index)   face = C_ACCENT_HI;
        if (g.flash == index) {
            face = C_OK;
            label = L"已复制";
        }
    } else {
        face = C_GHOST;
        text = C_TEXT;
        if (g.pressed == index)      face = C_GHOST_LO;
        else if (g.hover == index)   face = C_GHOST_HI;
        if (g.flash == index) {
            face  = RGB(0xE8, 0xF5, 0xEC);
            text  = C_OK;
        }
    }

    fill_round_rect(hdc, b->rc, radius, face, b->compact ? C_BORDER : face);

    {
        RECT tr = b->rc;
        draw_text(hdc, b->compact ? g.f_btn_sm : g.f_btn, text, label, tr,
                  DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    }
}

static void paint(HWND hwnd, HDC target)
{
    RECT        client;
    HDC         mem;
    HBITMAP     bmp, old_bmp;
    button_t    btn[BTN_COUNT];
    int         i;
    RECT        rc;

    GetClientRect(hwnd, &client);

    /* Double buffering: without it the cards flicker on every mouse move
     * because the whole window is custom drawn. */
    mem = CreateCompatibleDC(target);
    bmp = CreateCompatibleBitmap(target, client.right, client.bottom);
    old_bmp = (HBITMAP)SelectObject(mem, bmp);

    /* background */
    {
        HBRUSH br = CreateSolidBrush(C_BG);
        FillRect(mem, &client, br);
        DeleteObject(br);
    }

    layout(btn);

    /* header */
    SetRect(&rc, S(PAD), S(18), client.right - S(PAD), S(52));
    draw_text(mem, g.f_title, C_TEXT, L"dcGetter", rc,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

    SetRect(&rc, S(PAD), S(56), client.right - S(PAD), S(78));
    {
        wchar_t sub[300];
        _snwprintf(sub, 300, L"%s    ·    %s", g.w_host, g.w_os);
        sub[299] = 0;
        draw_text(mem, g.f_sub, C_MUTED, sub, rc,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS |
                  DT_NOPREFIX);
    }

    /* cards */
    {
        struct {
            int top;
            const wchar_t *label;
            const wchar_t *value;
            const wchar_t *hint;
        } cards[3];

        cards[0].top = CARD1_Y; cards[0].label = L"IP 地址";
        cards[0].value = g.w_ip;   cards[0].hint = g.w_ip_hint;
        cards[1].top = CARD2_Y; cards[1].label = L"网卡 MAC 地址";
        cards[1].value = g.w_mac;  cards[1].hint = g.w_mac_hint;
        cards[2].top = CARD3_Y; cards[2].label = L"硬盘序列号";
        cards[2].value = g.w_disk; cards[2].hint = g.w_disk_hint;

        for (i = 0; i < 3; i++)
            paint_card(mem, cards[i].top, cards[i].label, cards[i].value,
                       cards[i].hint, &btn[BTN_COPY_IP + i]);
    }

    /* buttons */
    for (i = 0; i < BTN_COUNT; i++)
        paint_button(mem, &btn[i], i);

    /* status line */
    SetRect(&rc, S(PAD), S(ACTION_Y) + S(BTN_H) + S(10),
            client.right - S(PAD), S(ACTION_Y) + S(BTN_H) + S(30));
    draw_text(mem, g.f_small,
              g.w_status[0] ? g.status_color : C_MUTED,
              g.w_status[0] ? g.w_status : L"", rc,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS |
              DT_NOPREFIX);

    /* footer: privacy note, then the two clickable links */
    SetRect(&rc, S(PAD), client.bottom - S(58),
            client.right - S(PAD), client.bottom - S(42));
    draw_text(mem, g.f_small, C_MUTED,
              L"全部处理都在本机完成，不联网、不上传任何数据", rc,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

    {
        link_t link[LINK_COUNT];
        int    i;

        layout_links(link, hwnd);
        for (i = 0; i < LINK_COUNT; i++) {
            int      active = (g.hover_link == i);
            COLORREF color  = active ? C_ACCENT : C_MUTED;

            draw_text(mem, g.f_small, color, link[i].text, link[i].label_rc,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
            draw_text(mem, g.f_small, color, link[i].shown, link[i].url_rc,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

            /* Underline only on hover so the footer stays quiet.  The line
             * spans exactly the measured URL width. */
            if (active) {
                HPEN    pen = CreatePen(PS_SOLID, 1, C_ACCENT);
                HGDIOBJ op  = SelectObject(mem, pen);
                int     uy  = link[i].url_rc.bottom - S(3);

                MoveToEx(mem, link[i].url_rc.left, uy, NULL);
                LineTo(mem, link[i].url_rc.right, uy);
                SelectObject(mem, op);
                DeleteObject(pen);
            }
        }
    }

    BitBlt(target, 0, 0, client.right, client.bottom, mem, 0, 0, SRCCOPY);

    SelectObject(mem, old_bmp);
    DeleteObject(bmp);
    DeleteDC(mem);
}

/* ------------------------------------------------------------------ */
/* hit testing / interaction                                           */
/* ------------------------------------------------------------------ */

static int hit_test(POINT pt, HWND hwnd)
{
    button_t btn[BTN_COUNT];
    link_t   link[LINK_COUNT];
    int i;

    layout(btn);
    for (i = 0; i < BTN_COUNT; i++) {
        if (PtInRect(&btn[i].rc, pt)) return i;
    }

    /* Links count as hits too: index them past the buttons so the caller
     * can tell them apart (see LINK_HIT_BASE). */
    layout_links(link, hwnd);
    for (i = 0; i < LINK_COUNT; i++) {
        if (PtInRect(&link[i].hit_rc, pt)) return LINK_HIT_BASE + i;
    }
    return -1;
}

/* Open a URL in the default browser. */
static void open_url(HWND hwnd, const wchar_t *url)
{
    HINSTANCE rc = ShellExecuteW(hwnd, L"open", url, NULL, NULL, SW_SHOWNORMAL);

    /* ShellExecute returns a value > 32 on success. */
    if ((INT_PTR)rc <= 32)
        set_status(L"无法打开浏览器，请手动访问 d.5300.cn", RGB(0xB4, 0x23, 0x18));
    else
        set_status(L"已在浏览器中打开", C_OK);
}

static void do_action(HWND hwnd, int index)
{
    if (index >= LINK_HIT_BASE) {
        int which = index - LINK_HIT_BASE;
        open_url(hwnd, which == LINK_GITHUB
                 ? L"https://github.com/dengcao/dcGetter"
                 : L"http://d.5300.cn");
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    switch (index) {
    case BTN_COPY_IP:
        copy_text(hwnd, g.w_ip, BTN_COPY_IP);
        break;
    case BTN_COPY_MAC:
        copy_text(hwnd, g.w_mac, BTN_COPY_MAC);
        break;
    case BTN_COPY_DISK:
        copy_text(hwnd, g.w_disk, BTN_COPY_DISK);
        break;
    case BTN_COPY_ALL: {
        wchar_t *buf = (wchar_t *)malloc(8192 * sizeof(wchar_t));
        if (!buf) { set_status(L"内存不足", RGB(0xB4, 0x23, 0x18)); break; }
        build_report(buf, 8192);
        copy_text(hwnd, buf, BTN_COPY_ALL);
        free(buf);
        break;
    }
    case BTN_REFRESH:
        collect();
        set_status(L"已刷新", C_OK);
        SetTimer(hwnd, 1, 2000, NULL);
        break;
    case BTN_SAVE: {
        OPENFILENAMEW ofn;
        wchar_t path[MAX_PATH];
        wchar_t *buf;

        path[0] = 0;
        memset(&ofn, 0, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner   = hwnd;
        ofn.lpstrFilter = L"文本文件 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
        ofn.lpstrFile   = path;
        ofn.nMaxFile    = MAX_PATH;
        ofn.lpstrDefExt = L"txt";
        ofn.Flags       = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

        if (!GetSaveFileNameW(&ofn)) break;

        buf = (wchar_t *)malloc(8192 * sizeof(wchar_t));
        if (!buf) { set_status(L"内存不足", RGB(0xB4, 0x23, 0x18)); break; }
        build_report(buf, 8192);

        {
            HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (f == INVALID_HANDLE_VALUE) {
                set_status(L"无法写入该文件", RGB(0xB4, 0x23, 0x18));
            } else {
                DWORD written = 0;
                /* UTF-16LE with BOM: Notepad on every Windows since XP
                 * detects this without the user picking an encoding. */
                WORD bom = 0xFEFF;
                WriteFile(f, &bom, sizeof(bom), &written, NULL);
                WriteFile(f, buf, (DWORD)(wcslen(buf) * sizeof(wchar_t)),
                          &written, NULL);
                CloseHandle(f);
                set_status(L"已保存", C_OK);
                SetTimer(hwnd, 1, 2000, NULL);
            }
        }
        free(buf);
        break;
    }
    default:
        break;
    }
    InvalidateRect(hwnd, NULL, FALSE);
}

/* ------------------------------------------------------------------ */
/* window procedure                                                    */
/* ------------------------------------------------------------------ */

static const wchar_t *WND_CLASS = L"dcGetterGuiWnd";

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g.scale = 100;
        {
            HDC hdc = GetDC(hwnd);
            int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
            ReleaseDC(hwnd, hdc);
            if (dpi > 0) g.scale = (dpi * 100) / 96;
        }
        init_palette();
        build_fonts();
        g.hover = g.pressed = g.flash = g.hover_link = -1;
        collect();
        set_status(L"", C_MUTED);
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        paint(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;   /* paint() fills the whole client area */

    case WM_MOUSEMOVE: {
        POINT pt;
        int   hit;

        pt.x = GET_X_LPARAM(lp);
        pt.y = GET_Y_LPARAM(lp);
        hit = hit_test(pt, hwnd);

        /* split the result back into "button hover" and "link hover" */
        {
            int btn_hit  = (hit >= 0 && hit < LINK_HIT_BASE) ? hit : -1;
            int link_hit = (hit >= LINK_HIT_BASE) ? hit - LINK_HIT_BASE : -1;

            if (btn_hit != g.hover || link_hit != g.hover_link) {
                g.hover      = btn_hit;
                g.hover_link = link_hit;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        SetCursor(LoadCursor(NULL, hit >= 0 ? IDC_HAND : IDC_ARROW));

        if (!g.tracking) {
            TRACKMOUSEEVENT tme;
            tme.cbSize    = sizeof(tme);
            tme.dwFlags   = TME_LEAVE;
            tme.hwndTrack = hwnd;
            tme.dwHoverTime = 0;
            TrackMouseEvent(&tme);
            g.tracking = 1;
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        g.tracking = 0;
        if (g.hover != -1 || g.hover_link != -1) {
            g.hover = -1;
            g.hover_link = -1;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_LBUTTONDOWN: {
        POINT pt;
        pt.x = GET_X_LPARAM(lp);
        pt.y = GET_Y_LPARAM(lp);
        g.pressed = hit_test(pt, hwnd);
        if (g.pressed >= 0) {
            SetCapture(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_LBUTTONUP: {
        int was = g.pressed;

        if (was >= 0) ReleaseCapture();
        g.pressed = -1;

        if (was >= 0) {
            POINT pt;
            pt.x = GET_X_LPARAM(lp);
            pt.y = GET_Y_LPARAM(lp);
            if (hit_test(pt, hwnd) == was)
                do_action(hwnd, was);
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    case WM_TIMER:
        if (wp == 1) {
            KillTimer(hwnd, 1);
            g.flash = -1;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            DestroyWindow(hwnd);
        } else if (wp == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            do_action(hwnd, BTN_COPY_ALL);
        } else if (wp == VK_F5) {
            do_action(hwnd, BTN_REFRESH);
        }
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO *mmi = (MINMAXINFO *)lp;
        mmi->ptMinTrackSize.x = S(WIN_W) + 16;
        mmi->ptMinTrackSize.y = S(WIN_H) + 60;
        return 0;
    }

    case WM_DESTROY:
        destroy_fonts();
        PostQuitMessage(0);
        return 0;

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* ------------------------------------------------------------------ */
/* entry point                                                         */
/* ------------------------------------------------------------------ */

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, LPWSTR cmdline, int show)
{
    WNDCLASSEXW wc;
    HWND        hwnd;
    MSG         msg;
    RECT        rc;
    HICON       icon;

    (void)prev;
    (void)cmdline;

    /* Correct metrics on a high DPI display.  XP lacks the API, so it is
     * resolved dynamically and simply skipped there. */
    {
        typedef BOOL (WINAPI *set_aware_fn)(void);
        HMODULE user32 = GetModuleHandleA("user32.dll");
        set_aware_fn fn = user32
            ? (set_aware_fn)(void *)GetProcAddress(user32, "SetProcessDPIAware")
            : NULL;
        if (fn) fn();
    }

    icon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);

    memset(&wc, 0, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc   = wnd_proc;
    wc.hInstance     = inst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon         = icon;
    wc.hIconSm       = icon;
    wc.hbrBackground = NULL;
    wc.lpszClassName = WND_CLASS;

    if (!RegisterClassExW(&wc)) return 1;

    /* The size below is the *client* area; grow it to include the frame so
     * the cards keep their proportions on every Windows version. */
    SetRect(&rc, 0, 0, MulDiv(WIN_W, 100, 100), WIN_H);
    {
        HDC hdc = GetDC(NULL);
        int dpi = GetDeviceCaps(hdc, LOGPIXELSY);
        ReleaseDC(NULL, hdc);
        rc.right  = (WIN_W * (dpi > 0 ? dpi : 96)) / 96;
        rc.bottom = (WIN_H * (dpi > 0 ? dpi : 96)) / 96;
    }
    AdjustWindowRectEx(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                       WS_MINIMIZEBOX, FALSE, 0);

    hwnd = CreateWindowExW(
        0, WND_CLASS, L"dcGetter - 本机信息",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, inst, NULL);

    if (!hwnd) return 1;

    ShowWindow(hwnd, show ? show : SW_SHOWNORMAL);
    UpdateWindow(hwnd);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
