/*
 * dcGetter - user interface strings (Chinese / English).
 *
 * All UI text lives here so the GUI can switch language at run time without
 * restarting.  Values coming from the system (adapter names, OS name) are
 * passed through as-is: Windows already localises those, and re-translating
 * them would only make them harder to match against ipconfig output.
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#ifndef DCG_I18N_H
#define DCG_I18N_H

#include <stddef.h>

typedef enum {
    L_ZH = 0,
    L_EN = 1,
    L_COUNT
} lang_t;

typedef enum {
    T_APP_SUB = 0,      /* header subtitle next to the product name      */

    T_LABEL_LAN,        /* card 1 label: local IP                        */
    T_LABEL_WAN,        /* card 2 label: public IP                       */
    T_LABEL_NIC,        /* card 3 label: adapter                         */
    T_LABEL_DISK,       /* card 4 label: disk serial                     */

    T_HINT_LAN_NONE,
    T_HINT_WAN_LOADING,
    T_HINT_WAN_NONE,    /* online, but no endpoint answered             */
    T_HINT_WAN_OFFLINE, /* no internet: LAN only, by design             */
    T_HINT_WAN_NA,      /* this build/system cannot tell                */
    T_HINT_NIC_NONE,
    T_HINT_DISK_NONE,

    T_BTN_COPY,
    T_BTN_COPIED,
    T_BTN_COPY_ALL,
    T_BTN_REFRESH,
    T_BTN_SAVE,
    T_BTN_LANG,         /* language toggle label                         */
    T_BTN_SETTINGS,

    T_STATUS_COPIED,
    T_STATUS_REFRESHED,
    T_STATUS_SAVED,
    T_STATUS_SAVE_FAIL,
    T_STATUS_CLIP_FAIL,
    T_STATUS_CLIP_BUSY,
    T_STATUS_NO_MEM,
    T_STATUS_LINK_OK,
    T_STATUS_LINK_FAIL,
    T_STATUS_WAN_NONE,
    T_STATUS_NOTHING,

    T_FOOT_PRIVACY,
    T_FOOT_PRIVACY_NET, /* shown when the WAN lookup is enabled        */
    T_LINK_HOME,        /* footer: "官网"                              */
    T_LINK_REPO,        /* footer: "开源仓库"                          */

    T_SET_TITLE,
    T_SET_WAN,
    T_SET_WAN_DESC,
    T_SET_LANG,
    T_SET_OK,
    T_NET_ONLINE,
    T_NET_OFFLINE,

    T_SAVE_FILTER,
    T_REPORT_TITLE,
    T_REPORT_HOST,
    T_REPORT_OS,
    T_REPORT_TIME,
    T_REPORT_LAN,
    T_REPORT_WAN,
    T_REPORT_MACHINE,
    T_REPORT_NICS,
    T_REPORT_DISKS,

    T_CARD_NIC_MORE,    /* "还有 N 个" style suffix                      */
    T_CARD_DISK_MORE,

    T_COUNT
} text_id_t;

const wchar_t *tr(text_id_t id);
void           i18n_set(lang_t lang);
lang_t         i18n_get(void);

#endif /* DCG_I18N_H */
