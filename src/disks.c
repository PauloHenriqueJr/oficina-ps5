#include "common.h"

#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static bool read_marker(const char *root, const char *marker, char *out, size_t out_sz) {
    out[0] = '\0';
    char p[MAX_PATH_LEN];
    snprintf(p, sizeof(p), "%s/%s", root, marker);
    int fd = open(p, O_RDONLY);
    if (fd < 0) return false;
    ssize_t n = read(fd, out, out_sz - 1);
    close(fd);
    if (n <= 0) { out[0] = '\0'; return false; }
    out[n] = '\0';
    out[strcspn(out, "\r\n \t")] = '\0';
    return out[0] != '\0';
}

static bool is_mounted_usb(const char *root, const struct stat *parent) {
    struct stat st;
    if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) return false;
    if (parent && st.st_dev == parent->st_dev) return false;
    return true;
}

int disks_scan(DiskInfo *out, int max) {
    int n = 0;
    if (n < max) {
        int64_t tot = 0, fr = 0;
        if (get_disk_space("/data", &tot, &fr) == 0) {
            memset(&out[n], 0, sizeof(out[n]));
            strcpy(out[n].path, "/data");
            out[n].is_usb = false;
            out[n].total = tot;
            out[n].free_bytes = fr;
            n++;
        }
    }

    struct stat parent;
    bool has_parent = (stat("/mnt", &parent) == 0);
    for (int i = 0; i < 8 && n < max; i++) {
        char root[64];
        snprintf(root, sizeof(root), "/mnt/usb%d", i);
        if (!is_mounted_usb(root, has_parent ? &parent : NULL)) continue;
        int64_t tot = 0, fr = 0;
        if (get_disk_space(root, &tot, &fr) != 0) continue;
        memset(&out[n], 0, sizeof(out[n]));
        strncpy(out[n].path, root, sizeof(out[n].path) - 1);
        out[n].is_usb = true;
        out[n].total = tot;
        out[n].free_bytes = fr;
        if (!read_marker(root, OFICINA_SAVE_MARKER, out[n].save_id, sizeof(out[n].save_id))) {
            read_marker(root, OFICINA_SAVE_MARKER_LEGACY, out[n].save_id, sizeof(out[n].save_id));
        }
        read_marker(root, OFICINA_DL_MARKER, out[n].dl_id, sizeof(out[n].dl_id));
        n++;
    }
    return n;
}

bool disks_find_by_marker(const char *marker_name, const char *id, char *out_root, size_t out_sz) {
    if (!marker_name || !id || !id[0] || !out_root || out_sz == 0) return false;
    bool check_legacy_save = (strcmp(marker_name, OFICINA_SAVE_MARKER) == 0);
    DiskInfo list[MAX_DISKS];
    int n = disks_scan(list, MAX_DISKS);
    for (int i = 0; i < n; i++) {
        if (!list[i].is_usb) continue;
        char got[64];
        if (read_marker(list[i].path, marker_name, got, sizeof(got)) && strcmp(got, id) == 0) {
            snprintf(out_root, out_sz, "%s", list[i].path);
            return true;
        }
        if (check_legacy_save &&
            read_marker(list[i].path, OFICINA_SAVE_MARKER_LEGACY, got, sizeof(got)) && strcmp(got, id) == 0) {
            snprintf(out_root, out_sz, "%s", list[i].path);
            return true;
        }
    }
    return false;
}

static void generate_hex_id(char *out, size_t len) {
    static const char hex[] = "0123456789abcdef";
    uint64_t seed = now_mono_ms() ^ ((uint64_t)getpid() << 20) ^ (uint64_t)now_epoch_sec();
    for (size_t i = 0; i < len; i++) {
        seed = seed * 6364136223846793005ULL + 1442695040888963407ULL;
        out[i] = hex[(seed >> 32) & 0xF];
    }
    out[len] = '\0';
}

int disks_bind_marker(const char *usb_root, const char *marker_name, char *out_id, size_t out_sz) {
    if (!usb_root || !is_usb_path(usb_root) || !marker_name || !out_id || out_sz < 33) return -1;
    char existing[64];
    if (read_marker(usb_root, marker_name, existing, sizeof(existing)) && strlen(existing) == 32) {
        snprintf(out_id, out_sz, "%s", existing);
        return 0;
    }
    /* Keep legacy save marker intact if present so existing backups remain recognized. */
    if (strcmp(marker_name, OFICINA_SAVE_MARKER) == 0 &&
        read_marker(usb_root, OFICINA_SAVE_MARKER_LEGACY, existing, sizeof(existing)) && strlen(existing) == 32) {
        snprintf(out_id, out_sz, "%s", existing);
        return 0;
    }
    char id[33];
    generate_hex_id(id, 32);
    char p[MAX_PATH_LEN];
    snprintf(p, sizeof(p), "%s/%s", usb_root, marker_name);
    char body[40];
    int bl = snprintf(body, sizeof(body), "%s\n", id);
    if (write_file_atomic(p, body, (size_t)bl) != 0) return -1;
    snprintf(out_id, out_sz, "%s", id);
    return 0;
}

bool disks_resolve_dl_dir(char *out_dir, size_t out_sz) {
    char root[64] = "";
    if (g_settings.dl_usb_id[0] &&
        disks_find_by_marker(OFICINA_DL_MARKER, g_settings.dl_usb_id, root, sizeof(root))) {
        const char *sub = g_settings.dl_subpath[0] ? g_settings.dl_subpath : "homebrew";
        snprintf(out_dir, out_sz, "%s/%s", root, sub);
        return true;
    }
    if (g_settings.default_dir[0]) {
        snprintf(out_dir, out_sz, "%s", g_settings.default_dir);
        return true;
    }
    snprintf(out_dir, out_sz, "/data/downloads");
    return true;
}
