/*
 * dcGetter - Windows back end (Windows XP .. Windows 11, 32 / 64 bit).
 *
 * Compatibility notes
 * -------------------
 * IP_ADAPTER_ADDRESSES changed ABI between XP and Vista: on XP the physical
 * address is an inline array, from Vista on it is a pointer.  Reading a
 * Vista-layout struct from an XP call would therefore misparse the buffer.
 * The code compiles against the Vista layout and picks the layout at run
 * time from the reported major version, so XP only ever calls the
 * GetAdaptersInfo path.
 *
 * RtlGetVersion is resolved with GetProcAddress (GetVersionEx lies from
 * Windows 8.1 on).  Everything else in the import table exists on XP.
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#define WIN32_LEAN_AND_MEAN

#include "dcg.h"

#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <winioctl.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef PROCESSOR_ARCHITECTURE_ARM64
#define PROCESSOR_ARCHITECTURE_ARM64 12
#endif
#ifndef IF_TYPE_IEEE80211
#define IF_TYPE_IEEE80211 71
#endif
#ifndef IF_TYPE_SOFTWARE_LOOPBACK
#define IF_TYPE_SOFTWARE_LOOPBACK 24
#endif

/* Bus types added after Vista, spelled out so the build works with any SDK */
#define DCG_BUS_ISCSI   9
#define DCG_BUS_SAS     10
#define DCG_BUS_SATA    11
#define DCG_BUS_SD      12
#define DCG_BUS_MMC     13
#define DCG_BUS_VIRTUAL 14
#define DCG_BUS_NVME    17

/* ------------------------------------------------------------------ */
/* encoding helpers                                                    */
/* ------------------------------------------------------------------ */

static void cp_to_utf8(UINT cp, const char *src, char *dst, size_t dstsz)
{
    int      need;
    wchar_t *w;

    if (dst && dstsz) dst[0] = '\0';
    if (!src || !*src || !dst || !dstsz) return;

    need = MultiByteToWideChar(cp, 0, src, -1, NULL, 0);
    if (need <= 0) {
        dcg_copy(dst, dstsz, src);
        return;
    }
    w = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
    if (!w) return;
    if (MultiByteToWideChar(cp, 0, src, -1, w, need) > 0) {
        int u = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
        if (u > 0) {
            char *b = (char *)malloc((size_t)u);
            if (b) {
                WideCharToMultiByte(CP_UTF8, 0, w, -1, b, u, NULL, NULL);
                dcg_copy(dst, dstsz, b);
                free(b);
            }
        }
    }
    free(w);
}

static void wide_to_utf8(const wchar_t *src, char *dst, size_t dstsz)
{
    int u;

    if (dst && dstsz) dst[0] = '\0';
    if (!src || !*src || !dst || !dstsz) return;

    u = WideCharToMultiByte(CP_UTF8, 0, src, -1, NULL, 0, NULL, NULL);
    if (u <= 0) return;
    {
        char *b = (char *)malloc((size_t)u);
        if (!b) return;
        WideCharToMultiByte(CP_UTF8, 0, src, -1, b, u, NULL, NULL);
        dcg_copy(dst, dstsz, b);
        free(b);
    }
}

/* ------------------------------------------------------------------ */
/* MAC / address text helpers                                          */
/* ------------------------------------------------------------------ */

static void mac_to_text(const unsigned char *raw, DWORD len, char *out, size_t outsz)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t w = 0;
    DWORD  i;

    if (out && outsz) out[0] = '\0';
    if (!raw || !out || outsz < 4) return;

    /* Bluetooth / tunnel pseudo-adapters report more than 6 bytes. */
    if (len > 8) len = 8;
    for (i = 0; i < len && w + 4 < outsz; i++) {
        if (i) out[w++] = '-';
        out[w++] = hex[(raw[i] >> 4) & 0x0f];
        out[w++] = hex[raw[i] & 0x0f];
    }
    out[w] = '\0';
}

static int mac_is_zero(const unsigned char *raw, DWORD len)
{
    DWORD i;

    if (!raw || len == 0) return 1;
    for (i = 0; i < len; i++)
        if (raw[i]) return 0;
    return 1;
}

static void ipv4_to_text(unsigned int host_order_be, char *out, size_t outsz)
{
    const unsigned char *p = (const unsigned char *)&host_order_be;

    snprintf(out, outsz, "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
}

/* Compress the longest zero run, RFC 5952 style (lower case, no scope). */
static void ipv6_to_text(const unsigned char *b, char *out, size_t outsz)
{
    unsigned short g[8];
    int i, best_at = -1, best_len = 0, run_at = -1, run_len = 0;
    char tmp[64];
    size_t w = 0;

    for (i = 0; i < 8; i++)
        g[i] = (unsigned short)((b[i * 2] << 8) | b[i * 2 + 1]);

    for (i = 0; i < 8; i++) {
        if (g[i] == 0) {
            if (run_at < 0) { run_at = i; run_len = 1; }
            else run_len++;
            if (run_len > best_len) { best_len = run_len; best_at = run_at; }
        } else {
            run_at = -1;
            run_len = 0;
        }
    }
    if (best_len < 2) best_at = -1;

    tmp[0] = '\0';
    for (i = 0; i < 8; i++) {
        if (i == best_at) {
            if (w + 3 < sizeof(tmp)) { tmp[w++] = ':'; tmp[w++] = ':'; }
            i += best_len - 1;
            continue;
        }
        if (w && tmp[w - 1] != ':') {
            if (w + 2 < sizeof(tmp)) tmp[w++] = ':';
        }
        {
            char frag[8];
            snprintf(frag, sizeof(frag), "%x", g[i]);
            if (w + strlen(frag) < sizeof(tmp)) {
                memcpy(tmp + w, frag, strlen(frag));
                w += strlen(frag);
            }
        }
    }
    tmp[w] = '\0';
    dcg_copy(out, outsz, tmp);
}

/* ------------------------------------------------------------------ */
/* adapter classification                                             */
/* ------------------------------------------------------------------ */

static unsigned classify_adapter(const char *desc, const char *name, DWORD iftype)
{
    unsigned flags = 0;
    char low[320];

    if (iftype == IF_TYPE_SOFTWARE_LOOPBACK) flags |= NIC_LOOPBACK;
    if (iftype == IF_TYPE_IEEE80211)         flags |= NIC_WIRELESS;

    snprintf(low, sizeof(low), "%s %s", desc ? desc : "", name ? name : "");
    dcg_upper(low);

    if (strstr(low, "LOOPBACK")) flags |= NIC_LOOPBACK;

    if (strstr(low, "WIRELESS") || strstr(low, "WI-FI") || strstr(low, "WIFI") ||
        strstr(low, "802.11") || strstr(low, "WLAN") || strstr(low, "WI-FI") ||
        strstr(low, "CENTRINO") || strstr(low, "ATHEROS") || strstr(low, "INTEL(R) WI") ||
        strstr(low, "REALTEK WIRELESS") || strstr(low, "BROADCOM 802"))
        flags |= NIC_WIRELESS;

    if (strstr(low, "VMWARE") || strstr(low, "VIRTUALBOX") || strstr(low, "VBOX") ||
        strstr(low, "HYPER-V") || strstr(low, "VIRTUAL") || strstr(low, "TAP-") ||
        strstr(low, "TUN") || strstr(low, "NPCAP") || strstr(low, "RAS ") ||
        strstr(low, "VPN") || strstr(low, "WAN MINIPORT") || strstr(low, "BLUETOOTH") ||
        strstr(low, "ZEROTIER") || strstr(low, "DOCKER") || strstr(low, "LOOPBACK") ||
        strstr(low, "TEREDO") || strstr(low, "ISATAP") || strstr(low, "6TO4") ||
        strstr(low, "NORDLYNX") || strstr(low, "PROTON") || strstr(low, "KASPERSKY"))
        flags |= NIC_VIRTUAL;

    return flags;
}

/* ------------------------------------------------------------------ */
/* system version (needed before choosing the adapter ABI)              */
/* ------------------------------------------------------------------ */

typedef struct {
    ULONG dwOSVersionInfoSize;
    ULONG dwMajorVersion;
    ULONG dwMinorVersion;
    ULONG dwBuildNumber;
    ULONG dwPlatformId;
    WCHAR szCSDVersion[128];
} dcg_rtl_osversioninfo;

typedef LONG (WINAPI *rtl_get_version_fn)(dcg_rtl_osversioninfo *);

static int g_os_major = 6;      /* 5 = XP / 2003, 6 = Vista .. 11 */

static void detect_os_version(void)
{
    dcg_rtl_osversioninfo vi;
    rtl_get_version_fn    fn;
    HMODULE ntdll;

    memset(&vi, 0, sizeof(vi));
    vi.dwOSVersionInfoSize = sizeof(vi);
    vi.dwMajorVersion = 6;

    ntdll = GetModuleHandleA("ntdll.dll");
    fn = ntdll ? (rtl_get_version_fn)(void *)GetProcAddress(ntdll, "RtlGetVersion")
               : NULL;
    if (fn) {
        fn(&vi);
    } else {
        OSVERSIONINFOA o;
        memset(&o, 0, sizeof(o));
        o.dwOSVersionInfoSize = sizeof(o);
        if (GetVersionExA(&o))
            vi.dwMajorVersion = o.dwMajorVersion;
    }
    g_os_major = (int)vi.dwMajorVersion;
}

/* ------------------------------------------------------------------ */
/* NIC enumeration                                                     */
/* ------------------------------------------------------------------ */

typedef ULONG (WINAPI *gaa_fn)(ULONG, ULONG, PVOID,
                              PIP_ADAPTER_ADDRESSES, PULONG);

static gaa_fn load_gaa(void)
{
    HMODULE h = LoadLibraryA("iphlpapi.dll");
    if (!h) return NULL;
    return (gaa_fn)(void *)GetProcAddress(h, "GetAdaptersAddresses");
}

static void push_nic(info_t *info, nic_t *nic)
{
    if (info->nic_count >= MAX_NICS) return;
    info->nics[info->nic_count++] = *nic;
}

static int collect_nics_gaa(info_t *info, gaa_fn gaa)
{
    ULONG  size = 16 * 1024;
    int    tries;
    IP_ADAPTER_ADDRESSES *list = NULL;
    IP_ADAPTER_ADDRESSES *a;
    ULONG  rc = ERROR_NO_DATA;

    /* GetAdaptersAddresses does not exist on Windows XP, and its struct
     * layout differs there anyway.  XP uses the legacy path below. */
    if (!gaa || g_os_major < 6) return 0;

    for (tries = 0; tries < 4; tries++) {
        list = (IP_ADAPTER_ADDRESSES *)malloc(size);
        if (!list) return 0;
        rc = gaa(AF_UNSPEC,
                 GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                 GAA_FLAG_SKIP_DNS_SERVER,
                 NULL, list, &size);
        if (rc == ERROR_SUCCESS) break;
        free(list);
        list = NULL;
        if (rc != ERROR_BUFFER_OVERFLOW) return 0;
        size += 16 * 1024;
    }
    if (!list) return 0;
    for (a = list; a; a = a->Next) {
        nic_t nic;
        IP_ADAPTER_UNICAST_ADDRESS *ua;


        memset(&nic, 0, sizeof(nic));
        wide_to_utf8(a->FriendlyName, nic.desc, sizeof(nic.desc));
        wide_to_utf8(a->Description, nic.name, sizeof(nic.name));
        nic.flags = classify_adapter(nic.desc, nic.name, a->IfType);

        if (mac_is_zero(a->PhysicalAddress, a->PhysicalAddressLength) ||
            a->PhysicalAddressLength == 0) {
            nic.flags |= NIC_NO_MAC;
        } else {
            mac_to_text(a->PhysicalAddress, a->PhysicalAddressLength,
                        nic.mac, sizeof(nic.mac));
        }

        if (a->OperStatus == IfOperStatusUp) nic.flags |= NIC_UP;

        for (ua = a->FirstUnicastAddress; ua; ua = ua->Next) {
            struct sockaddr *sa = ua->Address.lpSockaddr;
            if (!sa) continue;

            if (sa->sa_family == AF_INET && nic.n4 < MAX_ADDR) {
                struct sockaddr_in *v4 = (struct sockaddr_in *)sa;
                char buf[48];
                ipv4_to_text((unsigned int)v4->sin_addr.s_addr, buf, sizeof(buf));
                dcg_copy(nic.ipv4[nic.n4++], 48, buf);
            } else if (sa->sa_family == AF_INET6 && nic.n6 < MAX_ADDR) {
                struct sockaddr_in6 *v6 = (struct sockaddr_in6 *)sa;
                unsigned char raw[16];
                char buf[64];

                memcpy(raw, &v6->sin6_addr, 16);
                ipv6_to_text(raw, buf, sizeof(buf));

                /* drop the link-local noise unless it is all we have */
                if (strncmp(buf, "fe80", 4) == 0) {
                    if (nic.n6 > 0) continue;
                }
                dcg_copy(nic.ipv6[nic.n6++], 64, buf);
            }
        }

        if (nic.flags & NIC_WIRELESS) dcg_copy(nic.kind, sizeof(nic.kind), "无线");
        else if (nic.flags & NIC_LOOPBACK) dcg_copy(nic.kind, sizeof(nic.kind), "回环");
        else if (nic.flags & NIC_VIRTUAL) dcg_copy(nic.kind, sizeof(nic.kind), "虚拟");
        else dcg_copy(nic.kind, sizeof(nic.kind), "有线");

        if (nic.mac[0] || nic.n4 || nic.n6) push_nic(info, &nic);
    }

    free(list);
    return 1;
}

static void collect_nics_legacy(info_t *info)
{
    ULONG size = 16 * 1024;
    IP_ADAPTER_INFO *list = NULL;
    IP_ADAPTER_INFO *a;
    int   tries;

    for (tries = 0; tries < 2; tries++) {
        list = (IP_ADAPTER_INFO *)malloc(size);
        if (!list) return;
        if (GetAdaptersInfo(list, &size) == ERROR_SUCCESS) break;
        free(list);
        list = NULL;
        size += 8 * 1024;
    }
    if (!list) return;

    for (a = list; a; a = a->Next) {
        nic_t nic;
        IP_ADDR_STRING *ip;

        memset(&nic, 0, sizeof(nic));
        cp_to_utf8(CP_ACP, a->Description, nic.desc, sizeof(nic.desc));
        dcg_copy(nic.name, sizeof(nic.name), a->AdapterName);
        nic.flags = classify_adapter(nic.desc, nic.name, (DWORD)a->Type);
        if (a->Type == MIB_IF_TYPE_LOOPBACK) nic.flags |= NIC_LOOPBACK;

        if (mac_is_zero(a->Address, a->AddressLength))
            nic.flags |= NIC_NO_MAC;
        else
            mac_to_text(a->Address, a->AddressLength, nic.mac, sizeof(nic.mac));

        for (ip = &a->IpAddressList; ip; ip = ip->Next) {
            if (ip->IpAddress.String[0] && nic.n4 < MAX_ADDR)
                dcg_copy(nic.ipv4[nic.n4++], 48, ip->IpAddress.String);
        }

        if (nic.flags & NIC_WIRELESS) dcg_copy(nic.kind, sizeof(nic.kind), "无线");
        else if (nic.flags & NIC_LOOPBACK) dcg_copy(nic.kind, sizeof(nic.kind), "回环");
        else if (nic.flags & NIC_VIRTUAL) dcg_copy(nic.kind, sizeof(nic.kind), "虚拟");
        else dcg_copy(nic.kind, sizeof(nic.kind), "有线");

        if (nic.mac[0] || nic.n4) push_nic(info, &nic);
    }

    free(list);
}

/* Score an adapter for "which one identifies this machine". */
static int nic_score(const nic_t *n)
{
    int s = 0;
    int i;

    if (n->flags & NIC_LOOPBACK) return -100;
    if (n->flags & NIC_NO_MAC)   return -100;

    if (n->flags & NIC_UP) s += 20;
    if (!(n->flags & NIC_VIRTUAL)) s += 40;

    for (i = 0; i < n->n4; i++) {
        if (strncmp(n->ipv4[i], "169.254.", 8) == 0) continue;
        if (strncmp(n->ipv4[i], "127.", 4) == 0) continue;
        s += 60;
        break;
    }
    return s;
}

static void promote_primary(info_t *info)
{
    int best = 0;
    int best_score = -1000;
    int i;

    for (i = 0; i < info->nic_count; i++) {
        int sc = nic_score(&info->nics[i]);
        if (sc > best_score) { best_score = sc; best = i; }
    }
    if (best != 0) {
        nic_t t = info->nics[0];
        info->nics[0] = info->nics[best];
        info->nics[best] = t;
    }
}

/* ------------------------------------------------------------------ */
/* disk enumeration                                                    */
/* ------------------------------------------------------------------ */

static const char *bus_name(int type)
{
    switch (type) {
    case BusTypeScsi:     return "SCSI";
    case BusTypeAtapi:    return "ATAPI";
    case BusTypeAta:      return "ATA";
    case BusType1394:     return "1394";
    case BusTypeUsb:      return "USB";
    case BusTypeRAID:     return "RAID";
    case DCG_BUS_ISCSI:   return "iSCSI";
    case DCG_BUS_SAS:     return "SAS";
    case DCG_BUS_SATA:    return "SATA";
    case DCG_BUS_SD:      return "SD";
    case DCG_BUS_MMC:     return "MMC";
    case DCG_BUS_VIRTUAL: return "Virtual";
    case DCG_BUS_NVME:    return "NVMe";
    default:              return "Unknown";
    }
}

/* STORAGE_DEVICE_DESCRIPTOR strings are only valid inside the buffer. */
static void descriptor_string(const unsigned char *base, DWORD offset, char *dst,
                             size_t dstsz)
{
    dst[0] = '\0';
    if (offset == 0) return;
    cp_to_utf8(CP_ACP, (const char *)(base + offset), dst, dstsz);
    dcg_trim(dst);
}

static int query_descriptor(HANDLE h, STORAGE_PROPERTY_QUERY *query,
                            unsigned char **out_buf, DWORD *out_len)
{
    DWORD  need = 0;
    unsigned char *buf;

    *out_buf = NULL;
    *out_len = 0;

    query->PropertyId = StorageDeviceProperty;
    query->QueryType = PropertyStandardQuery;

    DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, query, sizeof(*query),
                    NULL, 0, &need, NULL);
    if (need < sizeof(STORAGE_DEVICE_DESCRIPTOR)) need = 1024;

    for (;;) {
        DWORD got = 0;
        buf = (unsigned char *)malloc(need);
        if (!buf) return 0;
        if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, query, sizeof(*query),
                            buf, need, &got, NULL)) {
            *out_buf = buf;
            *out_len = got;
            return 1;
        }
        free(buf);
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || need > (1u << 20))
            return 0;
        need *= 2;
    }
}

static void collect_disks(info_t *info)
{
    int index;

    for (index = 0; index < MAX_DISKS; index++) {
        char  path[48];
        HANDLE h;
        disk_t d;
        STORAGE_PROPERTY_QUERY query;
        unsigned char *buf = NULL;
        DWORD  len = 0;
        DWORD  last;

        snprintf(path, sizeof(path), "\\\\.\\PhysicalDrive%d", index);

        h = CreateFileA(path, GENERIC_READ,
                        FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE)
            h = CreateFileA(path, 0,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                            OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) {
            last = GetLastError();
            if (last == ERROR_FILE_NOT_FOUND || last == ERROR_PATH_NOT_FOUND ||
                last == ERROR_ACCESS_DENIED)
                break;               /* no such drive -> enumeration finished */
            continue;
        }

        memset(&d, 0, sizeof(d));
        snprintf(d.dev, sizeof(d.dev), "PhysicalDrive%d", index);
        dcg_copy(d.bus, sizeof(d.bus), "Unknown");

        if (query_descriptor(h, &query, &buf, &len)) {
            STORAGE_DEVICE_DESCRIPTOR *dd = (STORAGE_DEVICE_DESCRIPTOR *)buf;

            descriptor_string(buf, dd->VendorIdOffset, d.model, sizeof(d.model));
            {
                char prod[96];
                descriptor_string(buf, dd->ProductIdOffset, prod, sizeof(prod));
                if (prod[0]) {
                    if (d.model[0]) dcg_append(d.model, sizeof(d.model), " ");
                    dcg_append(d.model, sizeof(d.model), prod);
                }
            }
            if (!d.model[0])
                descriptor_string(buf, dd->ProductIdOffset, d.model, sizeof(d.model));

            descriptor_string(buf, dd->SerialNumberOffset, d.serial, sizeof(d.serial));
            dcg_trim(d.serial);
            dcg_copy(d.bus, sizeof(d.bus), bus_name((int)dd->BusType));

            free(buf);
        }

        {
            GET_LENGTH_INFORMATION gli;
            DWORD got = 0;
            if (DeviceIoControl(h, IOCTL_DISK_GET_LENGTH_INFO, NULL, 0,
                                &gli, sizeof(gli), &got, NULL))
                d.bytes = (unsigned long long)gli.Length.QuadPart;
        }

        CloseHandle(h);

        if (!d.serial[0]) {
            /* Querying the descriptor needs elevation on some builds and
             * USB bridges hide the serial; the volume serial number is a
             * weaker but always-readable fallback. */
            DWORD volser = 0;
            if (index == 0 &&
                GetVolumeInformationA("C:\\", NULL, 0, &volser, NULL, NULL, NULL, 0)) {
                snprintf(d.serial, sizeof(d.serial), "%08X", (unsigned)volser);
                d.serial_from_volume = 1;
            } else {
                continue;
            }
        }

        if (info->disk_count < MAX_DISKS)
            info->disks[info->disk_count++] = d;
        if (info->disk_count >= MAX_DISKS) break;
    }

    /* A machine with no physical drive at all: still report the volume serial. */
    if (info->disk_count == 0) {
        DWORD volser = 0;
        if (GetVolumeInformationA("C:\\", NULL, 0, &volser, NULL, NULL, NULL, 0)) {
            disk_t d;
            memset(&d, 0, sizeof(d));
            dcg_copy(d.dev, sizeof(d.dev), "C:");
            dcg_copy(d.model, sizeof(d.model), "系统卷");
            snprintf(d.serial, sizeof(d.serial), "%08X", (unsigned)volser);
            d.serial_from_volume = 1;
            info->disks[info->disk_count++] = d;
        }
    }
}

/* ------------------------------------------------------------------ */
/* OS identity                                                         */
/* ------------------------------------------------------------------ */
static const char *arch_name(WORD a)
{
    switch (a) {
    case PROCESSOR_ARCHITECTURE_AMD64: return "x64";
    case PROCESSOR_ARCHITECTURE_INTEL: return "x86";
    case PROCESSOR_ARCHITECTURE_ARM64: return "arm64";
    case PROCESSOR_ARCHITECTURE_ARM:   return "arm";
    default:                            return "unknown";
    }
}

static void build_os_string(info_t *info)
{
    dcg_rtl_osversioninfo vi;
    rtl_get_version_fn    fn;
    HMODULE ntdll;
    const char *name = "Windows";
    SYSTEM_INFO si;
    char build[40];

    memset(&vi, 0, sizeof(vi));
    vi.dwOSVersionInfoSize = sizeof(vi);

    ntdll = GetModuleHandleA("ntdll.dll");
    fn = ntdll ? (rtl_get_version_fn)(void *)GetProcAddress(ntdll, "RtlGetVersion")
               : NULL;
    if (fn) {
        fn(&vi);
    } else {
        OSVERSIONINFOA o;
        memset(&o, 0, sizeof(o));
        o.dwOSVersionInfoSize = sizeof(o);
        if (GetVersionExA(&o)) {
            vi.dwMajorVersion = o.dwMajorVersion;
            vi.dwMinorVersion = o.dwMinorVersion;
            vi.dwBuildNumber  = o.dwBuildNumber;
        }
    }

    if (vi.dwMajorVersion == 5 && vi.dwMinorVersion == 0)      name = "Windows 2000";
    else if (vi.dwMajorVersion == 5 && vi.dwMinorVersion == 1) name = "Windows XP";
    else if (vi.dwMajorVersion == 5 && vi.dwMinorVersion == 2) name = "Windows XP x64 / Server 2003";
    else if (vi.dwMajorVersion == 6 && vi.dwMinorVersion == 0) name = "Windows Vista";
    else if (vi.dwMajorVersion == 6 && vi.dwMinorVersion == 1) name = "Windows 7";
    else if (vi.dwMajorVersion == 6 && vi.dwMinorVersion == 2) name = "Windows 8";
    else if (vi.dwMajorVersion == 6 && vi.dwMinorVersion == 3) name = "Windows 8.1";
    else if (vi.dwMajorVersion == 10 && vi.dwBuildNumber >= 22000) name = "Windows 11";
    else if (vi.dwMajorVersion == 10)                          name = "Windows 10";
    else if (vi.dwMajorVersion > 10)                           name = "Windows 11";

    GetNativeSystemInfo(&si);
    dcg_copy(info->arch, sizeof(info->arch), arch_name(si.wProcessorArchitecture));

    snprintf(build, sizeof(build), "build %lu", (unsigned long)vi.dwBuildNumber);
    snprintf(info->os, sizeof(info->os), "%s (%s)", name, build);
}

/* ------------------------------------------------------------------ */
/* host name                                                           */
/* ------------------------------------------------------------------ */

static void build_host_string(info_t *info)
{
    wchar_t wbuf[256];
    DWORD   len = (DWORD)(sizeof(wbuf) / sizeof(wbuf[0]));

    if (GetComputerNameW(wbuf, &len))
        wide_to_utf8(wbuf, info->host, sizeof(info->host));
    else if (GetComputerNameA((char *)wbuf, &len))
        cp_to_utf8(CP_ACP, (char *)wbuf, info->host, sizeof(info->host));
    else
        dcg_copy(info->host, sizeof(info->host), "unknown");
}

/* ------------------------------------------------------------------ */
/* clipboard                                                           */
/* ------------------------------------------------------------------ */

/*
 * Both CF_UNICODETEXT and CF_TEXT are published: modern applications take
 * the wide version, while XP-era ANSI tools read CF_TEXT.  The owning
 * window is NULL, which is allowed on XP and later and avoids needing a
 * message loop.
 */
int plat_clipboard_put(const char *utf8)
{
    int      wlen, alen, ok = 0;
    wchar_t *w = NULL;
    char    *a = NULL;
    HGLOBAL  hw = NULL, ha = NULL;
    wchar_t *dw = NULL;
    char    *da = NULL;

    if (!utf8) return 0;

    /* UTF-8 -> UTF-16 */
    wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
    if (wlen <= 0) return 0;
    w = (wchar_t *)malloc((size_t)wlen * sizeof(wchar_t));
    if (!w) return 0;
    if (MultiByteToWideChar(CP_UTF8, 0, utf8, -1, w, wlen) <= 0) goto done;

    /* UTF-8 -> ANSI (system code page) */
    alen = WideCharToMultiByte(CP_ACP, 0, w, -1, NULL, 0, NULL, NULL);
    if (alen > 0) {
        a = (char *)malloc((size_t)alen);
        if (!a) goto done;
        if (WideCharToMultiByte(CP_ACP, 0, w, -1, a, alen, NULL, NULL) <= 0) {
            free(a);
            a = NULL;
            alen = 0;
        }
    }

    if (!OpenClipboard(NULL)) goto done;
    if (!EmptyClipboard()) goto close_clip;

    hw = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT,
                     (SIZE_T)wlen * sizeof(wchar_t));
    if (!hw) goto close_clip;
    dw = (wchar_t *)GlobalLock(hw);
    if (!dw) goto close_clip;
    memcpy(dw, w, (size_t)wlen * sizeof(wchar_t));
    GlobalUnlock(hw);

    if (!SetClipboardData(CF_UNICODETEXT, hw)) {
        GlobalFree(hw);
        hw = NULL;
        goto close_clip;
    }
    hw = NULL;   /* clipboard owns it now */

    ok = 1;

    if (a && alen > 0) {
        ha = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, (SIZE_T)alen);
        if (ha) {
            da = (char *)GlobalLock(ha);
            if (da) {
                memcpy(da, a, (size_t)alen);
                GlobalUnlock(ha);
                if (!SetClipboardData(CF_TEXT, ha)) {
                    GlobalFree(ha);
                    ha = NULL;
                } else {
                    ha = NULL;
                }
            } else {
                GlobalFree(ha);
                ha = NULL;
            }
        }
    }

close_clip:
    CloseClipboard();
    if (hw) GlobalFree(hw);
    if (ha) GlobalFree(ha);

done:
    free(w);
    free(a);
    return ok;
}

/* ------------------------------------------------------------------ */
/* entry point used by main.c                                          */
/* ------------------------------------------------------------------ */

int plat_collect(info_t *info)
{
    gaa_fn gaa;

    detect_os_version();
    build_host_string(info);
    build_os_string(info);

    gaa = load_gaa();
    if (!collect_nics_gaa(info, gaa))
        collect_nics_legacy(info);
    promote_primary(info);
    collect_disks(info);
    return 0;
}
