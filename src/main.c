/*
 * dcGetter - command line front end.
 *
 *   dcGetter                     human readable report
 *   dcGetter -y                  report + copy to clipboard
 *   dcGetter -j                  JSON (UTF-8, no BOM)
 *   dcGetter -c                  key=value list
 *   dcGetter -q                  only IP / MAC / disk serial
 *   dcGetter -k ip|mac|disk      one value
 *   dcGetter -m                  the stable machine id
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#include "dcg.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>


#endif

/* ------------------------------------------------------------------ */
/* clipboard helpers                                                   */
/* ------------------------------------------------------------------ */

/* Drop the trailing newline so pasted text does not end with a blank line. */
static void trim_trailing_newlines(sbuf_t *b)
{
    while (b->len > 0 &&
           (b->data[b->len - 1] == '\n' || b->data[b->len - 1] == '\r'))
        b->data[--b->len] = '\0';
}

#ifdef _WIN32
/*
 * Clipboard pasting is unreliable right after a console process exits on
 * some Windows configurations: the clipboard is flushed when the process
 * that owns it terminates, so a short-lived process that exits immediately
 * can leave the clipboard empty.  Keep the process (and therefore the
 * clipboard owner) alive briefly when the user asked for a copy.
 */
static void hold_clipboard_briefly(void)
{
    Sleep(180);
}
#else
static void hold_clipboard_briefly(void) { }
#endif

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    info_t info;
    sbuf_t out;
    int    as_json = 0, as_kv = 0, quiet = 0, show_v6 = 1;
    int    want_copy = 0, mode = DCG_OUT_AUTO, want_wan = 0;
    const char *one_key = NULL;
    const char *out_file = NULL;
    FILE  *fp = stdout;
    int    i;

#ifdef _WIN32
    int pause_at_end = 0;
    {
        HWND con = GetConsoleWindow();
        if (con) {
            DWORD pid = 0;
            if (GetWindowThreadProcessId(con, &pid))
                pause_at_end = (pid == GetCurrentProcessId());
        }
        SetConsoleTitleA(DCG_NAME " - 本机信息采集");
        /* Only matters for redirected output; direct console output goes
         * through WriteConsoleW and ignores the code page. */
        SetConsoleOutputCP(65001);
    }
#endif

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];

        if (!strcmp(a, "-h") || !strcmp(a, "--help") || !strcmp(a, "/?")) {
            sbuf_t h;
            sbuf_init(&h);
            render_help(&h);
            dcg_out_init(stdout, DCG_OUT_AUTO);
            dcg_out(h.data ? h.data : "");
            dcg_flush();
            sbuf_free(&h);
            return 0;
        }
        if (!strcmp(a, "-V") || !strcmp(a, "--version")) {
            printf("%s %s\n", DCG_NAME, DCG_VERSION);
            return 0;
        }
        if (!strcmp(a, "-j") || !strcmp(a, "--json")) {
            as_json = 1;
        } else if (!strcmp(a, "-c") || !strcmp(a, "--csv") || !strcmp(a, "--kv")) {
            as_kv = 1;
        } else if (!strcmp(a, "-q") || !strcmp(a, "--quiet")) {
            quiet = 1;
        } else if (!strcmp(a, "-y") || !strcmp(a, "--copy") || !strcmp(a, "--clip")) {
            want_copy = 1;
        } else if (!strcmp(a, "-w") || !strcmp(a, "--wan")) {
            want_wan = 1;
        } else if (!strcmp(a, "-4") || !strcmp(a, "--no-ipv6")) {
            show_v6 = 0;
        } else if (!strcmp(a, "-g") || !strcmp(a, "--gbk")) {
            mode = DCG_OUT_GBK;
        } else if (!strcmp(a, "-m") || !strcmp(a, "--machine-id")) {
            one_key = "id";
        } else if ((!strcmp(a, "-k") || !strcmp(a, "--key")) && i + 1 < argc) {
            one_key = argv[++i];
        } else if ((!strcmp(a, "-o") || !strcmp(a, "--output")) && i + 1 < argc) {
            out_file = argv[++i];
        } else {
            fprintf(stderr, "%s: unknown option '%s' (try -h)\n", DCG_NAME, a);
            return 2;
        }
    }

    if (out_file) {
        fp = fopen(out_file, "wb");
        if (!fp) {
            fprintf(stderr, "%s: cannot open '%s'\n", DCG_NAME, out_file);
            return 1;
        }
        mode = DCG_OUT_UTF8;
    }

    memset(&info, 0, sizeof(info));
    plat_collect(&info);
    dcg_now_string(info.generated, sizeof(info.generated));
    dcg_machine_id(&info);

    /*
     * The public address is the only network access in the whole program, so
     * it stays strictly opt-in on the command line: without --wan the tool is
     * provably offline, which matters when it runs on an air-gapped machine.
     */
    {
        char wan[64];
        wan[0] = '\0';
        if (want_wan && dcg_wan_ip(wan, sizeof(wan), 2500))
            dcg_copy(info.wan_ip, sizeof(info.wan_ip), wan);
        else
            info.wan_ip[0] = '\0';
    }

    sbuf_init(&out);

    if (one_key) {
        if (!render_one(&out, &info, one_key)) {
            fprintf(stderr, "%s: unknown key '%s'\n", DCG_NAME, one_key);
            sbuf_free(&out);
            if (fp != stdout) fclose(fp);
            return 2;
        }
    } else if (as_json) {
        render_json(&out, &info, show_v6);
    } else if (as_kv) {
        render_kv(&out, &info);
    } else {
        render_text(&out, &info, quiet, show_v6);
    }

    if (out.oom) {
        fprintf(stderr, "%s: out of memory\n", DCG_NAME);
        sbuf_free(&out);
        if (fp != stdout) fclose(fp);
        return 1;
    }

    /* ---- write it out ------------------------------------------- */
    dcg_out_init(fp, mode);
    if (out.data)
        dcg_out(out.data);
    dcg_flush();

    /* ---- clipboard ---------------------------------------------- */
    if (want_copy && out.data) {
        sbuf_t clip;
        int    ok;

        sbuf_init(&clip);
        sbuf_puts(&clip, out.data);
        trim_trailing_newlines(&clip);

        ok = plat_clipboard_put(clip.data ? clip.data : "");
        sbuf_free(&clip);

        if (ok) {
            hold_clipboard_briefly();
            if (fp == stdout) {
                dcg_out_init(stdout, DCG_OUT_AUTO);
                dcg_outf("\n[已复制到剪贴板] %u 字符\n",
                         (unsigned)(out.len));
                dcg_flush();
            }
        } else {
            if (fp == stdout) {
                dcg_out_init(stdout, DCG_OUT_AUTO);
#ifdef _WIN32
                dcg_out("\n[复制失败] 请重试，或用 -o 输出到文件\n");
#else
                dcg_out("\n[复制失败] 未找到剪贴板工具 (xclip / xsel / wl-copy)\n"
                        "           请安装其中一个，或用 -o 输出到文件\n");
#endif
                dcg_flush();
            }
        }
    }

    if (fp != stdout) fclose(fp);
    sbuf_free(&out);

#ifdef _WIN32
    if (pause_at_end) {
        dcg_out_init(stdout, DCG_OUT_AUTO);
        dcg_out("\n按回车键退出 ...");
        dcg_flush();
        getchar();
    }
#endif
    return 0;
}
