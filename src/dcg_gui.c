/*
 * dcGetter - Windows graphical front end.
 *
 * Pure Win32 + GDI, no comctl32 v6, no GDI+, no MSIMG32: everything used
 * here exists on Windows XP.  The UI is drawn by hand so the same binary
 * looks identical from XP through 11 instead of degrading to the grey
 * Windows 95 widgets an unthemed common-controls build produces.
 *
 * Four cards (LAN IP / public IP / adapter / disk).  Each card shows every
 * device rather than just the first one, because a normal machine has several
 * adapters and several disks.  A settings panel toggles the interface
 * language and the optional public-IP lookup.
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#define WIN32_LEAN_AND_MEAN

#include "dcg.h"
#include "dcg_i18n.h"

#include <windows.h>
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* palette                                                             */
/* ------------------------------------------------------------------ */

static COLORREF C_BG, C_CARD, C_BORDER, C_TEXT, C_MUTED;
static COLORREF C_ACCENT, C_ACCENT_HI, C_ACCENT_LO;
static COLORREF C_GHOST, C_GHOST_HI, C_GHOST_LO;
static COLORREF C_OK, C_DANGER, C_PILL;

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
    C_DANGER    = RGB(0xB4, 0x23, 0x18);
    C_PILL      = RGB(0xEE, 0xF2, 0xFB);
}

/* ------------------------------------------------------------------ */
/* geometry (logical pixels, scaled by the DPI factor)                 */
/* ------------------------------------------------------------------ */

#define WIN_W      620
#define PAD        24
#define CARD_GAP   10
#define BTN_H      38
#define CARD_W     (WIN_W - PAD * 2)
#define ACTION_H   38
#define FOOTER_H   62
#define SET_BTN_W  82

enum {
    BTN_COPY_LAN = 0,
    BTN_COPY_WAN,
    BTN_COPY_NIC,
    BTN_COPY_DISK,
    BTN_COPY_ALL,
    BTN_REFRESH,
    BTN_SAVE,
    BTN_LANG,
    BTN_SETTINGS,
    BTN_COUNT
};

/* settings panel hit targets */
enum {
    SB_OK = 100,
    SB_WAN_TOGGLE,
    SB_LANG_ZH,
    SB_LANG_EN,
    SB_COUNT
};

typedef struct {
    RECT           rc;
    int            primary;
    int            compact;
    const wchar_t *label;
} button_t;

typedef struct {
    RECT           label_rc;
    RECT           url_rc;
    RECT           hit_rc;
    const wchar_t *text;
    const wchar_t *url;
    const wchar_t *shown;
} link_t;

#define LINK_HOME    0
#define LINK_GITHUB  1
#define LINK_GITEE   2
#define LINK_COUNT   3
#define LINK_HIT_BASE 1000

typedef struct {
    RECT rc;
    int  top;
    int  height;
    int  rows;
} card_t;

typedef struct {
    info_t   info;
    int      scale;
    int      hover;
    int      pressed;
    int      flash;
    int      hover_link;
    int      tracking;

    volatile LONG wan_state;   /* 0 = running, 1 = ok, -1 = failed */
    int      net_online;
    int      wan_loading;
    int      settings_open;

    HFONT    f_title;
    HFONT    f_sub;
    HFONT    f_label;
    HFONT    f_value;
    HFONT    f_small;
    HFONT    f_btn;
    HFONT    f_btn_sm;

    wchar_t  w_host[128];
    wchar_t  w_os[128];
    wchar_t  w_time[32];
    wchar_t  w_lan[64];
    wchar_t  w_lan_hint[220];
    wchar_t  w_wan[64];
    wchar_t  w_wan_hint[220];
    wchar_t  w_status[256];
    COLORREF status_color;

    wchar_t  nic_value[MAX_NICS][200];
    wchar_t  nic_hint[MAX_NICS][220];
    int      nic_rows;
    wchar_t  disk_value[MAX_DISKS][200];
    wchar_t  disk_hint[MAX_DISKS][220];
    int      disk_rows;

    card_t   cards[4];
    int      row_h;       /* fixed row height (never squeezed) */

    /* scrolling viewport for the card stack */
    int      view_top;
    int      view_bottom;
    int      content_h;   /* total virtual height of all cards */
    int      scroll_y;    /* current offset */
    int      scroll_max;  /* max offset */
    int      scroll_show;
    RECT     scroll_bar;
    RECT     caption_rc;  /* "开源仓库" label, not clickable */
    int      scroll_drag; /* 1 while dragging the thumb */
    int      scroll_drag_dy;

    int      action_y;
    int      content_bottom;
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
    HDC      hdc = GetDC(NULL);
    int      dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 96;

    if (hdc) ReleaseDC(NULL, hdc);
    if (dpi <= 0) dpi = 96;

    memset(&lf, 0, sizeof(lf));
    lf.lfHeight  = -MulDiv(pt, dpi, 72);
    lf.lfWeight  = bold ? FW_SEMIBOLD : FW_NORMAL;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = DEFAULT_QUALITY;
    lf.lfOutPrecision = OUT_TT_PRECIS;
    wcsncpy(lf.lfFaceName, face, LF_FACESIZE - 1);
    return CreateFontIndirectW(&lf);
}

static void build_fonts(void)
{
    const wchar_t *ui_face;
    const wchar_t *mono_face;

    ui_face = font_exists(L"Microsoft YaHei UI") ? L"Microsoft YaHei UI"
            : font_exists(L"Microsoft YaHei")    ? L"Microsoft YaHei"
            : L"SimSun";
    mono_face = font_exists(L"Consolas") ? L"Consolas" : L"Courier New";

    g.f_title  = make_font(ui_face, 21, 1);
    g.f_sub    = make_font(ui_face, 10, 0);
    g.f_label  = make_font(ui_face, 9,  0);
    g.f_small  = make_font(ui_face, 8,  0);
    g.f_btn    = make_font(ui_face, 10, 1);
    g.f_btn_sm = make_font(ui_face, 9,  0);
    g.f_value  = make_font(mono_face, 14, 1);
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

/*
 * Layout is driven by the client height, not by a fixed wish.  The action row
 * and the footer are anchored to the bottom, and the cards get whatever space
 * is left over; their row height shrinks (within limits) so that everything
 * stays on screen even on a 768-pixel-tall laptop where six adapters would
 * otherwise push the buttons out of reach.
 */
#define HEADER_H   S(96)
#define FOOT_H     S(64)
#define STATUS_H   S(24)
#define CARD_HEAD  S(24)
#define CARD_PAD   S(8)

/*
 * Generous, fixed row height.  Shrinking rows to make everything fit was a
 * mistake: at 26px the value and its hint line collided on a small laptop.
 * The cards now always use ROW_H and the content area scrolls instead, which
 * keeps the spacing identical on a 768px screen and a 1440px one.
 */
#define ROW_H      S(52)
#define SCROLL_W   S(12)

static void compute_layout(HWND hwnd)
{
    RECT client;
    int  i;
    int  y;

    GetClientRect(hwnd, &client);
    if (client.bottom <= 0) client.bottom = S(760);

    g.cards[0].rows = 1;
    g.cards[1].rows = 1;
    g.cards[2].rows = g.nic_rows  > 0 ? g.nic_rows  : 1;
    g.cards[3].rows = g.disk_rows > 0 ? g.disk_rows : 1;

    g.row_h = ROW_H;

    /*
     * The scroll viewport starts below the header and ends above the action
     * row.  Cards are laid out in virtual coordinates starting at 0, so the
     * same geometry works scrolled or not.
     */
    g.view_top    = HEADER_H;
    g.view_bottom = client.bottom - FOOT_H - STATUS_H - S(ACTION_H) - S(6);
    if (g.view_bottom < g.view_top + S(80))
        g.view_bottom = g.view_top + S(80);

    y = 0;
    for (i = 0; i < 4; i++) {
        int h = CARD_HEAD + g.cards[i].rows * g.row_h + CARD_PAD;

        g.cards[i].top    = y;
        g.cards[i].height = h;
        y += h + (i + 1 < 4 ? S(CARD_GAP) : 0);
    }

    g.content_h = y;                        /* total virtual height */
    g.content_bottom = client.bottom;

    /* clamp the scroll offset to the real range */
    {
        int visible = g.view_bottom - g.view_top;
        int maxofs  = g.content_h - visible;

        if (maxofs < 0) maxofs = 0;
        if (g.scroll_y > maxofs) g.scroll_y = maxofs;
        if (g.scroll_y < 0) g.scroll_y = 0;
        g.scroll_max = maxofs;
    }

    /* a scrollbar is only needed when the cards do not fit */
    g.scroll_show = (g.scroll_max > 0);

    {
        /* Sit just inside the card column so the bar is always on screen:
         * PAD + CARD_W is the card right edge, and on a 620px client that
         * leaves room for the bar plus a small gap. */
        int right = S(PAD) + S(CARD_W);
        SetRect(&g.scroll_bar,
                right - SCROLL_W - S(2), g.view_top + S(4),
                right - S(2), g.view_bottom - S(4));
    }

    /* action row sits above the status line and the footer, both bottom-anchored */
    g.action_y = client.bottom - FOOT_H - STATUS_H - S(ACTION_H);
}

/* Map a virtual y inside the card stack to a client y. */
static int view_y(int vy, HWND hwnd)
{
    (void)hwnd;
    return g.view_top + vy - g.scroll_y;
}

/* Scroll so that a client point falls inside the viewport. */
static void scroll_to(HWND hwnd, int new_ofs)
{
    if (new_ofs < 0) new_ofs = 0;
    if (new_ofs > g.scroll_max) new_ofs = g.scroll_max;
    if (new_ofs == g.scroll_y) return;
    g.scroll_y = new_ofs;
    InvalidateRect(hwnd, NULL, FALSE);
}

static void layout(button_t btn[BTN_COUNT], HWND hwnd)
{
    int btn_w = S(70);
    int btn_h = S(26);
    int pad   = S(PAD);
    int i;

    memset(btn, 0, sizeof(button_t) * BTN_COUNT);

    for (i = 0; i < 4; i++) {
        int idx = BTN_COPY_LAN + i;
        btn[idx].rc.left   = pad + S(CARD_W) - S(16) - btn_w
                             - (g.scroll_show ? SCROLL_W + S(4) : 0);
        /* cards live in virtual space: shift into client space here */
        btn[idx].rc.top    = view_y(g.cards[i].top, hwnd) + S(10);
        btn[idx].rc.right  = btn[idx].rc.left + btn_w;
        btn[idx].rc.bottom = btn[idx].rc.top + btn_h;
        btn[idx].compact   = 1;
        btn[idx].label     = tr(T_BTN_COPY);
    }

    btn[BTN_COPY_ALL].rc.left   = pad;
    btn[BTN_COPY_ALL].rc.top    = g.action_y;
    btn[BTN_COPY_ALL].rc.right  = pad + S(160);
    btn[BTN_COPY_ALL].rc.bottom = g.action_y + S(ACTION_H);
    btn[BTN_COPY_ALL].primary   = 1;
    btn[BTN_COPY_ALL].label     = tr(T_BTN_COPY_ALL);

    btn[BTN_REFRESH].rc.left   = btn[BTN_COPY_ALL].rc.right + S(8);
    btn[BTN_REFRESH].rc.top    = g.action_y;
    btn[BTN_REFRESH].rc.right  = btn[BTN_REFRESH].rc.left + S(82);
    btn[BTN_REFRESH].rc.bottom = g.action_y + S(ACTION_H);
    btn[BTN_REFRESH].label     = tr(T_BTN_REFRESH);

    btn[BTN_SAVE].rc.left   = btn[BTN_REFRESH].rc.right + S(8);
    btn[BTN_SAVE].rc.top    = g.action_y;
    btn[BTN_SAVE].rc.right  = btn[BTN_SAVE].rc.left + S(86);
    btn[BTN_SAVE].rc.bottom = g.action_y + S(ACTION_H);
    btn[BTN_SAVE].label     = tr(T_BTN_SAVE);

    btn[BTN_LANG].rc.right  = pad + S(CARD_W);
    btn[BTN_LANG].rc.left   = btn[BTN_LANG].rc.right - S(52);
    btn[BTN_LANG].rc.top    = g.action_y;
    btn[BTN_LANG].rc.bottom = g.action_y + S(ACTION_H);
    btn[BTN_LANG].label     = tr(T_BTN_LANG);

    btn[BTN_SETTINGS].rc.right  = btn[BTN_LANG].rc.left - S(8);
    btn[BTN_SETTINGS].rc.left   = btn[BTN_SETTINGS].rc.right - S(SET_BTN_W);
    btn[BTN_SETTINGS].rc.top    = g.action_y;
    btn[BTN_SETTINGS].rc.bottom = g.action_y + S(ACTION_H);
    btn[BTN_SETTINGS].label     = tr(T_BTN_SETTINGS);

    (void)hwnd;
}

static void layout_links(link_t link[LINK_COUNT], HWND hwnd)
{
    RECT     client;
    HDC      hdc;
    HGDIOBJ  old;
    int      h, pad = S(PAD);
    int      gap     = S(5);      /* label -> url          */
    int      between = S(16);     /* link -> next link     */
    int      base_y;

    GetClientRect(hwnd, &client);
    memset(link, 0, sizeof(link_t) * LINK_COUNT);

    /*
     * Two rows, because three link groups do not fit on one line at the
     * default width:
     *
     *   官网  d.5300.cn
     *   开源仓库  GitHub  github.com/...   Gitee  gitee.com/...
     *
     * The repository row is indented under the "开源仓库" caption so the two
     * rows read as a hierarchy rather than as a run-on footer.
     */
    link[LINK_HOME].text    = tr(T_LINK_HOME);
    link[LINK_HOME].url     = L"http://d.5300.cn";
    link[LINK_HOME].shown   = L"d.5300.cn";

    link[LINK_GITHUB].text  = L"GitHub";
    link[LINK_GITHUB].url   = L"https://github.com/dengcao/dcGetter";
    link[LINK_GITHUB].shown = L"github.com/dengcao/dcGetter";

    link[LINK_GITEE].text   = L"Gitee";
    link[LINK_GITEE].url    = L"https://gitee.com/dengzhenhua/dcGetter";
    link[LINK_GITEE].shown  = L"gitee.com/dengzhenhua/dcGetter";

    h      = S(15);
    /* two rows only: the privacy note now shares row 1 with 官网 */
    base_y = client.bottom - S(16) - h;      /* bottom row (= row 2) */

    hdc = GetDC(hwnd);
    old = SelectObject(hdc, g.f_small);

    /* row 1: 官网 */
    {
        SIZE ls, us;

        GetTextExtentPoint32W(hdc, link[LINK_HOME].text,
                              (int)wcslen(link[LINK_HOME].text), &ls);
        GetTextExtentPoint32W(hdc, link[LINK_HOME].shown,
                              (int)wcslen(link[LINK_HOME].shown), &us);

        SetRect(&link[LINK_HOME].label_rc, pad,
                base_y - h - S(6) - h, pad + ls.cx,
                base_y - h - S(6));
        SetRect(&link[LINK_HOME].url_rc, pad + ls.cx + gap,
                link[LINK_HOME].label_rc.top,
                pad + ls.cx + gap + us.cx,
                link[LINK_HOME].label_rc.bottom);
        UnionRect(&link[LINK_HOME].hit_rc, &link[LINK_HOME].label_rc,
                  &link[LINK_HOME].url_rc);
    }

    /* row 2: caption + GitHub + Gitee */
    {
        SIZE cs;
        int  x;

        GetTextExtentPoint32W(hdc, tr(T_LINK_REPO),
                              (int)wcslen(tr(T_LINK_REPO)), &cs);

        x = pad;

        /* The caption is a plain label, not a link. */
        SetRect(&g.caption_rc, x, base_y, x + cs.cx, base_y + h);
        x += cs.cx + S(10);

        {
            int i;
            int idx[2];
            idx[0] = LINK_GITHUB;
            idx[1] = LINK_GITEE;

            for (i = 0; i < 2; i++) {
                SIZE ls, us;
                int  k = idx[i];

                GetTextExtentPoint32W(hdc, link[k].text,
                                      (int)wcslen(link[k].text), &ls);
                GetTextExtentPoint32W(hdc, link[k].shown,
                                      (int)wcslen(link[k].shown), &us);

                if (i) x += between;

                SetRect(&link[k].label_rc, x, base_y, x + ls.cx, base_y + h);
                x += ls.cx + gap;
                SetRect(&link[k].url_rc, x, base_y, x + us.cx, base_y + h);
                x += us.cx;

                UnionRect(&link[k].hit_rc, &link[k].label_rc,
                          &link[k].url_rc);
            }
        }
    }

    SelectObject(hdc, old);
    ReleaseDC(hwnd, hdc);
}

/* ------------------------------------------------------------------ */
/* data                                                               */
/* ------------------------------------------------------------------ */

static void prepare_rows(void)
{
    int i;

    g.nic_rows  = 0;
    g.disk_rows = 0;

    for (i = 0; i < g.info.nic_count && g.nic_rows < MAX_NICS; i++) {
        const nic_t *n = &g.info.nics[i];
        wchar_t desc[200];
        wchar_t ip[64];
        int     r;

        if (n->flags & NIC_LOOPBACK) continue;
        if (!n->mac[0]) continue;

        r = g.nic_rows;
        u8_to_w(n->mac, g.nic_value[r], 200);
        u8_to_w(n->desc, desc, 200);
        u8_to_w(n->n4 > 0 ? n->ipv4[0] : "", ip, 64);

        if (ip[0])
            _snwprintf(g.nic_hint[r], 220, L"%s  \u00b7  %s", desc, ip);
        else
            _snwprintf(g.nic_hint[r], 220, L"%s", desc);
        g.nic_hint[r][219] = 0;
        g.nic_rows++;
    }

    for (i = 0; i < g.info.disk_count && g.disk_rows < MAX_DISKS; i++) {
        const disk_t *d = &g.info.disks[i];
        wchar_t model[96];
        wchar_t bus[32];
        char    hb[32];
        wchar_t human[32];
        int     r;

        if (!d->serial[0] || !strcmp(d->serial, "--")) continue;

        r = g.disk_rows;
        u8_to_w(d->serial, g.disk_value[r], 200);
        u8_to_w(d->model, model, 96);
        u8_to_w(d->bus, bus, 32);
        dcg_human_size(d->bytes, hb, sizeof(hb));
        u8_to_w(hb, human, 32);

        if (d->serial_from_volume)
            _snwprintf(g.disk_hint[r], 220, L"%s  \u00b7  \u5377\u5e8f\u5217\u53f7",
                       model);
        else if (d->bytes)
            _snwprintf(g.disk_hint[r], 220, L"%s  \u00b7  %s  \u00b7  %s",
                       model, bus, human);
        else
            _snwprintf(g.disk_hint[r], 220, L"%s  \u00b7  %s", model, bus);
        g.disk_hint[r][219] = 0;
        g.disk_rows++;
    }
}

static void prepare_texts(void)
{
    int i, j;
    const char *ip = NULL;
    const char *hint = NULL;

    u8_to_w(g.info.host, g.w_host, 128);
    u8_to_w(g.info.os, g.w_os, 128);
    u8_to_w(g.info.generated, g.w_time, 32);

    for (i = 0; i < g.info.nic_count && !ip; i++) {
        if (g.info.nics[i].flags & NIC_LOOPBACK) continue;
        for (j = 0; j < g.info.nics[i].n4; j++) {
            if (!strncmp(g.info.nics[i].ipv4[j], "169.254.", 8)) continue;
            ip = g.info.nics[i].ipv4[j];
            hint = g.info.nics[i].desc;
            break;
        }
    }
    u8_to_w(ip ? ip : "--", g.w_lan, 64);
    if (hint) u8_to_w(hint, g.w_lan_hint, 220);
    else wcsncpy(g.w_lan_hint, tr(T_HINT_LAN_NONE), 219);

    prepare_rows();
}

/* Split adapter and disk fields into lines of "MAC  ·  name  ·  IP". */
/*
 * The public address is shown only when the machine can actually reach the
 * internet.  An offline machine gets a clear "LAN only" note rather than an
 * error, because having no public IP is the intended behaviour there.
 */
static void prepare_wan_hint(void)
{
    if (!g.net_online) {
        wcsncpy(g.w_wan_hint, tr(T_HINT_WAN_OFFLINE), 219);
        u8_to_w("--", g.w_wan, 64);
    } else if (g.wan_state == 0) {
        wcsncpy(g.w_wan_hint, tr(T_HINT_WAN_LOADING), 219);
        u8_to_w("--", g.w_wan, 64);
    } else if (g.wan_state == -1) {
        wcsncpy(g.w_wan_hint, tr(T_HINT_WAN_NONE), 219);
        u8_to_w("--", g.w_wan, 64);
    } else {
        wcsncpy(g.w_wan_hint, L"", 219);
    }
    g.w_wan_hint[219] = 0;
}

/* ------------------------------------------------------------------ */
/* status + clipboard                                                  */
/* ------------------------------------------------------------------ */

static void set_status(const wchar_t *text, COLORREF color)
{
    wcsncpy(g.w_status, text ? text : L"", 255);
    g.w_status[255] = 0;
    g.status_color = color;
}

/* 1 = copied, 0 = allocation failure, -1 = clipboard busy */
static int put_clipboard(HWND hwnd, const wchar_t *text)
{
    size_t   len = wcslen(text);
    HGLOBAL  h;
    wchar_t *d;

    if (len == 0) return 0;

    h = GlobalAlloc(GMEM_MOVEABLE, (len + 1) * sizeof(wchar_t));
    if (!h) return 0;
    d = (wchar_t *)GlobalLock(h);
    if (!d) { GlobalFree(h); return 0; }
    memcpy(d, text, (len + 1) * sizeof(wchar_t));
    GlobalUnlock(h);

    if (!OpenClipboard(hwnd)) {
        GlobalFree(h);
        return -1;
    }
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, h)) {
        GlobalFree(h);
        CloseClipboard();
        return -1;
    }
    CloseClipboard();
    return 1;
}

/* ------------------------------------------------------------------ */
/* drawing primitives                                                  */
/* ------------------------------------------------------------------ */

static void fill_round_rect(HDC hdc, RECT rc, int radius, COLORREF fill,
                            COLORREF border)
{
    HBRUSH  br = CreateSolidBrush(fill);
    HPEN    pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pen);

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

static void paint_card(HDC hdc, int card_index, const wchar_t *label,
                       const wchar_t *const *values,
                       const wchar_t *const *hints, int rows)
{
    const card_t *c = &g.cards[card_index];
    RECT  rc, rct;
    int   i;

    /* virtual -> client coordinates */
    rc.left   = S(PAD);
    rc.right  = S(PAD) + S(CARD_W) - (g.scroll_show ? SCROLL_W + S(8) : 0);
    rc.top    = view_y(c->top, NULL);
    rc.bottom = rc.top + c->height;

    /* skip cards entirely outside the viewport */
    if (rc.bottom <= g.view_top || rc.top >= g.view_bottom) return;

    fill_round_rect(hdc, rc, S(10), C_CARD, C_BORDER);

    /* label */
    SetRect(&rct, rc.left + S(18), rc.top + S(6),
            rc.right - S(90), rc.top + S(26));
    draw_text(hdc, g.f_label, C_MUTED, label, rct,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

    for (i = 0; i < rows; i++) {
        int top = rc.top + CARD_HEAD + i * g.row_h;

        if (!values || !values[i] || !values[i][0]) {
            SetRect(&rct, rc.left + S(18), top + S(2),
                    rc.right - S(90), top + S(26));
            draw_text(hdc, g.f_value, C_MUTED, L"--", rct,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        } else {
            SetRect(&rct, rc.left + S(18), top + S(2),
                    rc.right - S(90), top + S(28));
            draw_text(hdc, g.f_value, C_TEXT, values[i], rct,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER |
                      DT_END_ELLIPSIS | DT_NOPREFIX);
        }

        if (hints && hints[i] && hints[i][0]) {
            /* 20px gap below the value: the previous 0-gap layout is what
             * made these two lines look overlapped. */
            SetRect(&rct, rc.left + S(18), top + S(30),
                    rc.right - S(90), top + S(48));
            draw_text(hdc, g.f_small, C_MUTED, hints[i], rct,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER |
                      DT_END_ELLIPSIS | DT_NOPREFIX);
        }

        if (i + 1 < rows) {
            HPEN    pen = CreatePen(PS_SOLID, 1, C_BORDER);
            HGDIOBJ op  = SelectObject(hdc, pen);
            int     y   = top + g.row_h - S(2);

            MoveToEx(hdc, rc.left + S(18), y, NULL);
            LineTo(hdc, rc.right - S(18), y);
            SelectObject(hdc, op);
            DeleteObject(pen);
        }
    }
}

static void paint_button(HDC hdc, const button_t *b, int index)
{
    COLORREF face, text;
    int      radius = S(b->compact ? 6 : 8);
    const wchar_t *label = b->label;

    /* index < 0 means "not a tracked button" (settings panel), so it must
     * never match the flash state. */
    if (index >= 0 && g.flash == index && !b->primary)
        label = tr(T_BTN_COPIED);

    if (b->primary) {
        face = C_ACCENT;
        text = RGB(0xFF, 0xFF, 0xFF);
        if (index >= 0 && g.pressed == index)    face = C_ACCENT_LO;
        else if (index >= 0 && g.hover == index) face = C_ACCENT_HI;
        if (index >= 0 && g.flash == index) {
            face = C_OK;
            label = tr(T_BTN_COPIED);
        }
    } else {
        face = C_GHOST;
        text = C_TEXT;
        if (index >= 0 && g.pressed == index)    face = C_GHOST_LO;
        else if (index >= 0 && g.hover == index) face = C_GHOST_HI;
        if (g.flash == index) {
            face = RGB(0xE8, 0xF5, 0xEC);
            text = C_OK;
        }
    }

    fill_round_rect(hdc, b->rc, radius, face, b->compact ? C_BORDER : face);
    {
        RECT tr = b->rc;
        draw_text(hdc, b->compact ? g.f_btn_sm : g.f_btn, text, label, tr,
                  DT_CENTER | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    }
}

/* --- settings overlay ---------------------------------------------- */

static void paint_settings(HDC mem, RECT client)
{
    RECT     panel;
    RECT     rct;
    int      pad = S(24);

    /* dim the whole window, then drop a panel on top of it */
    {
        HBRUSH br = CreateSolidBrush(RGB(0xE8, 0xEA, 0xEE));
        FillRect(mem, &client, br);
        DeleteObject(br);
    }

    SetRect(&panel, S(PAD), S(20), S(PAD) + S(CARD_W), client.bottom - S(20));
    fill_round_rect(mem, panel, S(12), C_CARD, C_BORDER);

    SetRect(&rct, panel.left + pad, panel.top + S(18),
            panel.right - pad, panel.top + S(48));
    draw_text(mem, g.f_title, C_TEXT, tr(T_SET_TITLE), rct,
              DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

    /* public IP toggle */
    {
        RECT cb;
        int  y = panel.top + S(66);

        SetRect(&cb, panel.left + pad, y, panel.left + pad + S(18), y + S(18));
        fill_round_rect(mem, cb, S(4), g.net_online ? C_ACCENT : C_GHOST,
                        g.net_online ? C_ACCENT : C_BORDER);
        if (g.net_online) {
            HPEN    pen = CreatePen(PS_SOLID, 2, RGB(0xFF, 0xFF, 0xFF));
            HGDIOBJ op  = SelectObject(mem, pen);
            MoveToEx(mem, cb.left + S(4),  cb.top + S(9),  NULL);
            LineTo(mem, cb.left + S(8),  cb.top + S(13));
            LineTo(mem, cb.left + S(14), cb.top + S(5));
            SelectObject(mem, op);
            DeleteObject(pen);
        }

        SetRect(&rct, cb.right + S(10), y - S(2), panel.right - pad, y + S(20));
        draw_text(mem, g.f_btn, C_TEXT, tr(T_SET_WAN), rct,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

        SetRect(&rct, panel.left + pad, y + S(24), panel.right - pad, y + S(44));
        draw_text(mem, g.f_small, C_MUTED, tr(T_SET_WAN_DESC), rct,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    }

    /* language choice */
    {
        int y = panel.top + S(132);

        SetRect(&rct, panel.left + pad, y, panel.right - pad, y + S(20));
        draw_text(mem, g.f_small, C_MUTED, tr(T_SET_LANG), rct,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

        {
            button_t zb, eb;
            int w = S(90);

            memset(&zb, 0, sizeof(zb));
            SetRect(&zb.rc, panel.left + pad, y + S(24),
                    panel.left + pad + w, y + S(24) + S(32));
            zb.label = L"\u4e2d\u6587";
            zb.primary = (i18n_get() == L_ZH);

            memset(&eb, 0, sizeof(eb));
            SetRect(&eb.rc, zb.rc.right + S(8), zb.rc.top,
                    zb.rc.right + S(8) + w, zb.rc.bottom);
            eb.label = L"English";
            eb.primary = (i18n_get() == L_EN);

            paint_button(mem, &zb, -1);
            paint_button(mem, &eb, -1);
        }
    }

    /* OK */
    {
        button_t ok;
        memset(&ok, 0, sizeof(ok));
        SetRect(&ok.rc, panel.right - pad - S(100), panel.bottom - S(52),
                panel.right - pad, panel.bottom - S(20));
        ok.primary = 1;
        ok.label = tr(T_SET_OK);
        paint_button(mem, &ok, -1);
    }
}

static void paint(HWND hwnd, HDC target)
{
    RECT     client;
    HDC      mem;
    HBITMAP  bmp, old_bmp;
    button_t btn[BTN_COUNT];
    int      i;

    GetClientRect(hwnd, &client);

    mem = CreateCompatibleDC(target);
    bmp = CreateCompatibleBitmap(target, client.right, client.bottom);
    old_bmp = (HBITMAP)SelectObject(mem, bmp);

    {
        HBRUSH br = CreateSolidBrush(C_BG);
        FillRect(mem, &client, br);
        DeleteObject(br);
    }

    if (g.settings_open) {
        paint_settings(mem, client);
        BitBlt(target, 0, 0, client.right, client.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old_bmp);
        DeleteObject(bmp);
        DeleteDC(mem);
        return;
    }

    compute_layout(hwnd);
    layout(btn, hwnd);

    /* ---- header: product name, subtitle, host · OS ----------------- */
    {
        RECT rct;
        int  title_w;

        SetRect(&rct, S(PAD), S(16), client.right - S(PAD), S(50));
        draw_text(mem, g.f_title, C_TEXT, L"dcGetter", rct,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

        /* Subtitle starts right after the wordmark, measured rather than
         * assumed, otherwise long translations collide with it. */
        {
            HDC     hdc = GetDC(hwnd);
            HGDIOBJ old = SelectObject(hdc, g.f_title);
            SIZE    ts;
            GetTextExtentPoint32W(hdc, L"dcGetter", 8, &ts);
            SelectObject(hdc, old);
            ReleaseDC(hwnd, hdc);
            title_w = S(PAD) + ts.cx + S(12);
        }
        SetRect(&rct, title_w, S(24), client.right - S(PAD), S(48));
        draw_text(mem, g.f_sub, C_MUTED, tr(T_APP_SUB), rct,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

        SetRect(&rct, S(PAD), S(52), client.right - S(PAD), S(74));
        {
            wchar_t sub[320];
            _snwprintf(sub, 320, L"%s    \u00b7    %s", g.w_host, g.w_os);
            sub[319] = 0;
            draw_text(mem, g.f_small, C_MUTED, sub, rct,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER |
                      DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }

    /* ---- cards ------------------------------------------------------ */
    {
        const wchar_t *lan_v[1];
        const wchar_t *lan_h[1];
        const wchar_t *wan_v[1];
        const wchar_t *wan_h[1];
        const wchar_t *nic_v[MAX_NICS];
        const wchar_t *nic_h[MAX_NICS];
        const wchar_t *disk_v[MAX_DISKS];
        const wchar_t *disk_h[MAX_DISKS];

        lan_v[0] = g.w_lan;  lan_h[0] = g.w_lan_hint;
        wan_v[0] = g.w_wan;  wan_h[0] = g.w_wan_hint;

        for (i = 0; i < g.nic_rows; i++) {
            nic_v[i] = g.nic_value[i];
            nic_h[i] = g.nic_hint[i];
        }
        for (i = 0; i < g.disk_rows; i++) {
            disk_v[i] = g.disk_value[i];
            disk_h[i] = g.disk_hint[i];
        }

        /* Clip to the viewport so a tall card stack scrolls instead of
         * spilling over the action row. */
        {
            HRGN clip = CreateRectRgn(S(PAD) - S(4), g.view_top,
                                      S(PAD) + S(CARD_W) + S(4), g.view_bottom);
            SelectClipRgn(mem, clip);

            paint_card(mem, 0, tr(T_LABEL_LAN),  lan_v,  lan_h,  1);
            paint_card(mem, 1, tr(T_LABEL_WAN),  wan_v,  wan_h,  1);
            paint_card(mem, 2, tr(T_LABEL_NIC),  g.nic_rows  ? nic_v  : NULL,
                       g.nic_rows  ? nic_h  : NULL,
                       g.nic_rows  ? g.nic_rows  : 1);
            paint_card(mem, 3, tr(T_LABEL_DISK), g.disk_rows ? disk_v : NULL,
                       g.disk_rows ? disk_h : NULL,
                       g.disk_rows ? g.disk_rows : 1);

            SelectClipRgn(mem, NULL);   /* restore full client clip */
            DeleteObject(clip);
        }
    }

    /* ---- scrollbar -------------------------------------------------- */
    if (g.scroll_show) {
        RECT track = g.scroll_bar;
        int  visible = g.view_bottom - g.view_top;
        int  thumb_h, thumb_y;

        /* track */
        {
            HBRUSH br = CreateSolidBrush(RGB(0xE6, 0xE9, 0xEE));
            FillRect(mem, &track, br);
            DeleteObject(br);
        }

        thumb_h = (int)((double)visible * visible / (double)g.content_h);
        if (thumb_h < S(36)) thumb_h = S(36);
        if (thumb_h > visible) thumb_h = visible;

        thumb_y = track.top;
        if (g.scroll_max > 0)
            thumb_y += (int)((double)g.scroll_y * (visible - thumb_h)
                             / (double)g.scroll_max);

        {
            RECT th;
            HBRUSH br;

            SetRect(&th, track.left + S(2), thumb_y,
                    track.right - S(2), thumb_y + thumb_h);
            br = CreateSolidBrush(g.scroll_drag ? C_ACCENT
                                                : RGB(0x9A, 0xA3, 0xB2));
            FillRect(mem, &th, br);
            DeleteObject(br);
        }
    }

    for (i = 0; i < BTN_COUNT; i++) {
        /* The four in-card copy buttons scroll with their cards; the action
         * row does not.  Skip the ones currently outside the viewport. */
        if (i <= BTN_COPY_DISK) {
            if (btn[i].rc.bottom <= g.view_top || btn[i].rc.top >= g.view_bottom)
                continue;
        }
        paint_button(mem, &btn[i], i);
    }

    /* ---- status ----------------------------------------------------- */
    {
        RECT rct;
        SetRect(&rct, S(PAD), g.action_y + S(ACTION_H) + S(4),
                client.right - S(PAD), g.action_y + S(ACTION_H) + S(24));
        draw_text(mem, g.f_small, g.status_color, g.w_status, rct,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER |
                  DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    /* ---- footer ----------------------------------------------------- */
    {
        link_t link[LINK_COUNT];
        int    i;

        layout_links(link, hwnd);

        /* non-clickable "开源仓库" caption */
        draw_text(mem, g.f_small, C_MUTED, tr(T_LINK_REPO), g.caption_rc,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

        /* The privacy note shares row 1 with 官网; measure where 官网 ends so
         * the two never collide however the text is localised. */
        {
            RECT pr = link[LINK_HOME].url_rc;

            pr.left = pr.right + S(18);
            pr.right = client.right - S(PAD);

            draw_text(mem, g.f_small, C_MUTED,
                      tr(g.net_online ? T_FOOT_PRIVACY_NET : T_FOOT_PRIVACY),
                      pr,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER |
                      DT_END_ELLIPSIS | DT_NOPREFIX);
        }

        for (i = 0; i < LINK_COUNT; i++) {
            int      active = (g.hover_link == i);
            COLORREF color  = active ? C_ACCENT : C_MUTED;

            draw_text(mem, g.f_small, color, link[i].text, link[i].label_rc,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
            draw_text(mem, g.f_small, color, link[i].shown, link[i].url_rc,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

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

    if (0) {
        SelectObject(mem, old_bmp);
        DeleteObject(bmp);
        DeleteDC(mem);
        return;
    }

    compute_layout(hwnd);
    layout(btn, hwnd);

    /* ---- header: product name, subtitle, host · OS ----------------- */
    {
        RECT rct;
        int  title_w;

        SetRect(&rct, S(PAD), S(16), client.right - S(PAD), S(50));
        draw_text(mem, g.f_title, C_TEXT, L"dcGetter", rct,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

        /* Subtitle starts right after the wordmark, measured rather than
         * assumed, otherwise long translations collide with it. */
        {
            HDC     hdc = GetDC(hwnd);
            HGDIOBJ old = SelectObject(hdc, g.f_title);
            SIZE    ts;
            GetTextExtentPoint32W(hdc, L"dcGetter", 8, &ts);
            SelectObject(hdc, old);
            ReleaseDC(hwnd, hdc);
            title_w = S(PAD) + ts.cx + S(12);
        }
        SetRect(&rct, title_w, S(24), client.right - S(PAD), S(48));
        draw_text(mem, g.f_sub, C_MUTED, tr(T_APP_SUB), rct,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

        SetRect(&rct, S(PAD), S(52), client.right - S(PAD), S(74));
        {
            wchar_t sub[320];
            _snwprintf(sub, 320, L"%s    \u00b7    %s", g.w_host, g.w_os);
            sub[319] = 0;
            draw_text(mem, g.f_small, C_MUTED, sub, rct,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER |
                      DT_END_ELLIPSIS | DT_NOPREFIX);
        }
    }

    /* ---- cards ------------------------------------------------------ */
    {
        const wchar_t *lan_v[1];
        const wchar_t *lan_h[1];
        const wchar_t *wan_v[1];
        const wchar_t *wan_h[1];
        const wchar_t *nic_v[MAX_NICS];
        const wchar_t *nic_h[MAX_NICS];
        const wchar_t *disk_v[MAX_DISKS];
        const wchar_t *disk_h[MAX_DISKS];

        lan_v[0] = g.w_lan;  lan_h[0] = g.w_lan_hint;
        wan_v[0] = g.w_wan;  wan_h[0] = g.w_wan_hint;

        for (i = 0; i < g.nic_rows; i++) {
            nic_v[i] = g.nic_value[i];
            nic_h[i] = g.nic_hint[i];
        }
        for (i = 0; i < g.disk_rows; i++) {
            disk_v[i] = g.disk_value[i];
            disk_h[i] = g.disk_hint[i];
        }

        /* Clip to the viewport so a tall card stack scrolls instead of
         * spilling over the action row. */
        {
            HRGN clip = CreateRectRgn(S(PAD) - S(4), g.view_top,
                                      S(PAD) + S(CARD_W) + S(4), g.view_bottom);
            SelectClipRgn(mem, clip);

            paint_card(mem, 0, tr(T_LABEL_LAN),  lan_v,  lan_h,  1);
            paint_card(mem, 1, tr(T_LABEL_WAN),  wan_v,  wan_h,  1);
            paint_card(mem, 2, tr(T_LABEL_NIC),  g.nic_rows  ? nic_v  : NULL,
                       g.nic_rows  ? nic_h  : NULL,
                       g.nic_rows  ? g.nic_rows  : 1);
            paint_card(mem, 3, tr(T_LABEL_DISK), g.disk_rows ? disk_v : NULL,
                       g.disk_rows ? disk_h : NULL,
                       g.disk_rows ? g.disk_rows : 1);

            SelectClipRgn(mem, NULL);   /* restore full client clip */
            DeleteObject(clip);
        }
    }

    /* ---- scrollbar -------------------------------------------------- */
    if (g.scroll_show) {
        RECT track = g.scroll_bar;
        int  visible = g.view_bottom - g.view_top;
        int  thumb_h, thumb_y;

        /* track */
        {
            HBRUSH br = CreateSolidBrush(RGB(0xE6, 0xE9, 0xEE));
            FillRect(mem, &track, br);
            DeleteObject(br);
        }

        thumb_h = (int)((double)visible * visible / (double)g.content_h);
        if (thumb_h < S(36)) thumb_h = S(36);
        if (thumb_h > visible) thumb_h = visible;

        thumb_y = track.top;
        if (g.scroll_max > 0)
            thumb_y += (int)((double)g.scroll_y * (visible - thumb_h)
                             / (double)g.scroll_max);

        {
            RECT th;
            HBRUSH br;

            SetRect(&th, track.left + S(2), thumb_y,
                    track.right - S(2), thumb_y + thumb_h);
            br = CreateSolidBrush(g.scroll_drag ? C_ACCENT
                                                : RGB(0x9A, 0xA3, 0xB2));
            FillRect(mem, &th, br);
            DeleteObject(br);
        }
    }

    for (i = 0; i < BTN_COUNT; i++) {
        /* The four in-card copy buttons scroll with their cards; the action
         * row does not.  Skip the ones currently outside the viewport. */
        if (i <= BTN_COPY_DISK) {
            if (btn[i].rc.bottom <= g.view_top || btn[i].rc.top >= g.view_bottom)
                continue;
        }
        paint_button(mem, &btn[i], i);
    }

    /* ---- status ----------------------------------------------------- */
    {
        RECT rct;
        SetRect(&rct, S(PAD), g.action_y + S(ACTION_H) + S(4),
                client.right - S(PAD), g.action_y + S(ACTION_H) + S(24));
        draw_text(mem, g.f_small, g.status_color, g.w_status, rct,
                  DT_LEFT | DT_SINGLELINE | DT_VCENTER |
                  DT_END_ELLIPSIS | DT_NOPREFIX);
    }

    /* ---- footer ----------------------------------------------------- */
    {
        link_t link[LINK_COUNT];
        int    i;

        layout_links(link, hwnd);
        /* The privacy note shares row 1 with 官网; measure where 官网 ends so
         * the two never collide however the text is localised. */
        {
            RECT pr = link[LINK_HOME].url_rc;

            pr.left = pr.right + S(18);
            pr.right = client.right - S(PAD);

            draw_text(mem, g.f_small, C_MUTED,
                      tr(g.net_online ? T_FOOT_PRIVACY_NET : T_FOOT_PRIVACY),
                      pr,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER |
                      DT_END_ELLIPSIS | DT_NOPREFIX);
        }

        for (i = 0; i < LINK_COUNT; i++) {
            int      active = (g.hover_link == i);
            COLORREF color  = active ? C_ACCENT : C_MUTED;

            draw_text(mem, g.f_small, color, link[i].text, link[i].label_rc,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
            draw_text(mem, g.f_small, color, link[i].shown, link[i].url_rc,
                      DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);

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
/* interaction                                                         */
/* ------------------------------------------------------------------ */

static int hit_test(POINT pt, HWND hwnd)
{
    button_t btn[BTN_COUNT];
    link_t   link[LINK_COUNT];
    int i;

    layout(btn, hwnd);
    for (i = 0; i < BTN_COUNT; i++) {
        if (PtInRect(&btn[i].rc, pt)) return i;
    }

    layout_links(link, hwnd);
    for (i = 0; i < LINK_COUNT; i++) {
        if (PtInRect(&link[i].hit_rc, pt)) return LINK_HIT_BASE + i;
    }
    return -1;
}

/* settings panel hit test */
static int hit_test_settings(POINT pt, HWND hwnd)
{
    RECT client, panel;
    int  pad = S(24);
    int  y;

    GetClientRect(hwnd, &client);
    SetRect(&panel, S(PAD), S(20), S(PAD) + S(CARD_W), client.bottom - S(20));

    /* checkbox row */
    y = panel.top + S(66);
    {
        RECT cb;
        SetRect(&cb, panel.left + pad - S(4), y - S(6),
                panel.right - pad, y + S(46));
        if (PtInRect(&cb, pt)) return SB_WAN_TOGGLE;
    }

    /* language buttons */
    y = panel.top + S(132) + S(24);
    {
        RECT zb, eb;
        int  w = S(90);
        SetRect(&zb, panel.left + pad, y, panel.left + pad + w, y + S(32));
        SetRect(&eb, zb.right + S(8), y, zb.right + S(8) + w, y + S(32));
        if (PtInRect(&zb, pt)) return SB_LANG_ZH;
        if (PtInRect(&eb, pt)) return SB_LANG_EN;
    }

    /* OK */
    {
        RECT ok;
        SetRect(&ok, panel.right - pad - S(100), panel.bottom - S(52),
                panel.right - pad, panel.bottom - S(20));
        if (PtInRect(&ok, pt)) return SB_OK;
    }
    return -1;
}

/* Runs off the UI thread so a slow network never freezes the window. */
static DWORD WINAPI wan_thread_proc(LPVOID param)
{
    HWND hwnd = (HWND)param;
    char ip[64];

    if (dcg_wan_ip(ip, sizeof(ip), 2500)) {
        /* Filled before the state flips, so the UI thread only reads a
         * complete string once it observes state == 1. */
        u8_to_w(ip, g.w_wan, 64);
        InterlockedExchange(&g.wan_state, 1);
    } else {
        InterlockedExchange(&g.wan_state, -1);
    }
    PostMessageW(hwnd, WM_APP + 1, 0, 0);
    return 0;
}

static void fit_window(HWND hwnd);
static void start_wan_lookup(HWND hwnd);

static void open_url(HWND hwnd, const wchar_t *url)
{
    HINSTANCE rc = ShellExecuteW(hwnd, L"open", url, NULL, NULL, SW_SHOWNORMAL);

    if ((INT_PTR)rc <= 32)
        set_status(tr(T_STATUS_LINK_FAIL), C_DANGER);
    else
        set_status(tr(T_STATUS_LINK_OK), C_OK);
}

/* Build the plain-text report that "Copy all" and "Save as" produce. */
static void build_report(wchar_t *out, int cch)
{
    int i, n = 0;
    int cap = cch;

#define APP(...) do { if (n < cap - 8) n += _snwprintf(out + n, cap - n, __VA_ARGS__); } while (0)

    APP(L"%s\r\n", tr(T_REPORT_TITLE));
    APP(L"%s: %s\r\n", tr(T_REPORT_HOST), g.w_host);
    APP(L"%s: %s\r\n", tr(T_REPORT_OS),   g.w_os);
    APP(L"%s: %s\r\n\r\n", tr(T_REPORT_TIME), g.w_time);

    APP(L"%s: %s\r\n", tr(T_REPORT_LAN), g.w_lan);
    APP(L"%s: %s\r\n", tr(T_REPORT_WAN), g.w_wan);
    APP(L"\r\n");

    if (g.nic_rows > 0) {
        APP(L"%s:/r/n", tr(T_REPORT_NICS));
        for (i = 0; i < g.nic_rows; i++)
            APP(L"  %s  %s\r\n", g.nic_value[i], g.nic_hint[i]);
        APP(L"\r\n");
    }

    if (g.disk_rows > 0) {
        APP(L"%s:/r/n", tr(T_REPORT_DISKS));
        for (i = 0; i < g.disk_rows; i++)
            APP(L"  %s  %s\r\n", g.disk_value[i], g.disk_hint[i]);
        APP(L"\r\n");
    }

    {
        wchar_t mid[40];
        u8_to_w(g.info.machine_id, mid, 40);
        APP(L"%s: %s\r\n", tr(T_REPORT_MACHINE), mid);
    }
    APP(L"%s\r\n", L"http://d.5300.cn");

#undef APP
    out[cap - 1] = 0;
}

/* Text for a single card's copy button. */
static void card_copy_text(int card, wchar_t *out, int cch)
{
    int i, n = 0;

    out[0] = 0;
    switch (card) {
    case 0:
        wcsncpy(out, g.w_lan, cch - 1);
        out[cch - 1] = 0;
        return;
    case 1:
        wcsncpy(out, g.w_wan, cch - 1);
        out[cch - 1] = 0;
        return;
    case 2:
        for (i = 0; i < g.nic_rows && n < cch - 220; i++)
            n += _snwprintf(out + n, cch - n, L"%s\t%s\r\n",
                            g.nic_value[i], g.nic_hint[i]);
        break;
    case 3:
        for (i = 0; i < g.disk_rows && n < cch - 220; i++)
            n += _snwprintf(out + n, cch - n, L"%s\t%s\r\n",
                            g.disk_value[i], g.disk_hint[i]);
        break;
    default:
        break;
    }
    out[cch - 1] = 0;
}

static void do_action(HWND hwnd, int index)
{
    if (index >= LINK_HIT_BASE) {
        int which = index - LINK_HIT_BASE;
        switch (which) {
        case LINK_GITHUB: open_url(hwnd, L"https://github.com/dengcao/dcGetter"); break;
        case LINK_GITEE:  open_url(hwnd, L"https://gitee.com/dengzhenhua/dcGetter"); break;
        default:          open_url(hwnd, L"http://d.5300.cn"); break;
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return;
    }

    switch (index) {
    case BTN_COPY_LAN:
    case BTN_COPY_WAN:
    case BTN_COPY_NIC:
    case BTN_COPY_DISK: {
        wchar_t buf[4096];
        int     rc;

        card_copy_text(index - BTN_COPY_LAN, buf, 4096);
        if (!buf[0] || !wcscmp(buf, L"--")) {
            set_status(tr(T_STATUS_NOTHING), C_DANGER);
            break;
        }
        rc = put_clipboard(hwnd, buf);
        if (rc > 0) {
            g.flash = index;
            set_status(tr(T_STATUS_COPIED), C_OK);
            SetTimer(hwnd, 1, 2000, NULL);
        } else if (rc < 0) {
            set_status(tr(T_STATUS_CLIP_BUSY), C_DANGER);
        } else {
            set_status(tr(T_STATUS_NO_MEM), C_DANGER);
        }
        break;
    }

    case BTN_COPY_ALL: {
        wchar_t *buf = (wchar_t *)malloc(16384 * sizeof(wchar_t));
        int     rc;

        if (!buf) { set_status(tr(T_STATUS_NO_MEM), C_DANGER); break; }
        build_report(buf, 16384);
        rc = put_clipboard(hwnd, buf);
        free(buf);

        if (rc > 0) {
            g.flash = index;
            set_status(tr(T_STATUS_COPIED), C_OK);
            SetTimer(hwnd, 1, 2000, NULL);
        } else if (rc < 0) {
            set_status(tr(T_STATUS_CLIP_BUSY), C_DANGER);
        } else {
            set_status(tr(T_STATUS_NO_MEM), C_DANGER);
        }
        break;
    }

    case BTN_REFRESH:
        memset(&g.info, 0, sizeof(g.info));
        plat_collect(&g.info);
        dcg_now_string(g.info.generated, sizeof(g.info.generated));
        dcg_machine_id(&g.info);
        prepare_texts();
        g.scroll_y = 0;
        compute_layout(hwnd);
        fit_window(hwnd);
        set_status(tr(T_STATUS_REFRESHED), C_OK);
        SetTimer(hwnd, 1, 2000, NULL);
        break;

    case BTN_SAVE: {
        OPENFILENAMEW ofn;
        wchar_t  path[MAX_PATH];
        wchar_t *buf;

        path[0] = 0;
        memset(&ofn, 0, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner   = hwnd;
        ofn.lpstrFilter = tr(T_SAVE_FILTER);
        ofn.lpstrFile   = path;
        ofn.nMaxFile    = MAX_PATH;
        ofn.lpstrDefExt = L"txt";
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
        if (!GetSaveFileNameW(&ofn)) break;

        buf = (wchar_t *)malloc(16384 * sizeof(wchar_t));
        if (!buf) { set_status(tr(T_STATUS_NO_MEM), C_DANGER); break; }
        build_report(buf, 16384);

        {
            HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (f == INVALID_HANDLE_VALUE) {
                set_status(tr(T_STATUS_SAVE_FAIL), C_DANGER);
            } else {
                DWORD written = 0;
                WORD  bom = 0xFEFF;
                WriteFile(f, &bom, sizeof(bom), &written, NULL);
                WriteFile(f, buf, (DWORD)(wcslen(buf) * sizeof(wchar_t)),
                          &written, NULL);
                CloseHandle(f);
                set_status(tr(T_STATUS_SAVED), C_OK);
                SetTimer(hwnd, 1, 2000, NULL);
            }
        }
        free(buf);
        break;
    }

    case BTN_LANG:
        i18n_set(i18n_get() == L_ZH ? L_EN : L_ZH);
        prepare_rows();
        compute_layout(hwnd);
        fit_window(hwnd);
        break;

    case BTN_SETTINGS:
        g.settings_open = 1;
        break;

    default:
        break;
    }
    InvalidateRect(hwnd, NULL, FALSE);
}

static void do_settings_action(HWND hwnd, int index)
{
    switch (index) {
    case SB_OK:
        g.settings_open = 0;
        prepare_rows();
        break;
    case SB_WAN_TOGGLE:
        /* This row reports state rather than toggling behaviour: the lookup
         * follows the actual connection.  Clicking re-probes instead. */
        g.net_online = dcg_wan_available();
        if (!g.net_online) {
            g.wan_state = -1;
            g.wan_loading = 0;
            u8_to_w("--", g.w_wan, 64);
            prepare_wan_hint();
        } else if (g.wan_state != 1) {
            g.wan_state = 0;
            g.wan_loading = 1;
            prepare_wan_hint();
            start_wan_lookup(hwnd);
        }
        break;
    case SB_LANG_ZH:
        i18n_set(L_ZH);
        break;
    case SB_LANG_EN:
        i18n_set(L_EN);
        break;
    default:
        break;
    }
    InvalidateRect(hwnd, NULL, FALSE);
}

/* ------------------------------------------------------------------ */
/* window procedure                                                    */
/* ------------------------------------------------------------------ */

static const wchar_t *WND_CLASS = L"dcGetterGuiWnd";

/* Grow or shrink the window so the footer always stays visible. */
static void fit_window(HWND hwnd)
{
    RECT crc, wrc;

    GetClientRect(hwnd, &crc);
    GetWindowRect(hwnd, &wrc);

    /*
     * Never grow past the work area: on a 1366x768 laptop the four cards can
     * need more height than the screen has, and a window taller than the
     * desktop pushes the action row out of reach.  compute_layout() already
     * limited the card heights, so this is just a final clamp.
     */
    if (g.content_bottom > 0) {
        int  frame_h = (wrc.bottom - wrc.top) - crc.bottom;
        int  want    = g.content_bottom + frame_h;
        RECT work;

        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        if (want > work.bottom - work.top) want = work.bottom - work.top;

        if (want > 0 && (wrc.bottom - wrc.top) != want) {
            SetWindowPos(hwnd, NULL, wrc.left, wrc.top,
                         wrc.right - wrc.left, want,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
}

static void start_wan_lookup(HWND hwnd)
{
    if (!g.net_online) {
        g.wan_state = -1;
        prepare_wan_hint();
        return;
    }
    g.wan_state = 0;
    prepare_wan_hint();
    {
        HANDLE t = CreateThread(NULL, 0, wan_thread_proc, (LPVOID)hwnd, 0, NULL);
        if (t) {
            CloseHandle(t);   /* detached: the thread only posts a message */
        } else {
            g.wan_state = -1;
            prepare_wan_hint();
        }
    }
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g.scale = 100;
        {
            HDC hdc = GetDC(hwnd);
            int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 96;
            if (hdc) ReleaseDC(hwnd, hdc);
            if (dpi > 0) g.scale = (dpi * 100) / 96;
        }
        init_palette();
        build_fonts();

        g.hover = g.pressed = g.flash = g.hover_link = -1;
        g.scroll_y = 0;
        g.net_online = dcg_wan_available();
        g.wan_state  = -1;

        memset(&g.info, 0, sizeof(g.info));
        plat_collect(&g.info);
        dcg_now_string(g.info.generated, sizeof(g.info.generated));
        dcg_machine_id(&g.info);
        prepare_texts();
        prepare_wan_hint();
        compute_layout(hwnd);
        set_status(L"", C_MUTED);

        /* The public IP needs the network; kick it off after the window is
         * up so the interface is never blocked on a timeout. */
        compute_layout(hwnd);
        /* Do NOT resize here: the client area is not final until after the
         * window is shown.  WM_APP+3 does it once the frame exists. */
        PostMessageW(hwnd, WM_APP + 2, 0, 0);
        return 0;

    case WM_APP + 1:                       /* public IP worker finished */
        g.wan_loading = 0;
        prepare_wan_hint();
        if (g.wan_state == -1)
            set_status(tr(T_STATUS_WAN_NONE), C_DANGER);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_APP + 2:                       /* start the public IP lookup */
        start_wan_lookup(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        paint(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE: {
        POINT pt;
        int   hit;

        pt.x = GET_X_LPARAM(lp);
        pt.y = GET_Y_LPARAM(lp);

        if (g.scroll_drag) {
            int visible = g.view_bottom - g.view_top;
            int thumb_h = (int)((double)visible * visible / (double)g.content_h);

            if (thumb_h < S(36)) thumb_h = S(36);
            if (thumb_h > visible) thumb_h = visible;

            if (g.scroll_max > 0 && visible - thumb_h > 0) {
                int top = pt.y - g.scroll_drag_dy - g.scroll_bar.top;
                int ofs = (int)((double)top * g.scroll_max
                                / (double)(visible - thumb_h));
                scroll_to(hwnd, ofs);
            }
            return 0;
        }

        if (g.settings_open) {
            SetCursor(LoadCursor(NULL, hit_test_settings(pt, hwnd) >= 0
                                 ? IDC_HAND : IDC_ARROW));
            return 0;
        }

        hit = hit_test(pt, hwnd);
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
            tme.cbSize      = sizeof(tme);
            tme.dwFlags     = TME_LEAVE;
            tme.hwndTrack   = hwnd;
            tme.dwHoverTime = 0;
            TrackMouseEvent(&tme);
            g.tracking = 1;
        }
        return 0;
    }

    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        int lines = -delta / WHEEL_DELTA;
        scroll_to(hwnd, g.scroll_y + lines * S(48));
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

        /* scrollbar drag takes priority over everything else */
        if (!g.settings_open && g.scroll_show && PtInRect(&g.scroll_bar, pt)) {
            int visible = g.view_bottom - g.view_top;
            int thumb_h = (int)((double)visible * visible / (double)g.content_h);

            if (thumb_h < S(36)) thumb_h = S(36);
            if (thumb_h > visible) thumb_h = visible;

            g.scroll_drag = 1;
            g.scroll_drag_dy = 0;

            /* pressing the track outside the thumb jumps one page */
            {
                int thumb_y = g.scroll_bar.top;
                if (g.scroll_max > 0)
                    thumb_y += (int)((double)g.scroll_y
                                     * (visible - thumb_h) / (double)g.scroll_max);

                if (pt.y < thumb_y || pt.y > thumb_y + thumb_h) {
                    int dir = (pt.y < thumb_y) ? -1 : 1;
                    scroll_to(hwnd, g.scroll_y + dir * visible);
                } else {
                    g.scroll_drag_dy = pt.y - thumb_y;
                }
            }
            SetCapture(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }

        if (g.settings_open) {
            g.pressed = -1;
            do_settings_action(hwnd, hit_test_settings(pt, hwnd));
            return 0;
        }
        g.pressed = hit_test(pt, hwnd);
        if (g.pressed >= 0) SetCapture(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    case WM_LBUTTONUP: {
        int was = g.pressed;

        if (g.scroll_drag) {
            g.scroll_drag = 0;
            ReleaseCapture();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }

        if (was >= 0) ReleaseCapture();
        g.pressed = -1;

        if (was >= 0 && !g.settings_open) {
            POINT pt;
            pt.x = GET_X_LPARAM(lp);
            pt.y = GET_Y_LPARAM(lp);
            if (hit_test(pt, hwnd) == was) do_action(hwnd, was);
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
            if (g.settings_open) {
                g.settings_open = 0;
                InvalidateRect(hwnd, NULL, FALSE);
            } else {
                DestroyWindow(hwnd);
            }
        } else if (wp == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            do_action(hwnd, BTN_COPY_ALL);
        } else if (wp == VK_F5) {
            do_action(hwnd, BTN_REFRESH);
        } else if (wp == VK_UP) {
            scroll_to(hwnd, g.scroll_y - S(48));
        } else if (wp == VK_DOWN) {
            scroll_to(hwnd, g.scroll_y + S(48));
        } else if (wp == VK_PRIOR) {
            scroll_to(hwnd, g.scroll_y - (g.view_bottom - g.view_top));
        } else if (wp == VK_NEXT) {
            scroll_to(hwnd, g.scroll_y + (g.view_bottom - g.view_top));
        } else if (wp == VK_HOME) {
            scroll_to(hwnd, 0);
        } else if (wp == VK_END) {
            scroll_to(hwnd, g.scroll_max);
        }
        return 0;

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

    {
        typedef BOOL (WINAPI *set_aware_fn)(void);
        HMODULE     user32 = GetModuleHandleA("user32.dll");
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

    SetRect(&rc, 0, 0, WIN_W, 760);
    {
        HDC hdc = GetDC(NULL);
        int dpi = hdc ? GetDeviceCaps(hdc, LOGPIXELSY) : 96;
        if (hdc) ReleaseDC(NULL, hdc);
        if (dpi <= 0) dpi = 96;
        rc.right  = (WIN_W * dpi) / 96;
        rc.bottom = (760 * dpi) / 96;
    }
    AdjustWindowRectEx(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU |
                       WS_MINIMIZEBOX, FALSE, 0);

    hwnd = CreateWindowExW(
        0, WND_CLASS, L"dcGetter - \u672c\u673a\u4fe1\u606f",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, inst, NULL);

    if (!hwnd) return 1;

    ShowWindow(hwnd, show ? show : SW_SHOWNORMAL);
    UpdateWindow(hwnd);

    /* Now that the frame exists, shrink/grow to exactly what the cards need.
     * Doing this before ShowWindow gives a wrong client size on XP. */
    compute_layout(hwnd);
    fit_window(hwnd);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
