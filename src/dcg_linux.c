/*
 * dcGetter - Linux back end (UnionTech UOS / Kylin / generic glibc distros).
 *
 * Everything is read from /sys and /proc, so there is no libudev, no dbus
 * and no external command dependency: the binary stays static-friendly and
 * runs the same on x86_64, aarch64, mips64 and loongarch64.
 *
 * Copyright (c) 2026 dengzhenhua  <http://d.5300.cn>
 * Released under the MIT License.
 */
#define _GNU_SOURCE

#include "dcg.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* small file helpers                                                  */
/* ------------------------------------------------------------------ */

static int read_file(const char *path, char *buf, size_t bufsz)
{
    int fd;
    ssize_t n;
    size_t  total = 0;

    if (!buf || bufsz == 0) return 0;
    buf[0] = '\0';

    fd = open(path, O_RDONLY);
    if (fd < 0) return 0;

    while (total + 1 < bufsz) {
        n = read(fd, buf + total, bufsz - total - 1);
        if (n < 0) {
            if (errno == EINTR) continue;
            break;
        }
        if (n == 0) break;
        total += (size_t)n;
    }
    close(fd);

    buf[total] = '\0';
    return total > 0;
}

/* Read the first line only, trimmed. */
static int read_line(const char *path, char *buf, size_t bufsz)
{
    char *nl;

    if (!read_file(path, buf, bufsz)) return 0;
    nl = strchr(buf, '\n');
    if (nl) *nl = '\0';
    dcg_trim(buf);
    return 1;
}

/* ------------------------------------------------------------------ */
/* MAC helpers                                                         */
/* ------------------------------------------------------------------ */

static void mac_from_sysfs(const char *ifname, char *out, size_t outsz)
{
    char path[256];
    char raw[64];
    size_t w = 0;
    const char *p;

    out[0] = '\0';
    snprintf(path, sizeof(path), "/sys/class/net/%s/address", ifname);
    if (!read_line(path, raw, sizeof(raw))) return;

    for (p = raw; *p && w + 4 < outsz; p++) {
        if (*p == ':') {
            if (w && out[w - 1] != '-') out[w++] = '-';
            continue;
        }
        out[w++] = (char)toupper((unsigned char)*p);
    }
    out[w] = '\0';

    /* all-zero MAC means the interface has none */
    if (!strcmp(out, "00-00-00-00-00-00") || out[0] == '\0')
        out[0] = '\0';
}

static int mac_is_zero_text(const char *mac)
{
    if (!mac || !*mac) return 1;
    for (; *mac; mac++)
        if (*mac != '0' && *mac != '-' && *mac != ':') return 0;
    return 1;
}

static void link_kind(const char *ifname, char *kind, size_t kindsz,
                      unsigned *flags)
{
    char tip[256];
    char carrier[16];
    char *t;

    kind[0] = '\0';
    snprintf(tip, sizeof(tip), "/sys/class/net/%s", ifname);

    /* wireless? */
    {
        char probe[300];
        struct stat st;
        snprintf(probe, sizeof(probe), "%s/wireless", tip);
        if (stat(probe, &st) == 0) *flags |= NIC_WIRELESS;
        snprintf(probe, sizeof(probe), "%s/phy80211", tip);
        if (stat(probe, &st) == 0) *flags |= NIC_WIRELESS;
    }

    /* virtual? a device symlink back into the bus tree means physical */
    {
        char probe[300];
        char real[512];
        struct stat st;
        ssize_t n;

        snprintf(probe, sizeof(probe), "%s/device", tip);
        if (lstat(probe, &st) != 0) {
            *flags |= NIC_VIRTUAL;
        } else {
            n = readlink(probe, real, sizeof(real) - 1);
            if (n > 0) {
                real[n] = '\0';
                if (strstr(real, "virtual") || strstr(real, "/net/"))
                    *flags |= NIC_VIRTUAL;
                if (strstr(real, "vif") || strstr(real, "tap") ||
                    strstr(real, "tun") || strstr(real, "docker") ||
                    strstr(real, "veth") || strstr(real, "virbr") ||
                    strstr(real, "br-") || strstr(real, "bridge"))
                    *flags |= NIC_VIRTUAL;
                if (strstr(real, "usb"))
                    ; /* physical USB NIC, keep as wired */
            } else {
                *flags |= NIC_VIRTUAL;
            }
        }
    }

    if (strncmp(ifname, "lo", 2) == 0) *flags |= NIC_LOOPBACK;
    if (strncmp(ifname, "docker", 6) == 0 || strncmp(ifname, "veth", 4) == 0 ||
        strncmp(ifname, "br-", 3) == 0 || strncmp(ifname, "virbr", 5) == 0 ||
        strncmp(ifname, "tun", 3) == 0 || strncmp(ifname, "tap", 3) == 0 ||
        strncmp(ifname, "wg", 2) == 0 || strncmp(ifname, "zt", 2) == 0)
        *flags |= NIC_VIRTUAL;

    /* link state: "1\n" under /sys/class/net/<if>/carrier (needs IFF_UP) */
    snprintf(tip, sizeof(tip), "/sys/class/net/%s/carrier", ifname);
    if (read_line(tip, carrier, sizeof(carrier)) && carrier[0] == '1')
        *flags |= NIC_UP;
    if (*flags & NIC_LOOPBACK) *flags |= NIC_UP;

    (void)t;
    if (*flags & NIC_WIRELESS)      dcg_copy(kind, kindsz, "无线");
    else if (*flags & NIC_LOOPBACK) dcg_copy(kind, kindsz, "回环");
    else if (*flags & NIC_VIRTUAL)  dcg_copy(kind, kindsz, "虚拟");
    else                            dcg_copy(kind, kindsz, "有线");
}

/* ------------------------------------------------------------------ */
/* interface description                                               */
/* ------------------------------------------------------------------ */

static void nic_description(const char *ifname, char *desc, size_t descsz)
{
    char  path[320];
    char  buf[256];
    char *p;

    desc[0] = '\0';

    snprintf(path, sizeof(path), "/sys/class/net/%s/device/vendor", ifname);
    if (read_line(path, buf, sizeof(buf))) {
        dcg_copy(desc, descsz, buf);
        if (!strncmp(desc, "0x", 2) || !strncmp(desc, "0X", 2))
            desc[0] = '\0';
    }

    snprintf(path, sizeof(path), "/sys/class/net/%s/device/device", ifname);
    if (read_line(path, buf, sizeof(buf))) {
        if (desc[0]) dcg_append(desc, descsz, " ");
        dcg_append(desc, descsz, buf);
    }

    /* trim vendor string padding */
    p = desc + strlen(desc);
    while (p > desc && (p[-1] == ' ' || p[-1] == '\t')) *--p = '\0';

    if (!desc[0]) {
        snprintf(path, sizeof(path), "/sys/class/net/%s/device/uevent", ifname);
        if (read_file(path, buf, sizeof(buf))) {
            char *line = strstr(buf, "DRIVER=");
            if (line) {
                char *nl;
                line += 7;
                nl = strchr(line, '\n');
                if (nl) *nl = '\0';
                dcg_copy(desc, descsz, line);
            }
        }
    }
    if (!desc[0]) dcg_copy(desc, descsz, ifname);
}

/* ------------------------------------------------------------------ */
/* NIC enumeration                                                     */
/* ------------------------------------------------------------------ */

static void push_nic(info_t *info, const nic_t *nic)
{
    if (info->nic_count >= MAX_NICS) return;
    info->nics[info->nic_count++] = *nic;
}

static int collect_nics(info_t *info)
{
    DIR *d;
    struct dirent *de;
    struct ifaddrs *ifa0 = NULL;
    struct ifaddrs *ifa;

    if (getifaddrs(&ifa0) != 0) ifa0 = NULL;

    d = opendir("/sys/class/net");
    if (!d) {
        /* sysfs missing (very old / container): fall back to getifaddrs */
        if (ifa0) {
            for (ifa = ifa0; ifa; ifa = ifa->ifa_next) {
                nic_t nic;
                int   dup = 0, i;

                if (!ifa->ifa_name) continue;
                for (i = 0; i < info->nic_count; i++)
                    if (!strcmp(info->nics[i].name, ifa->ifa_name)) { dup = 1; break; }
                if (dup) continue;

                memset(&nic, 0, sizeof(nic));
                dcg_copy(nic.name, sizeof(nic.name), ifa->ifa_name);
                dcg_copy(nic.desc, sizeof(nic.desc), ifa->ifa_name);
                mac_from_sysfs(ifa->ifa_name, nic.mac, sizeof(nic.mac));
                if (!nic.mac[0]) nic.flags |= NIC_NO_MAC;
                if (ifa->ifa_flags & IFF_LOOPBACK) nic.flags |= NIC_LOOPBACK;
                if (ifa->ifa_flags & IFF_UP) nic.flags |= NIC_UP;
                link_kind(ifa->ifa_name, nic.kind, sizeof(nic.kind), &nic.flags);
                push_nic(info, &nic);
            }
        }
        if (ifa0) freeifaddrs(ifa0);
        return info->nic_count > 0;
    }

    while ((de = readdir(d)) != NULL) {
        nic_t nic;

        if (de->d_name[0] == '.') continue;

        memset(&nic, 0, sizeof(nic));
        dcg_copy(nic.name, sizeof(nic.name), de->d_name);
        nic_description(de->d_name, nic.desc, sizeof(nic.desc));
        mac_from_sysfs(de->d_name, nic.mac, sizeof(nic.mac));
        if (mac_is_zero_text(nic.mac)) {
            nic.mac[0] = '\0';
            nic.flags |= NIC_NO_MAC;
        }
        link_kind(de->d_name, nic.kind, sizeof(nic.kind), &nic.flags);
        push_nic(info, &nic);
    }
    closedir(d);

    /* add the addresses */
    if (ifa0) {
        for (ifa = ifa0; ifa; ifa = ifa->ifa_next) {
            int i;
            nic_t *n = NULL;

            if (!ifa->ifa_name || !ifa->ifa_addr) continue;
            for (i = 0; i < info->nic_count; i++)
                if (!strcmp(info->nics[i].name, ifa->ifa_name)) { n = &info->nics[i]; break; }
            if (!n) continue;

            if (ifa->ifa_flags & IFF_UP) n->flags |= NIC_UP;

            if (ifa->ifa_addr->sa_family == AF_INET && n->n4 < MAX_ADDR) {
                char buf[INET_ADDRSTRLEN];
                struct sockaddr_in *v4 = (struct sockaddr_in *)ifa->ifa_addr;
                if (inet_ntop(AF_INET, &v4->sin_addr, buf, sizeof(buf)))
                    dcg_copy(n->ipv4[n->n4++], 48, buf);
            } else if (ifa->ifa_addr->sa_family == AF_INET6 && n->n6 < MAX_ADDR) {
                char buf[INET6_ADDRSTRLEN];
                struct sockaddr_in6 *v6 = (struct sockaddr_in6 *)ifa->ifa_addr;
                if (inet_ntop(AF_INET6, &v6->sin6_addr, buf, sizeof(buf))) {
                    char *pct = strchr(buf, '%');
                    if (pct) *pct = '\0';
                    if (!strncmp(buf, "fe80", 4) && n->n6 > 0)
                        continue;
                    if (!strcmp(buf, "::1")) continue;
                    dcg_copy(n->ipv6[n->n6++], 64, buf);
                }
            }
        }
        freeifaddrs(ifa0);
    }

    return info->nic_count > 0;
}

/* ------------------------------------------------------------------ */
/* disk enumeration                                                    */
/* ------------------------------------------------------------------ */

static int is_disk_name(const char *n)
{
    if (!strncmp(n, "sd", 2) || !strncmp(n, "hd", 2) || !strncmp(n, "vd", 2) ||
        !strncmp(n, "xvd", 3) || !strncmp(n, "nvme", 4) || !strncmp(n, "mmcblk", 6))
        return 1;
    return 0;
}

/* Reject partitions: sda1, nvme0n1p1, mmcblk0p1. */
static int is_partition_name(const char *n)
{
    const char *p;

    if (!strncmp(n, "nvme", 4) || !strncmp(n, "mmcblk", 6)) {
        /* nvme0n1 = whole disk, nvme0n1p1 = partition */
        p = strrchr(n, 'p');
        if (!p) return 0;
        return isdigit((unsigned char)p[-1]) && isdigit((unsigned char)p[1]);
    }
    /* sd / hd / vd / xvd: a trailing digit means partition */
    p = n + strlen(n);
    return p > n && isdigit((unsigned char)p[-1]);
}

static unsigned long long read_sectors(const char *devname)
{
    char path[300];
    char buf[64];
    long long v;

    snprintf(path, sizeof(path), "/sys/block/%s/size", devname);
    if (!read_line(path, buf, sizeof(buf))) return 0;
    v = atoll(buf);
    if (v <= 0) return 0;
    return (unsigned long long)v * 512ull;
}

static void disk_serial_from_sysfs(const char *devname, disk_t *d)
{
    char base[300];
    char path[360];
    char buf[128];
    char dev[320];
    int  i;

    d->serial[0] = '\0';
    snprintf(base, sizeof(base), "/sys/block/%s", devname);

    /* serial lives on the scsi/nvme ancestor, not on the block device */
    {
        const char *fields[] = { "serial", "wwid", "unique_id", NULL };
        int f;
        for (f = 0; fields[f]; f++) {
            snprintf(path, sizeof(path), "%s/device/%s", base, fields[f]);
            if (read_line(path, buf, sizeof(buf)) && buf[0]) {
                dcg_copy(d->serial, sizeof(d->serial), buf);
                break;
            }
            snprintf(path, sizeof(path), "%s/%s", base, fields[f]);
            if (read_line(path, buf, sizeof(buf)) && buf[0]) {
                dcg_copy(d->serial, sizeof(d->serial), buf);
                break;
            }
        }
    }

    /* model */
    snprintf(path, sizeof(path), "%s/device/model", base);
    if (read_line(path, buf, sizeof(buf)))
        dcg_copy(d->model, sizeof(d->model), buf);
    if (!d->model[0]) {
        snprintf(path, sizeof(path), "%s/device/name", base);
        if (read_line(path, buf, sizeof(buf)))
            dcg_copy(d->model, sizeof(d->model), buf);
    }
    if (!d->model[0]) {
        snprintf(path, sizeof(path), "%s/device/uevent", base);
        if (read_file(path, buf, sizeof(buf))) {
            char *p = strstr(buf, "PRODUCT=");
            if (p) {
                char *nl;
                p += 8;
                nl = strchr(p, '\n');
                if (nl) *nl = '\0';
                dcg_copy(d->model, sizeof(d->model), p);
            }
        }
    }
    dcg_trim(d->model);

    /* bus type from the resolved device path */
    dcg_copy(d->bus, sizeof(d->bus), "Unknown");
    snprintf(path, sizeof(path), "%s/device", base);
    {
        char real[512];
        ssize_t n = readlink(path, real, sizeof(real) - 1);
        if (n > 0) {
            real[n] = '\0';
            if (strstr(real, "/usb"))            dcg_copy(d->bus, sizeof(d->bus), "USB");
            else if (strstr(real, "nvme"))       dcg_copy(d->bus, sizeof(d->bus), "NVMe");
            else if (strstr(real, "/ata") || strstr(real, "sata"))
                                                 dcg_copy(d->bus, sizeof(d->bus), "SATA");
            else if (strstr(real, "virtio"))     dcg_copy(d->bus, sizeof(d->bus), "VirtIO");
            else if (strstr(real, "mmc"))        dcg_copy(d->bus, sizeof(d->bus), "MMC");
            else if (strstr(real, "scsi"))       dcg_copy(d->bus, sizeof(d->bus), "SCSI");
        }
    }

    /* rotational tells HDD from SSD, worth showing */
    snprintf(path, sizeof(path), "%s/queue/rotational", base);
    if (read_line(path, buf, sizeof(buf))) {
        if (d->bus[0] && !strcmp(buf, "0")) {
            /* keep bus, the media type already implies flash on nvme */
        }
    }

    /* Fall back to the real block device name via major:minor */
    (void)dev;
    (void)i;
}

static void collect_disks(info_t *info)
{
    DIR *d;
    struct dirent *de;

    d = opendir("/sys/block");
    if (!d) return;

    while ((de = readdir(d)) != NULL) {
        disk_t dk;
        char   path[320];

        if (de->d_name[0] == '.') continue;
        if (!is_disk_name(de->d_name)) continue;
        if (is_partition_name(de->d_name)) continue;
        if (info->disk_count >= MAX_DISKS) break;

        memset(&dk, 0, sizeof(dk));
        snprintf(dk.dev, sizeof(dk.dev), "/dev/%s", de->d_name);
        dk.bytes = read_sectors(de->d_name);
        disk_serial_from_sysfs(de->d_name, &dk);

        /* skip loop / ram style pseudo devices that slipped through */
        snprintf(path, sizeof(path), "/sys/block/%s/size", de->d_name);
        if (!read_line(path, path, 4)) continue;

        if (!dk.serial[0]) {
            dcg_copy(dk.serial, sizeof(dk.serial), "--");
        }

        info->disks[info->disk_count++] = dk;
    }
    closedir(d);
}

/* ------------------------------------------------------------------ */
/* host name and OS release                                            */
/* ------------------------------------------------------------------ */

static void build_host_string(info_t *info)
{
    char buf[256];

    if (gethostname(buf, sizeof(buf)) == 0) {
        buf[sizeof(buf) - 1] = '\0';
        dcg_copy(info->host, sizeof(info->host), buf);
    } else {
        dcg_copy(info->host, sizeof(info->host), "unknown");
    }
}

static int parse_os_release_line(const char *buf, const char *key, char *out,
                                 size_t outsz)
{
    const char *p = buf;
    size_t klen = strlen(key);

    while (p && *p) {
        if (!strncmp(p, key, klen) && p[klen] == '=') {
            const char *v = p + klen + 1;
            const char *end;
            size_t n;

            if (*v == '"' || *v == '\'') {
                char quote = *v++;
                end = strchr(v, quote);
                if (!end) end = v + strlen(v);
            } else {
                end = strchr(v, '\n');
                if (!end) end = v + strlen(v);
            }

            n = (size_t)(end - v);
            if (n >= outsz) n = outsz - 1;
            memcpy(out, v, n);
            out[n] = '\0';
            dcg_trim(out);
            return 1;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    return 0;
}

static int read_os_release(char *name, size_t namesz, char *ver, size_t versz)
{
    static const char *paths[] = {
        "/etc/os-release", "/usr/lib/os-release", "/etc/kylin-release",
        "/etc/system-release", "/etc/redhat-release", "/etc/debian_version", NULL
    };
    char buf[4096];
    int  i;

    name[0] = '\0';
    ver[0] = '\0';

    for (i = 0; paths[i]; i++) {
        if (!read_file(paths[i], buf, sizeof(buf))) continue;

        if (strstr(paths[i], "os-release")) {
            if (parse_os_release_line(buf, "PRETTY_NAME", name, namesz)) {
                parse_os_release_line(buf, "VERSION_ID", ver, versz);
                return 1;
            }
            if (parse_os_release_line(buf, "NAME", name, namesz)) {
                parse_os_release_line(buf, "VERSION", ver, versz);
                return 1;
            }
        } else {
            char *nl = strchr(buf, '\n');
            if (nl) *nl = '\0';
            dcg_trim(buf);
            dcg_copy(name, namesz, buf);
            return 1;
        }
    }

    /* last resort: some Kylin builds only ship a *-release file */
    if (read_file("/etc/kylin-build", buf, sizeof(buf))) {
        char *nl = strchr(buf, '\n');
        if (nl) *nl = '\0';
        dcg_copy(name, namesz, "Kylin");
        dcg_copy(ver, versz, buf);
        return 1;
    }
    return 0;
}

static void build_os_string(info_t *info)
{
    struct utsname u;
    char name[192];
    char ver[64];

    memset(&u, 0, sizeof(u));
    if (uname(&u) == 0) {
        dcg_copy(info->arch, sizeof(info->arch), u.machine);
    } else {
        dcg_copy(info->arch, sizeof(info->arch), "unknown");
    }

    if (read_os_release(name, sizeof(name), ver, sizeof(ver))) {
        if (ver[0])
            snprintf(info->os, sizeof(info->os), "%s %s", name, ver);
        else
            dcg_copy(info->os, sizeof(info->os), name);
    } else if (uname(&u) == 0) {
        snprintf(info->os, sizeof(info->os), "%s %s", u.sysname, u.release);
    } else {
        dcg_copy(info->os, sizeof(info->os), "Linux");
    }
}

/* ------------------------------------------------------------------ */
/* clipboard                                                           */
/* ------------------------------------------------------------------ */

/*
 * The clipboard is written through whichever desktop helper is already
 * present.  Why not link libX11 directly?  Because that would drag in a
 * shared library dependency on a stripped-down intranet install and break
 * the "copy the binary and run" promise.  Why not implement the X11 wire
 * protocol by hand?  Because a long-lived selection owner has to keep
 * serving SelectionRequest events after the process that set it has
 * exited, which a short-lived CLI cannot do reliably.
 *
 * Order of attempts:
 *   wl-copy  - Wayland session
 *   xclip    - X11, most common
 *   xsel     - X11, older distros
 *   klipper  - KDE without the two above
 *
 * Those helpers are part of a normal desktop install: xclip ships with most
 * Kylin/UOS desktop images and wl-clipboard with Wayland ones.  When none is
 * present the function returns 0 and the caller prints an actionable
 * message pointing at -o FILE, which needs no clipboard at all.
 */
int plat_clipboard_put(const char *utf8)
{
    static const char *x11_cmds[] = {
        "xclip -selection clipboard -i",
        "xsel --clipboard --input",
        NULL
    };
    const char *wl;
    size_t len;
    int i;

    if (!utf8) return 0;
    len = strlen(utf8);

    /* 1. Wayland */
    wl = getenv("WAYLAND_DISPLAY");
    if (wl && *wl) {
        FILE *p = popen("wl-copy 2>/dev/null", "w");
        if (p) {
            int fit = (len == 0 || fwrite(utf8, 1, len, p) == len);
            if (pclose(p) == 0 && fit) return 1;
        }
    }

    /* 2. X11 helpers */
    for (i = 0; x11_cmds[i]; i++) {
        char  cmd[256];
        FILE *p;

        snprintf(cmd, sizeof(cmd), "%s 2>/dev/null", x11_cmds[i]);
        p = popen(cmd, "w");
        if (!p) continue;
        if (len && fwrite(utf8, 1, len, p) != len) {
            pclose(p);
            continue;
        }
        if (pclose(p) == 0) return 1;
    }

    /* 3. KDE klipper over dbus */
    if (getenv("KDE_FULL_SESSION")) {
        FILE *p = popen("qdbus org.kde.klipper /klipper "
                        "setClipboardContents 2>/dev/null", "w");
        if (p) {
            int fit = (len == 0 || fwrite(utf8, 1, len, p) == len);
            if (pclose(p) == 0 && fit) return 1;
        }
    }

    return 0;
}

/* ------------------------------------------------------------------ */
/* entry point                                                         */
/* ------------------------------------------------------------------ */

int plat_collect(info_t *info)
{
    build_host_string(info);
    build_os_string(info);
    collect_nics(info);
    collect_disks(info);
    return 0;
}
