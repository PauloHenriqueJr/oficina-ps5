#include "common.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <ps5/kernel.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/user.h>
#include <time.h>
#include <unistd.h>

/* Integrated PS4/PS5 save backup, daily snapshots, history, restore & ZIP export.
 * Uses OficinaSaves.id for new bindings and remains compatible with legacy
 * PS5SavesBackup.id, backup.conf, backup/saves/ps4|ps5, backup_daily/YYYY-MM-DD,
 * history/ and restore_undo/. */

#define SAVE_AUTHID         0x4800000000000010ULL
#define HOME_ROOT           "/user/home"
#define SAVES_TMP_DIR       "/data/save_files"
#define SAVES_TMP_IMG       "/data/save_files/_oficina_tmp_image"
#define SAVES_PFS_ROOT      "/mnt/pfs"
#define SAVES_MOUNT_PT      "/mnt/pfs/oficina_save_tmp"
#define PFSMGR_DEV          "/dev/pfsmgr"
#define LEGACY_CONF_PATH    "/data/homebrew/PS5SavesBackup/backup.conf"
#define SAVES_CONF_PATH     "/data/oficina/saves.conf"
#define SAVES_COPY_BUF      (1024 * 1024)
#define SPACE_MARGIN        (64ULL * 1024ULL * 1024ULL)
#define MAX_ACTIVE_TITLES   256
#define MAX_DAILY_KEEP      10
#define UNDO_KEEP           3

typedef struct app_info {
    uint32_t app_id;
    uint64_t unknown1;
    char     title_id[14];
    char     unknown2[0x3c];
} app_info_t;

int sceKernelGetAppInfo(pid_t pid, app_info_t *info);

typedef struct { uint8_t reserved; char *budgetid; } MountOpt;
typedef struct { uint8_t dummy; } UmountOpt;
int sceFsInitMountSaveDataOpt(MountOpt *opt);
int sceFsMountSaveData(MountOpt *opt, const char *path, const char *mount, uint8_t *key);
int sceFsInitUmountSaveDataOpt(UmountOpt *opt);
int sceFsUmountSaveData(UmountOpt *opt, const char *mount, int handle, int ignore);

typedef struct {
    uint64_t authid;
    uint8_t  caps[16];
    intptr_t jaildir;
} PrivState;

typedef struct {
    int64_t  size, mtime, mtime_ns, ctime, ctime_ns;
    uint64_t inode, device;
} ImgSig;

typedef struct PendingTitle {
    struct PendingTitle *next;
    char uid[32];
    char title[12];
    int  ps5;
} PendingTitle;

typedef struct {
    bool enabled;
    bool backup_ps5;
    bool backup_ps4;
    int  interval_sec;
    int  max_title_mb;
    int  daily_keep;
    int  history_days;
    char usb_id[40];
} SavesConfig;

static pthread_mutex_t g_sv_mtx = PTHREAD_MUTEX_INITIALIZER;
static SavesConfig     g_sv_cfg;
static volatile bool   g_sv_paused = false;
static volatile bool   g_sv_wake = false;
static volatile bool   g_sv_copying = false;
static char            g_sv_copy_root[64] = "";
static char            g_sv_usb_root[64] = "";
static char            g_sv_state[32] = "idle";
static char            g_sv_last_msg[192] = "Aguardando";
static int64_t         g_sv_last_ok = 0;
static int             g_sv_pending_count = 0;
static int             g_sv_mount_stuck = 0;
static PendingTitle   *g_pending = NULL;

/* Restore job */
static struct {
    bool queued, running, ok;
    int  ps5;
    char uid[32], title[12], save[200], source[160];
    char msg[256];
} g_restore;

static char  g_active_titles[MAX_ACTIVE_TITLES][10];
static int   g_active_count = 0;
static bool  g_active_unknown = false;

static bool is_title_valid(const char *t) {
    if (!t || strlen(t) != 9) return false;
    for (int i = 0; i < 9; i++) {
        if (i < 4 ? !isalpha((unsigned char)t[i]) : !isdigit((unsigned char)t[i])) return false;
    }
    return true;
}

static bool is_hex_uid(const char *s) {
    if (!s || !s[0] || strlen(s) > 16) return false;
    for (const char *p = s; *p; p++) if (!isxdigit((unsigned char)*p)) return false;
    return true;
}

static bool is_save_name_ok(const char *s) {
    size_t l = s ? strlen(s) : 0;
    return l > 0 && l < 180 && !strchr(s, '/') && s[0] != '.';
}

static bool is_date_dir(const char *s) {
    if (!s || strlen(s) != 10) return false;
    return isdigit((unsigned char)s[0]) && isdigit((unsigned char)s[1]) &&
           isdigit((unsigned char)s[2]) && isdigit((unsigned char)s[3]) && s[4] == '-' &&
           isdigit((unsigned char)s[5]) && isdigit((unsigned char)s[6]) && s[7] == '-' &&
           isdigit((unsigned char)s[8]) && isdigit((unsigned char)s[9]);
}

static void priv_elevate(PrivState *old) {
    pid_t me = getpid();
    uint8_t caps[16];
    old->authid = kernel_get_ucred_authid(me);
    memset(old->caps, 0, sizeof(old->caps));
    kernel_get_ucred_caps(me, old->caps);
    old->jaildir = kernel_get_proc_jaildir(me);
    kernel_set_ucred_authid(me, SAVE_AUTHID);
    memset(caps, 0xFF, sizeof(caps));
    kernel_set_ucred_caps(me, caps);
    kernel_set_proc_rootdir(me, kernel_get_root_vnode());
    kernel_set_proc_jaildir(me, 0);
}

static void priv_restore(const PrivState *old) {
    pid_t me = getpid();
    kernel_set_ucred_authid(me, old->authid);
    kernel_set_ucred_caps(me, old->caps);
    kernel_set_proc_jaildir(me, old->jaildir);
}

static int decrypt_key(const uint8_t *sealed, uint8_t key[0x20]) {
    uint8_t *data = (uint8_t *)calloc(1, 0x100);
    if (!data) return -1;
    memcpy(data, sealed, 0x60);
    int fd = open(PFSMGR_DEV, O_RDWR);
    if (fd < 0) { free(data); return -1; }
    int rc = ioctl(fd, 0xc0845302, data);
    close(fd);
    if (rc >= 0) memcpy(key, data + 0x60, 0x20);
    free(data);
    return rc < 0 ? -1 : 0;
}

static int unmount_save_pt(void) {
    UmountOpt uopt;
    for (int i = 0; i < 5; i++) {
        memset(&uopt, 0, sizeof(uopt));
        sceFsInitUmountSaveDataOpt(&uopt);
        if (sceFsUmountSaveData(&uopt, SAVES_MOUNT_PT, 0, 0) >= 0) { sync(); return 0; }
        sleep(1);
    }
    return -1;
}

static void cleanup_stale_mount(void) {
    UmountOpt uopt;
    memset(&uopt, 0, sizeof(uopt));
    sceFsInitUmountSaveDataOpt(&uopt);
    sceFsUmountSaveData(&uopt, SAVES_MOUNT_PT, 0, 0);
    if (rmdir(SAVES_MOUNT_PT) && errno != ENOENT) g_sv_mount_stuck = 1;
    else g_sv_mount_stuck = 0;
    unlink(SAVES_TMP_IMG);
}

static void activity_add(const char *t) {
    if (!t || !t[0] || strncmp(t, "NPXS", 4) == 0 || !is_title_valid(t)) return;
    for (int i = 0; i < g_active_count; i++) if (strcmp(g_active_titles[i], t) == 0) return;
    if (g_active_count < MAX_ACTIVE_TITLES) {
        memcpy(g_active_titles[g_active_count++], t, 10);
    }
}

static void refresh_active_titles(void) {
    g_active_count = 0;
    g_active_unknown = false;
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0 };
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) != 0 || sz == 0) { g_active_unknown = true; return; }
    sz += 64 * sizeof(struct kinfo_proc);
    unsigned char *buf = (unsigned char *)malloc(sz);
    if (!buf) { g_active_unknown = true; return; }
    if (sysctl(mib, 4, buf, &sz, NULL, 0) != 0) { free(buf); g_active_unknown = true; return; }
    size_t pos = 0, pid_end = offsetof(struct kinfo_proc, ki_pid) + sizeof(pid_t);
    while (pos + sizeof(int) <= sz) {
        int el = 0; memcpy(&el, buf + pos, sizeof(el));
        if (el <= 0 || (size_t)el < pid_end || pos + (size_t)el > sz) break;
        pid_t pid = 0; memcpy(&pid, buf + pos + offsetof(struct kinfo_proc, ki_pid), sizeof(pid));
        pos += (size_t)el;
        if (pid == getpid()) continue;
        app_info_t ai; memset(&ai, 0, sizeof(ai));
        if (sceKernelGetAppInfo(pid, &ai) == 0 && ai.title_id[0]) {
            char tid[15]; memcpy(tid, ai.title_id, 14); tid[14] = '\0';
            activity_add(tid);
        }
    }
    free(buf);
    struct statfs *mnts = NULL;
    int mc = getmntinfo(&mnts, MNT_NOWAIT);
    if (mc > 0 && mnts) {
        for (int i = 0; i < mc; i++) {
            const char *p = strstr(mnts[i].f_mntonname, "/mnt/sandbox/");
            if (!p) continue;
            p += strlen("/mnt/sandbox/");
            if (strncmp(p, "pfsmnt/", 7) == 0) p += 7;
            if (strlen(p) >= 9) {
                char t[10]; memcpy(t, p, 9); t[9] = '\0';
                if (is_title_valid(t) && (!p[9] || p[9] == '_' || p[9] == '-' || p[9] == '/')) {
                    /* ignore auxiliary nullfs global exports */
                    if (strcmp(mnts[i].f_fstypename, "nullfs") == 0 &&
                        (strstr(p, "/data") || strstr(p, "/mnt/usb") || strstr(p, "/preinst/"))) continue;
                    activity_add(t);
                }
            }
        }
    }
}

static bool is_title_active(const char *t) {
    if (g_active_unknown) return true;
    for (int i = 0; i < g_active_count; i++) if (strcmp(g_active_titles[i], t) == 0) return true;
    return false;
}

static void resolve_game_name(const char *title, const char *backup_tdir, char *out, size_t out_sz);

static void pending_defer(const char *uid, const char *title, int ps5) {
    for (PendingTitle *p = g_pending; p; p = p->next) {
        if (p->ps5 == ps5 && strcmp(p->uid, uid) == 0 && strcmp(p->title, title) == 0) return;
    }
    PendingTitle *p = (PendingTitle *)calloc(1, sizeof(*p));
    if (!p) return;
    snprintf(p->uid, sizeof(p->uid), "%s", uid);
    snprintf(p->title, sizeof(p->title), "%s", title);
    p->ps5 = ps5;
    p->next = g_pending;
    g_pending = p;
    g_sv_pending_count++;
    char gname[160] = "";
    resolve_game_name(title, NULL, gname, sizeof(gname));
    const char *label = gname[0] ? gname : title;
    char body[256];
    snprintf(body, sizeof(body), "%s (%s)", label,
             tr_lang("salva ao fechar", "saves on close", "guarda al cerrar", "sauve à la fermeture",
                     "sichert beim Schließen", "salva alla chiusura", "終了時に保存", "关闭后保存"));
    ps5_notify(tr_lang("Oficina • Save protegido", "Oficina • Save protected", "Oficina • Partida protegida",
                       "Oficina • Sauvegarde protégée", "Oficina • Spielstand geschützt",
                       "Oficina • Salvataggio protetto", "Oficina • セーブ保護中", "Oficina • 存档已保护"),
               body, true);
    log_msg("saves", "protected %s (%s, game active)", label, title);
}

static void pending_remove(const char *uid, const char *title, int ps5) {
    PendingTitle **pp = &g_pending;
    while (*pp) {
        PendingTitle *p = *pp;
        if (p->ps5 == ps5 && strcmp(p->uid, uid) == 0 && strcmp(p->title, title) == 0) {
            *pp = p->next; free(p);
            if (g_sv_pending_count > 0) g_sv_pending_count--;
            return;
        }
        pp = &p->next;
    }
}

static bool try_read_param_json(const char *path, char *out, size_t out_sz) {
    size_t len = 0;
    char *raw = read_file_alloc(path, &len);
    if (!raw) return false;
    bool ok = (json_get_string(raw, "titleName", out, out_sz) == 0 && out[0]);
    free(raw);
    return ok;
}

static bool try_read_param_sfo(const char *path, char *out, size_t out_sz) {
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    unsigned char *buf = (unsigned char *)malloc(65536);
    if (!buf) { close(fd); return false; }
    ssize_t n = read(fd, buf, 65536);
    close(fd);
    bool ok = false;
    if (n >= 20 && buf[0] == 0x00 && buf[1] == 'P' && buf[2] == 'S' && buf[3] == 'F') {
        uint32_t koff = (uint32_t)buf[8] | ((uint32_t)buf[9] << 8) | ((uint32_t)buf[10] << 16) | ((uint32_t)buf[11] << 24);
        uint32_t voff = (uint32_t)buf[12] | ((uint32_t)buf[13] << 8) | ((uint32_t)buf[14] << 16) | ((uint32_t)buf[15] << 24);
        uint32_t cnt  = (uint32_t)buf[16] | ((uint32_t)buf[17] << 8) | ((uint32_t)buf[18] << 16) | ((uint32_t)buf[19] << 24);
        for (uint32_t i = 0; i < cnt && 20 + (i + 1) * 16 <= (uint32_t)n; i++) {
            const unsigned char *e = buf + 20 + i * 16;
            uint16_t k = (uint16_t)(e[0] | (e[1] << 8));
            uint32_t dlen = (uint32_t)e[4] | ((uint32_t)e[5] << 8) | ((uint32_t)e[6] << 16) | ((uint32_t)e[7] << 24);
            uint32_t doff = (uint32_t)e[12] | ((uint32_t)e[13] << 8) | ((uint32_t)e[14] << 16) | ((uint32_t)e[15] << 24);
            if ((size_t)koff + k + 6 <= (size_t)n && strcmp((const char *)(buf + koff + k), "TITLE") == 0 &&
                (size_t)voff + doff < (size_t)n) {
                size_t avail = (size_t)n - voff - doff;
                size_t take = dlen < avail ? dlen : avail;
                if (take >= out_sz) take = out_sz - 1;
                memcpy(out, buf + voff + doff, take);
                out[take] = '\0';
                ok = (out[0] != '\0');
                break;
            }
        }
    }
    free(buf);
    return ok;
}

static void resolve_game_name(const char *title, const char *backup_tdir, char *out, size_t out_sz) {
    out[0] = '\0';
    static const char *const roots[] = {
        "/user/appmeta/%s/param.json",
        "/system_data/priv/appmeta/%s/param.json",
        "/user/app/%s/sce_sys/param.json",
        "/mnt/ext0/user/app/%s/sce_sys/param.json",
        "/mnt/ext1/user/app/%s/sce_sys/param.json"
    };
    static const char *const sfo_roots[] = {
        "/user/appmeta/%s/param.sfo",
        "/system_data/priv/appmeta/%s/param.sfo",
        "/user/app/%s/sce_sys/param.sfo"
    };
    char p[MAX_PATH_LEN];
    for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); i++) {
        snprintf(p, sizeof(p), roots[i], title);
        if (try_read_param_json(p, out, out_sz)) {
            if (backup_tdir && backup_tdir[0]) {
                snprintf(p, sizeof(p), "%s/.game_name", backup_tdir);
                write_file_atomic(p, out, strlen(out));
            }
            return;
        }
    }
    for (size_t i = 0; i < sizeof(sfo_roots) / sizeof(sfo_roots[0]); i++) {
        snprintf(p, sizeof(p), sfo_roots[i], title);
        if (try_read_param_sfo(p, out, out_sz)) {
            if (backup_tdir && backup_tdir[0]) {
                snprintf(p, sizeof(p), "%s/.game_name", backup_tdir);
                write_file_atomic(p, out, strlen(out));
            }
            return;
        }
    }
    /* Fallback to cached name saved in backup dir (keeps real name even after uninstalling game) */
    if (backup_tdir && backup_tdir[0]) {
        snprintf(p, sizeof(p), "%s/.game_name", backup_tdir);
        size_t len = 0;
        char *cached = read_file_alloc(p, &len);
        if (cached) {
            cached[strcspn(cached, "\r\n")] = '\0';
            if (cached[0]) snprintf(out, out_sz, "%s", cached);
            free(cached);
        }
    }
}

static int64_t save_dir_mtime(const char *sdir, const struct stat *dst_st) {
    int64_t latest = dst_st ? (int64_t)dst_st->st_mtime : 0;
    char sp[MAX_PATH_LEN];
    snprintf(sp, sizeof(sp), "%s/.image_stamp", sdir);
    struct stat st;
    if (stat(sp, &st) == 0 && (int64_t)st.st_mtime > latest) latest = (int64_t)st.st_mtime;
    DIR *d = opendir(sdir);
    if (d) {
        struct dirent *e;
        int checked = 0;
        while ((e = readdir(d)) != NULL && checked < 32) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            snprintf(sp, sizeof(sp), "%s/%s", sdir, e->d_name);
            if (stat(sp, &st) == 0 && (int64_t)st.st_mtime > latest) latest = (int64_t)st.st_mtime;
            checked++;
        }
        closedir(d);
    }
    return latest;
}

static void saves_cfg_save_locked(void) {
    char buf[512];
    int n = snprintf(buf, sizeof(buf),
        "enabled=%s\nbackup_ps5_saves=%s\nbackup_ps4_saves=%s\n"
        "backup_interval_seconds=%d\nmax_title_size_mb=%d\n"
        "daily_snapshots_to_keep=%d\nhistory_days_to_keep=%d\nusb_id=%s\n",
        g_sv_cfg.enabled ? "true" : "false",
        g_sv_cfg.backup_ps5 ? "true" : "false",
        g_sv_cfg.backup_ps4 ? "true" : "false",
        g_sv_cfg.interval_sec, g_sv_cfg.max_title_mb,
        g_sv_cfg.daily_keep, g_sv_cfg.history_days, g_sv_cfg.usb_id);
    if (n > 0) write_file_atomic(SAVES_CONF_PATH, buf, (size_t)n);
}

static void parse_conf_text(const char *raw) {
    const char *p = raw;
    while (*p) {
        char line[256]; size_t i = 0;
        while (*p && *p != '\n' && i + 1 < sizeof(line)) line[i++] = *p++;
        line[i] = '\0';
        if (*p == '\n') p++;
        while (i > 0 && (line[i - 1] == '\r' || line[i - 1] == ' ')) line[--i] = '\0';
        if (!line[0] || line[0] == '#') continue;
        char *eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char *k = line, *v = eq + 1;
        if (strcmp(k, "enabled") == 0) g_sv_cfg.enabled = (strcmp(v, "true") == 0);
        else if (strcmp(k, "backup_ps5_saves") == 0) g_sv_cfg.backup_ps5 = (strcmp(v, "true") == 0);
        else if (strcmp(k, "backup_ps4_saves") == 0) g_sv_cfg.backup_ps4 = (strcmp(v, "true") == 0);
        else if (strcmp(k, "backup_interval_seconds") == 0) { int x = atoi(v); if (x >= 30 && x <= 3600) g_sv_cfg.interval_sec = x; }
        else if (strcmp(k, "max_title_size_mb") == 0) { int x = atoi(v); if (x >= 64 && x <= 65536) g_sv_cfg.max_title_mb = x; }
        else if (strcmp(k, "daily_snapshots_to_keep") == 0) { int x = atoi(v); if (x >= 0 && x <= MAX_DAILY_KEEP) g_sv_cfg.daily_keep = x; }
        else if (strcmp(k, "history_days_to_keep") == 0) { int x = atoi(v); if (x >= 0 && x <= 30) g_sv_cfg.history_days = x; }
        else if (strcmp(k, "usb_id") == 0) snprintf(g_sv_cfg.usb_id, sizeof(g_sv_cfg.usb_id), "%s", v);
    }
}

int saves_init(void) {
    memset(&g_sv_cfg, 0, sizeof(g_sv_cfg));
    g_sv_cfg.enabled = true;
    g_sv_cfg.backup_ps5 = true;
    g_sv_cfg.backup_ps4 = true;
    g_sv_cfg.interval_sec = 60;
    g_sv_cfg.max_title_mb = 4096;
    g_sv_cfg.daily_keep = 3;
    g_sv_cfg.history_days = 3;

    size_t len = 0;
    char *raw = read_file_alloc(SAVES_CONF_PATH, &len);
    if (raw) {
        parse_conf_text(raw);
        free(raw);
    } else {
        /* Automatic one-time migration from existing backup.conf if present */
        char *leg = read_file_alloc(LEGACY_CONF_PATH, &len);
        if (leg) {
            parse_conf_text(leg);
            free(leg);
            log_msg("saves", "imported existing save backup config (usb_id=%.8s...)", g_sv_cfg.usb_id);
        }
        saves_cfg_save_locked();
    }
    if (g_sv_cfg.usb_id[0]) {
        disks_find_by_marker(OFICINA_SAVE_MARKER, g_sv_cfg.usb_id, g_sv_usb_root, sizeof(g_sv_usb_root));
    }
    log_msg("saves", "initialized (ps5=%d ps4=%d daily=%d usb=%s)",
            g_sv_cfg.backup_ps5 ? 1 : 0, g_sv_cfg.backup_ps4 ? 1 : 0, g_sv_cfg.daily_keep,
            g_sv_usb_root[0] ? g_sv_usb_root : "not-connected");
    return 0;
}

void saves_stop(void) { g_sv_wake = true; }
void saves_wake(void) { g_sv_wake = true; }
void saves_set_paused(bool paused) { g_sv_paused = paused; log_msg("saves", paused ? "paused by user" : "resumed by user"); }
bool saves_is_paused(void) { return g_sv_paused; }
bool saves_is_copying_on(const char *usb_root) {
    return g_sv_copying && usb_root && usb_root[0] && strcmp(g_sv_copy_root, usb_root) == 0;
}

static bool remove_tree_r(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return errno == ENOENT;
    if (S_ISDIR(st.st_mode)) {
        DIR *d = opendir(path);
        if (!d) return false;
        struct dirent *e;
        bool ok = true;
        while ((e = readdir(d)) != NULL) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char sub[MAX_PATH_LEN];
            snprintf(sub, sizeof(sub), "%s/%s", path, e->d_name);
            ok &= remove_tree_r(sub);
        }
        closedir(d);
        return rmdir(path) == 0 && ok;
    }
    return unlink(path) == 0;
}

static int copy_file_buf(const char *src, const char *dst, char *buf) {
    int in = open(src, O_RDONLY);
    if (in < 0) return -1;
    int out = open(dst, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (out < 0) { close(in); return -1; }
    ssize_t n;
    while ((n = read(in, buf, SAVES_COPY_BUF)) > 0) {
        ssize_t w = 0;
        while (w < n) {
            ssize_t k = write(out, buf + w, (size_t)(n - w));
            if (k <= 0) { close(in); close(out); return -1; }
            w += k;
        }
    }
    fsync(out);
    close(in);
    close(out);
    return n == 0 ? 0 : -1;
}

static int copy_tree_r(const char *src, const char *dst, char *buf, uint64_t *bytes_out) {
    ensure_dir_recursive(dst);
    DIR *d = opendir(src);
    if (!d) return -1;
    struct dirent *e;
    int rc = 0;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (!strcmp(e->d_name, ".image_stamp") || !strcmp(e->d_name, ".ps5save-index")) continue;
        char sp[MAX_PATH_LEN], dp[MAX_PATH_LEN];
        snprintf(sp, sizeof(sp), "%s/%s", src, e->d_name);
        snprintf(dp, sizeof(dp), "%s/%s", dst, e->d_name);
        struct stat st;
        if (lstat(sp, &st) != 0) { rc = -1; continue; }
        if (S_ISDIR(st.st_mode)) {
            if (copy_tree_r(sp, dp, buf, bytes_out) != 0) rc = -1;
        } else if (S_ISREG(st.st_mode)) {
            if (copy_file_buf(sp, dp, buf) != 0) rc = -1;
            else if (bytes_out) *bytes_out += (uint64_t)st.st_size;
        }
    }
    closedir(d);
    return rc;
}

static ImgSig make_img_sig(const struct stat *st) {
    ImgSig sig;
    memset(&sig, 0, sizeof(sig));
    sig.size     = (int64_t)st->st_size;
    sig.mtime    = (int64_t)st->st_mtimespec.tv_sec;
    sig.mtime_ns = (int64_t)st->st_mtimespec.tv_nsec;
    sig.ctime    = (int64_t)st->st_ctimespec.tv_sec;
    sig.ctime_ns = (int64_t)st->st_ctimespec.tv_nsec;
    sig.inode    = (uint64_t)st->st_ino;
    sig.device   = (uint64_t)st->st_dev;
    return sig;
}

static bool stamp_matches(const char *dst_dir, const struct stat *ist) {
    char p[MAX_PATH_LEN];
    snprintf(p, sizeof(p), "%s/.image_stamp", dst_dir);
    int fd = open(p, O_RDONLY);
    if (fd < 0) return false;
    char magic[8]; ImgSig stored, current = make_img_sig(ist);
    bool ok = (read(fd, magic, 8) == 8 && memcmp(magic, "PS5IMG2\n", 8) == 0 &&
               read(fd, &stored, sizeof(stored)) == (ssize_t)sizeof(stored) &&
               memcmp(&stored, &current, sizeof(stored)) == 0);
    close(fd);
    return ok;
}

static void stamp_save(const char *dst_dir, const struct stat *ist) {
    char p[MAX_PATH_LEN], buf[8 + sizeof(ImgSig)];
    snprintf(p, sizeof(p), "%s/.image_stamp", dst_dir);
    ImgSig sig = make_img_sig(ist);
    memcpy(buf, "PS5IMG2\n", 8);
    memcpy(buf + 8, &sig, sizeof(sig));
    write_file_atomic(p, buf, sizeof(buf));
}

static int backup_one_image(const char *usb_root, const char *uid, const char *title,
                            const char *tdir, const char *name, int ps5, char *buf,
                            int *copied_out, int *unchanged_out, int *failed_out) {
    const char *save = (strncmp(name, "sdimg_", 6) == 0) ? name + 6 : name;
    char image[MAX_PATH_LEN], dst[MAX_PATH_LEN], work[MAX_PATH_LEN];
    snprintf(image, sizeof(image), "%s/%s", tdir, name);
    snprintf(dst, sizeof(dst), "%s/backup/saves/%s/%s/%s/%s", usb_root, ps5 ? "ps5" : "ps4", uid, title, save);
    snprintf(work, sizeof(work), "%s.part", dst);

    struct stat ist;
    if (stat(image, &ist) != 0 || !S_ISREG(ist.st_mode)) return 0;
    if (stamp_matches(dst, &ist)) { (*unchanged_out)++; return 0; }
    if (ist.st_size < 0x860) { (*failed_out)++; return -1; }

    refresh_active_titles();
    if (is_title_active(title)) { pending_defer(uid, title, ps5); return 2; }

    uint8_t sealed[0x60], key[0x20];
    int ret = -1;
    if (ps5) {
        int fd = open(image, O_RDONLY);
        if (fd >= 0) { lseek(fd, 0x800, SEEK_SET); ret = (int)read(fd, sealed, sizeof(sealed)); close(fd); }
    } else {
        char bin[MAX_PATH_LEN]; snprintf(bin, sizeof(bin), "%s/%s.bin", tdir, save);
        int fd = open(bin, O_RDONLY);
        if (fd >= 0) { ret = (int)read(fd, sealed, sizeof(sealed)); close(fd); }
    }
    if (ret != (int)sizeof(sealed)) { (*failed_out)++; return -1; }

    ensure_dir_recursive(SAVES_TMP_DIR);
    unlink(SAVES_TMP_IMG);
    if (copy_file_buf(image, SAVES_TMP_IMG, buf) != 0) { unlink(SAVES_TMP_IMG); (*failed_out)++; return -1; }
    if (decrypt_key(sealed, key) != 0) { unlink(SAVES_TMP_IMG); (*failed_out)++; return -1; }

    mkdir(SAVES_PFS_ROOT, 0777);
    mkdir(SAVES_MOUNT_PT, 0777);
    MountOpt mopt; memset(&mopt, 0, sizeof(mopt));
    sceFsInitMountSaveDataOpt(&mopt);
    mopt.budgetid = "system";
    if (sceFsMountSaveData(&mopt, SAVES_TMP_IMG, SAVES_MOUNT_PT, key) < 0) {
        rmdir(SAVES_MOUNT_PT); unlink(SAVES_TMP_IMG); (*failed_out)++; return -1;
    }

    remove_tree_r(work);
    uint64_t bytes = 0;
    int crc = copy_tree_r(SAVES_MOUNT_PT, work, buf, &bytes);
    if (unmount_save_pt() != 0) {
        g_sv_mount_stuck = 1;
        unlink(SAVES_TMP_IMG);
        (*failed_out)++;
        return -1;
    }
    rmdir(SAVES_MOUNT_PT);
    unlink(SAVES_TMP_IMG);

    if (crc != 0) { remove_tree_r(work); (*failed_out)++; return -1; }

    /* Move previous version into history if enabled */
    struct stat dst_st;
    if (stat(dst, &dst_st) == 0 && S_ISDIR(dst_st.st_mode)) {
        if (g_sv_cfg.history_days > 0) {
            time_t now = time(NULL); struct tm lt; localtime_r(&now, &lt);
            char ver[32], hdir[MAX_PATH_LEN], hdst[MAX_PATH_LEN];
            strftime(ver, sizeof(ver), "%Y-%m-%d_%H%M%S", &lt);
            snprintf(hdir, sizeof(hdir), "%s/backup/history/%s/%s/%s/%s", usb_root, ps5 ? "ps5" : "ps4", uid, title, save);
            ensure_dir_recursive(hdir);
            snprintf(hdst, sizeof(hdst), "%s/%s", hdir, ver);
            if (rename(dst, hdst) != 0) remove_tree_r(dst);
        } else {
            remove_tree_r(dst);
        }
    }
    if (rename(work, dst) != 0) { remove_tree_r(work); (*failed_out)++; return -1; }
    stamp_save(dst, &ist);
    pending_remove(uid, title, ps5);
    (*copied_out)++;
    log_msg("saves", "backed up %s/%s/%s (%llu bytes)", ps5 ? "ps5" : "ps4", title, save, (unsigned long long)bytes);
    return 0;
}

static void maybe_daily_snapshot(const char *usb_root, char *buf) {
    if (g_sv_cfg.daily_keep <= 0) return;
    time_t now = time(NULL); struct tm lt; localtime_r(&now, &lt);
    char today[16]; strftime(today, sizeof(today), "%Y-%m-%d", &lt);
    char daily_root[MAX_PATH_LEN], today_dir[MAX_PATH_LEN], src[MAX_PATH_LEN];
    snprintf(daily_root, sizeof(daily_root), "%s/backup_daily", usb_root);
    snprintf(today_dir, sizeof(today_dir), "%s/%s", daily_root, today);
    snprintf(src, sizeof(src), "%s/backup/saves", usb_root);
    struct stat st;
    if (stat(today_dir, &st) == 0 || stat(src, &st) != 0) return;
    char dst_saves[MAX_PATH_LEN];
    snprintf(dst_saves, sizeof(dst_saves), "%s/saves", today_dir);
    uint64_t bytes = 0;
    if (copy_tree_r(src, dst_saves, buf, &bytes) == 0) {
        log_msg("saves", "daily snapshot saved: %s (%llu bytes)", today, (unsigned long long)bytes);
    }
    /* Prune old daily dirs */
    DIR *d = opendir(daily_root);
    if (!d) return;
    char names[64][16]; int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && n < 64) {
        if (is_date_dir(e->d_name)) snprintf(names[n++], 16, "%s", e->d_name);
    }
    closedir(d);
    for (int i = 0; i < n; i++)
        for (int j = i + 1; j < n; j++)
            if (strcmp(names[i], names[j]) < 0) { char t[16]; strcpy(t, names[i]); strcpy(names[i], names[j]); strcpy(names[j], t); }
    for (int i = g_sv_cfg.daily_keep; i < n; i++) {
        char oldp[MAX_PATH_LEN]; snprintf(oldp, sizeof(oldp), "%s/%s", daily_root, names[i]);
        remove_tree_r(oldp);
        log_msg("saves", "pruned old daily snapshot: %s", names[i]);
    }
}

static void run_backup_pass(void) {
    if (!g_sv_cfg.enabled || g_sv_paused || g_sv_mount_stuck) return;
    if (!g_sv_cfg.usb_id[0]) {
        pthread_mutex_lock(&g_sv_mtx);
        strcpy(g_sv_state, "no_usb");
        strcpy(g_sv_last_msg, "Escolha o USB de backup na aba Saves");
        pthread_mutex_unlock(&g_sv_mtx);
        return;
    }
    char usb_root[64] = "";
    if (!disks_find_by_marker(OFICINA_SAVE_MARKER, g_sv_cfg.usb_id, usb_root, sizeof(usb_root))) {
        pthread_mutex_lock(&g_sv_mtx);
        g_sv_usb_root[0] = '\0';
        strcpy(g_sv_state, "usb_offline");
        strcpy(g_sv_last_msg, "USB de backup desconectado");
        pthread_mutex_unlock(&g_sv_mtx);
        return;
    }
    char *buf = (char *)malloc(SAVES_COPY_BUF);
    if (!buf) return;

    pthread_mutex_lock(&g_sv_mtx);
    snprintf(g_sv_usb_root, sizeof(g_sv_usb_root), "%s", usb_root);
    snprintf(g_sv_copy_root, sizeof(g_sv_copy_root), "%s", usb_root);
    g_sv_copying = true;
    strcpy(g_sv_state, "running");
    pthread_mutex_unlock(&g_sv_mtx);

    PrivState old; priv_elevate(&old);
    cleanup_stale_mount();

    int copied = 0, unchanged = 0, failed = 0;
    int updated_games = 0;
    char updated_ids[32][16];
    char first_game_name[160] = "";
    DIR *users = opendir(HOME_ROOT);
    if (users && !g_sv_mount_stuck) {
        struct dirent *ud;
        while ((ud = readdir(users)) != NULL && g_running && !g_sv_paused) {
            if (!is_hex_uid(ud->d_name)) continue;
            for (int ps5 = 1; ps5 >= 0; ps5--) {
                if ((ps5 && !g_sv_cfg.backup_ps5) || (!ps5 && !g_sv_cfg.backup_ps4)) continue;
                char root[MAX_PATH_LEN];
                snprintf(root, sizeof(root), "%s/%s/%s", HOME_ROOT, ud->d_name, ps5 ? "savedata_prospero" : "savedata");
                DIR *td = opendir(root);
                if (!td) continue;
                struct dirent *te;
                while ((te = readdir(td)) != NULL && g_running && !g_sv_paused && !g_sv_mount_stuck) {
                    if (!is_title_valid(te->d_name)) continue;
                    char tdir[MAX_PATH_LEN]; snprintf(tdir, sizeof(tdir), "%s/%s", root, te->d_name);
                    DIR *sd = opendir(tdir);
                    if (!sd) continue;
                    int title_copied_before = copied;
                    struct dirent *se;
                    while ((se = readdir(sd)) != NULL && g_running && !g_sv_paused && !g_sv_mount_stuck) {
                        if (se->d_name[0] == '.') continue;
                        if (!ps5 && strncmp(se->d_name, "sdimg_", 6) != 0) continue;
                        if (ps5 && ends_with_ci(se->d_name, ".bin")) continue;
                        backup_one_image(usb_root, ud->d_name, te->d_name, tdir, se->d_name,
                                         ps5, buf, &copied, &unchanged, &failed);
                    }
                    closedir(sd);
                    if (copied > title_copied_before) {
                        bool seen = false;
                        int chk = (updated_games < 32) ? updated_games : 32;
                        for (int k = 0; k < chk; k++) {
                            if (strcmp(updated_ids[k], te->d_name) == 0) { seen = true; break; }
                        }
                        if (!seen) {
                            if (updated_games < 32) snprintf(updated_ids[updated_games], sizeof(updated_ids[0]), "%s", te->d_name);
                            if (updated_games == 0) {
                                char bdir[MAX_PATH_LEN];
                                snprintf(bdir, sizeof(bdir), "%s/backup/saves/%s/%s/%s",
                                         usb_root, ps5 ? "ps5" : "ps4", ud->d_name, te->d_name);
                                char gname[160] = "";
                                resolve_game_name(te->d_name, bdir, gname, sizeof(gname));
                                snprintf(first_game_name, sizeof(first_game_name), "%s", gname[0] ? gname : te->d_name);
                            }
                            updated_games++;
                        }
                    }
                }
                closedir(td);
            }
        }
        closedir(users);
    }
    if (copied > 0) maybe_daily_snapshot(usb_root, buf);
    priv_restore(&old);
    free(buf);

    pthread_mutex_lock(&g_sv_mtx);
    g_sv_copying = false;
    g_sv_copy_root[0] = '\0';
    strcpy(g_sv_state, g_sv_paused ? "paused" : "idle");
    if (copied > 0 || failed > 0) {
        g_sv_last_ok = now_epoch_sec();
        snprintf(g_sv_last_msg, sizeof(g_sv_last_msg), "%s: %d | %s: %d | %s: %d",
                 tr_lang("Salvos", "Saved", "Guardados", "Sauvés", "Gesichert", "Salvati", "保存", "已保存"), copied,
                 tr_lang("Iguais", "Unchanged", "Iguales", "Inchangés", "Unverändert", "Invariati", "変更なし", "未变化"), unchanged,
                 tr_lang("Falhas", "Failed", "Fallos", "Échecs", "Fehler", "Errori", "失敗", "失败"), failed);
        if (copied > 0) {
            if (updated_games <= 1) {
                ps5_notify(tr_lang("Oficina • Save atualizado", "Oficina • Save updated", "Oficina • Partida actualizada",
                                   "Oficina • Sauvegarde mise à jour", "Oficina • Spielstand aktualisiert",
                                   "Oficina • Salvataggio aggiornato", "Oficina • セーブ更新", "Oficina • 存档已更新"),
                           first_game_name[0] ? first_game_name : g_sv_last_msg, false);
            } else {
                int extra = updated_games - 1;
                char nbody[256];
                snprintf(nbody, sizeof(nbody), "%s +%d %s", first_game_name, extra,
                         tr_lang(extra == 1 ? "jogo" : "jogos",
                                 extra == 1 ? "game" : "games",
                                 extra == 1 ? "juego" : "juegos",
                                 extra == 1 ? "jeu" : "jeux",
                                 extra == 1 ? "Spiel" : "Spiele",
                                 extra == 1 ? "gioco" : "giochi",
                                 "本", "个游戏"));
                ps5_notify(tr_lang("Oficina • Saves atualizados", "Oficina • Saves updated", "Oficina • Partidas actualizadas",
                                   "Oficina • Sauvegardes mises à jour", "Oficina • Spielstände aktualisiert",
                                   "Oficina • Salvataggi aggiornati", "Oficina • セーブ更新", "Oficina • 存档已更新"),
                           nbody, false);
            }
        }
    } else if (g_sv_last_ok == 0) {
        g_sv_last_ok = now_epoch_sec();
        snprintf(g_sv_last_msg, sizeof(g_sv_last_msg), "Tudo em dia (%d saves verificados)", unchanged);
    }
    pthread_mutex_unlock(&g_sv_mtx);
}

static void run_restore_job(void) {
    char usb_root[64] = "";
    if (!g_sv_cfg.usb_id[0] || !disks_find_by_marker(OFICINA_SAVE_MARKER, g_sv_cfg.usb_id, usb_root, sizeof(usb_root))) {
        pthread_mutex_lock(&g_sv_mtx);
        g_restore.queued = g_restore.running = g_restore.ok = false;
        strcpy(g_restore.msg, "USB de backup nao conectado.");
        pthread_mutex_unlock(&g_sv_mtx);
        return;
    }

    int ps5; char uid[32], title[12], save[200], src[160];
    pthread_mutex_lock(&g_sv_mtx);
    g_restore.queued = false; g_restore.running = true; g_restore.ok = false;
    ps5 = g_restore.ps5;
    strcpy(uid, g_restore.uid); strcpy(title, g_restore.title);
    strcpy(save, g_restore.save); strcpy(src, g_restore.source);
    pthread_mutex_unlock(&g_sv_mtx);

    char bdir[MAX_PATH_LEN], image[MAX_PATH_LEN], bin[MAX_PATH_LEN] = "";
    if (!src[0]) snprintf(bdir, sizeof(bdir), "%s/backup/saves/%s/%s/%s/%s", usb_root, ps5 ? "ps5" : "ps4", uid, title, save);
    else if (strncmp(src, "daily/", 6) == 0) snprintf(bdir, sizeof(bdir), "%s/backup_daily/%s/saves/%s/%s/%s/%s", usb_root, src + 6, ps5 ? "ps5" : "ps4", uid, title, save);
    else snprintf(bdir, sizeof(bdir), "%s/backup/history/%s/%s/%s/%s/%s", usb_root, ps5 ? "ps5" : "ps4", uid, title, save, src + 8);

    if (ps5) snprintf(image, sizeof(image), "%s/%s/savedata_prospero/%s/%s", HOME_ROOT, uid, title, save);
    else {
        snprintf(image, sizeof(image), "%s/%s/savedata/%s/sdimg_%s", HOME_ROOT, uid, title, save);
        snprintf(bin, sizeof(bin), "%s/%s/savedata/%s/%s.bin", HOME_ROOT, uid, title, save);
    }

    char *buf = (char *)malloc(SAVES_COPY_BUF);
    char msg[256] = "Falha na restauracao.";
    bool ok = false;
    PrivState old; priv_elevate(&old);
    refresh_active_titles();
    if (!buf) { strcpy(msg, "Sem memoria."); goto done; }
    if (is_title_active(title)) { strcpy(msg, "Feche o jogo antes de restaurar o save."); goto done; }

    struct stat ist, bst;
    if (stat(image, &ist) != 0 || (!ps5 && stat(bin, &bst) != 0)) {
        strcpy(msg, "Slot de save nao existe no console (abra o jogo e salve uma vez).");
        goto done;
    }

    /* Save undo copy first */
    char undo_dir[MAX_PATH_LEN], undo_img[MAX_PATH_LEN];
    snprintf(undo_dir, sizeof(undo_dir), "%s/backup/restore_undo/%s/%s/%s", usb_root, ps5 ? "ps5" : "ps4", uid, title);
    ensure_dir_recursive(undo_dir);
    snprintf(undo_img, sizeof(undo_img), "%s/%s.%lld", undo_dir, save, (long long)now_epoch_sec());
    if (copy_file_buf(image, undo_img, buf) != 0) { strcpy(msg, "Falha ao criar copia de seguranca (undo)."); goto done; }

    ensure_dir_recursive(SAVES_TMP_DIR);
    unlink(SAVES_TMP_IMG);
    if (copy_file_buf(image, SAVES_TMP_IMG, buf) != 0) { strcpy(msg, "Falha ao preparar imagem temporaria."); goto done; }

    uint8_t sealed[0x60], key[0x20]; int r = -1;
    if (ps5) { int fd = open(image, O_RDONLY); if (fd >= 0) { lseek(fd, 0x800, SEEK_SET); r = (int)read(fd, sealed, sizeof(sealed)); close(fd); } }
    else     { int fd = open(bin, O_RDONLY);   if (fd >= 0) { r = (int)read(fd, sealed, sizeof(sealed)); close(fd); } }
    if (r != (int)sizeof(sealed) || decrypt_key(sealed, key) != 0) { strcpy(msg, "Falha ao decifrar chave do save."); goto done; }

    mkdir(SAVES_PFS_ROOT, 0777); mkdir(SAVES_MOUNT_PT, 0777);
    MountOpt mopt; memset(&mopt, 0, sizeof(mopt)); sceFsInitMountSaveDataOpt(&mopt); mopt.budgetid = "system";
    if (sceFsMountSaveData(&mopt, SAVES_TMP_IMG, SAVES_MOUNT_PT, key) < 0) { rmdir(SAVES_MOUNT_PT); strcpy(msg, "Falha ao montar imagem do save."); goto done; }

    /* Clear mounted save and copy backup in */
    DIR *md = opendir(SAVES_MOUNT_PT);
    if (md) {
        struct dirent *me;
        while ((me = readdir(md)) != NULL) {
            if (!strcmp(me->d_name, ".") || !strcmp(me->d_name, "..")) continue;
            char mp[MAX_PATH_LEN]; snprintf(mp, sizeof(mp), "%s/%s", SAVES_MOUNT_PT, me->d_name);
            remove_tree_r(mp);
        }
        closedir(md);
    }
    uint64_t bytes = 0;
    int crc = copy_tree_r(bdir, SAVES_MOUNT_PT, buf, &bytes);
    if (unmount_save_pt() != 0) { g_sv_mount_stuck = 1; strcpy(msg, "Falha ao desmontar save; reinicie o Oficina."); goto done; }
    rmdir(SAVES_MOUNT_PT);
    if (crc != 0) { strcpy(msg, "Falha ao copiar arquivos para o save."); goto done; }

    char newimg[MAX_PATH_LEN]; snprintf(newimg, sizeof(newimg), "%s.oficinanew", image);
    if (copy_file_buf(SAVES_TMP_IMG, newimg, buf) != 0) { unlink(newimg); strcpy(msg, "Falha ao gravar nova imagem."); goto done; }
    chmod(newimg, ist.st_mode & 07777);
    if (rename(newimg, image) != 0) { unlink(newimg); strcpy(msg, "Falha ao substituir imagem do save."); goto done; }
    sync();
    char stamp[MAX_PATH_LEN]; snprintf(stamp, sizeof(stamp), "%s/.image_stamp", bdir); unlink(stamp);
    snprintf(msg, sizeof(msg), "Save %s/%s restaurado com sucesso!", title, save);
    ok = true;
    ps5_notify(tr_lang("Save restaurado!", "Save restored!", "¡Partida restaurada!", "Sauvegarde restaurée !",
                       "Spielstand wiederhergestellt!", "Salvataggio ripristinato!", "セーブ復元完了!", "存档已恢复!"), msg, false);
    log_msg("saves", "%s", msg);

done:
    unlink(SAVES_TMP_IMG);
    priv_restore(&old);
    free(buf);
    pthread_mutex_lock(&g_sv_mtx);
    g_restore.running = false; g_restore.ok = ok;
    snprintf(g_restore.msg, sizeof(g_restore.msg), "%s", msg);
    pthread_mutex_unlock(&g_sv_mtx);
}

void saves_status_json(char *out, size_t out_sz) {
    pthread_mutex_lock(&g_sv_mtx);
    char mesc[384], resc[512];
    json_escape(mesc, sizeof(mesc), g_sv_last_msg);
    json_escape(resc, sizeof(resc), g_restore.msg);
    snprintf(out, out_sz,
        "{\"enabled\":%s,\"paused\":%s,\"state\":\"%s\",\"usb_root\":\"%s\",\"usb_id\":\"%s\","
        "\"pending_games\":%d,\"last_ok\":%lld,\"last_msg\":\"%s\","
        "\"restore\":{\"queued\":%s,\"running\":%s,\"ok\":%s,\"msg\":\"%s\"}}",
        g_sv_cfg.enabled ? "true" : "false",
        g_sv_paused ? "true" : "false",
        g_sv_state, g_sv_usb_root, g_sv_cfg.usb_id,
        g_sv_pending_count, (long long)g_sv_last_ok, mesc,
        g_restore.queued ? "true" : "false",
        g_restore.running ? "true" : "false",
        g_restore.ok ? "true" : "false", resc);
    pthread_mutex_unlock(&g_sv_mtx);
}

void saves_config_json(char *out, size_t out_sz) {
    pthread_mutex_lock(&g_sv_mtx);
    snprintf(out, out_sz,
        "{\"enabled\":%s,\"backup_ps5\":%s,\"backup_ps4\":%s,"
        "\"interval_sec\":%d,\"max_title_mb\":%d,\"daily_keep\":%d,\"history_days\":%d,\"usb_id\":\"%s\"}",
        g_sv_cfg.enabled ? "true" : "false",
        g_sv_cfg.backup_ps5 ? "true" : "false",
        g_sv_cfg.backup_ps4 ? "true" : "false",
        g_sv_cfg.interval_sec, g_sv_cfg.max_title_mb,
        g_sv_cfg.daily_keep, g_sv_cfg.history_days, g_sv_cfg.usb_id);
    pthread_mutex_unlock(&g_sv_mtx);
}

int saves_update_config(const char *body, char *err, size_t err_sz) {
    (void)err; (void)err_sz;
    pthread_mutex_lock(&g_sv_mtx);
    g_sv_cfg.enabled = json_get_bool(body, "enabled", g_sv_cfg.enabled);
    g_sv_cfg.backup_ps5 = json_get_bool(body, "backup_ps5", g_sv_cfg.backup_ps5);
    g_sv_cfg.backup_ps4 = json_get_bool(body, "backup_ps4", g_sv_cfg.backup_ps4);
    int iv = json_get_int(body, "interval_sec", g_sv_cfg.interval_sec);
    int dk = json_get_int(body, "daily_keep", g_sv_cfg.daily_keep);
    int hd = json_get_int(body, "history_days", g_sv_cfg.history_days);
    g_sv_cfg.interval_sec = (iv < 30) ? 30 : (iv > 3600 ? 3600 : iv);
    g_sv_cfg.daily_keep = (dk < 0) ? 0 : (dk > MAX_DAILY_KEEP ? MAX_DAILY_KEEP : dk);
    g_sv_cfg.history_days = (hd < 0) ? 0 : (hd > 30 ? 30 : hd);
    saves_cfg_save_locked();
    pthread_mutex_unlock(&g_sv_mtx);
    g_sv_wake = true;
    return 0;
}

int saves_bind_usb(const char *usb_root, char *err, size_t err_sz) {
    char id[40] = "";
    if (disks_bind_marker(usb_root, OFICINA_SAVE_MARKER, id, sizeof(id)) != 0) {
        if (err) snprintf(err, err_sz, "Nao foi possivel gravar marcador %s em %s.", OFICINA_SAVE_MARKER, usb_root);
        return -1;
    }
    pthread_mutex_lock(&g_sv_mtx);
    snprintf(g_sv_cfg.usb_id, sizeof(g_sv_cfg.usb_id), "%s", id);
    snprintf(g_sv_usb_root, sizeof(g_sv_usb_root), "%s", usb_root);
    saves_cfg_save_locked();
    pthread_mutex_unlock(&g_sv_mtx);
    log_msg("saves", "bound USB %s (id=%.8s...)", usb_root, id);
    g_sv_wake = true;
    return 0;
}

int saves_submit_restore(const char *body, char *err, size_t err_sz) {
    char ps[8] = "", uid[32] = "", title[16] = "", save[200] = "", src[160] = "";
    json_get_string(body, "ps", ps, sizeof(ps));
    json_get_string(body, "uid", uid, sizeof(uid));
    json_get_string(body, "title", title, sizeof(title));
    json_get_string(body, "save", save, sizeof(save));
    json_get_string(body, "source", src, sizeof(src));
    if (!is_hex_uid(uid) || !is_title_valid(title) || !is_save_name_ok(save)) {
        if (err) snprintf(err, err_sz, "Referencia de save invalida.");
        return -1;
    }
    pthread_mutex_lock(&g_sv_mtx);
    if (g_restore.queued || g_restore.running) {
        pthread_mutex_unlock(&g_sv_mtx);
        if (err) snprintf(err, err_sz, "Ja existe uma restauracao em andamento.");
        return -1;
    }
    g_restore.queued = true;
    g_restore.ps5 = (strcmp(ps, "ps5") == 0) ? 1 : 0;
    snprintf(g_restore.uid, sizeof(g_restore.uid), "%s", uid);
    snprintf(g_restore.title, sizeof(g_restore.title), "%s", title);
    snprintf(g_restore.save, sizeof(g_restore.save), "%s", save);
    snprintf(g_restore.source, sizeof(g_restore.source), "%s", src);
    g_restore.msg[0] = '\0';
    pthread_mutex_unlock(&g_sv_mtx);
    g_sv_wake = true;
    return 0;
}

static void dir_stats_r(const char *dir, unsigned *files, uint64_t *bytes) {
    DIR *d = opendir(dir); if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (!strcmp(e->d_name, ".image_stamp") || !strcmp(e->d_name, ".ps5save-index")) continue;
        char p[MAX_PATH_LEN]; snprintf(p, sizeof(p), "%s/%s", dir, e->d_name);
        struct stat st; if (lstat(p, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) dir_stats_r(p, files, bytes);
        else if (S_ISREG(st.st_mode)) { (*files)++; *bytes += (uint64_t)st.st_size; }
    }
    closedir(d);
}

void saves_list_json(char *out, size_t out_sz) {
    char usb_root[64] = "";
    pthread_mutex_lock(&g_sv_mtx);
    snprintf(usb_root, sizeof(usb_root), "%s", g_sv_usb_root);
    pthread_mutex_unlock(&g_sv_mtx);

    size_t pos = (size_t)snprintf(out, out_sz, "[");
    if (!usb_root[0]) { snprintf(out + pos, out_sz - pos, "]"); return; }

    refresh_active_titles();
    const char *ps[2] = { "ps5", "ps4" };
    bool first = true;
    for (int p = 0; p < 2; p++) {
        char base[MAX_PATH_LEN]; snprintf(base, sizeof(base), "%s/backup/saves/%s", usb_root, ps[p]);
        DIR *users = opendir(base); if (!users) continue;
        struct dirent *ud;
        while ((ud = readdir(users)) != NULL) {
            if (!is_hex_uid(ud->d_name)) continue;
            char udir[MAX_PATH_LEN]; snprintf(udir, sizeof(udir), "%s/%s", base, ud->d_name);
            DIR *titles = opendir(udir); if (!titles) continue;
            struct dirent *td;
            while ((td = readdir(titles)) != NULL) {
                if (!is_title_valid(td->d_name)) continue;
                char tdir[MAX_PATH_LEN]; snprintf(tdir, sizeof(tdir), "%s/%s", udir, td->d_name);
                char gname[160] = ""; resolve_game_name(td->d_name, tdir, gname, sizeof(gname));
                char gesc[320]; json_escape(gesc, sizeof(gesc), gname);
                DIR *saves = opendir(tdir); if (!saves) continue;
                struct dirent *sd;
                while ((sd = readdir(saves)) != NULL) {
                    if (!is_save_name_ok(sd->d_name)) continue;
                    char sdir[MAX_PATH_LEN]; snprintf(sdir, sizeof(sdir), "%s/%s", tdir, sd->d_name);
                    struct stat st; if (stat(sdir, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
                    unsigned files = 0; uint64_t bytes = 0; dir_stats_r(sdir, &files, &bytes);
                    int64_t mtime = save_dir_mtime(sdir, &st);
                    char sesc[400]; json_escape(sesc, sizeof(sesc), sd->d_name);
                    int el = snprintf(out + pos, out_sz - pos,
                        "%s{\"ps\":\"%s\",\"uid\":\"%s\",\"title\":\"%s\",\"save\":\"%s\","
                        "\"game_name\":\"%s\",\"files\":%u,\"bytes\":%llu,\"updated_at\":%lld,\"running\":%s}",
                        first ? "" : ",", ps[p], ud->d_name, td->d_name, sesc,
                        gesc, files, (unsigned long long)bytes, (long long)mtime,
                        is_title_active(td->d_name) ? "true" : "false");
                    first = false;
                    if (el > 0 && pos + (size_t)el + 32 < out_sz) pos += (size_t)el;
                }
                closedir(saves);
            }
            closedir(titles);
        }
        closedir(users);
    }
    snprintf(out + pos, out_sz - pos, "]");
}

/* Streaming ZIP (STORE method, CRC-32) so saves download directly without zlib or big RAM */
static uint32_t crc32_update(uint32_t crc, const unsigned char *buf, size_t len) {
    static uint32_t tbl[256]; static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320U ^ (c >> 1)) : (c >> 1);
            tbl[i] = c;
        }
        init = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < len; i++) crc = tbl[(crc ^ buf[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

static void put16(unsigned char *p, uint16_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }
static void put32(unsigned char *p, uint32_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; p[3] = (v >> 24) & 0xFF; }

static bool send_raw(int fd, const void *buf, size_t len) {
    const unsigned char *p = (const unsigned char *)buf;
    size_t s = 0;
    while (s < len) {
        ssize_t n = send(fd, p + s, len - s, 0);
        if (n <= 0) return false;
        s += (size_t)n;
    }
    return true;
}

typedef struct { char name[256]; uint32_t crc, size, offset; } ZipRec;

static void zip_collect(const char *root, const char *rel, ZipRec **recs, int *cnt, int *cap) {
    char full[MAX_PATH_LEN];
    snprintf(full, sizeof(full), rel[0] ? "%s/%s" : "%s", root, rel);
    DIR *d = opendir(full); if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (!strcmp(e->d_name, ".image_stamp") || !strcmp(e->d_name, ".ps5save-index")) continue;
        char nrel[256]; snprintf(nrel, sizeof(nrel), rel[0] ? "%s/%s" : "%s", rel, e->d_name);
        char fpath[MAX_PATH_LEN]; snprintf(fpath, sizeof(fpath), "%s/%s", root, nrel);
        struct stat st; if (lstat(fpath, &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) zip_collect(root, nrel, recs, cnt, cap);
        else if (S_ISREG(st.st_mode) && st.st_size < 0xFFFFFFFFLL) {
            if (*cnt == *cap) {
                int nc = (*cap) ? (*cap * 2) : 32;
                ZipRec *nr = (ZipRec *)realloc(*recs, (size_t)nc * sizeof(ZipRec));
                if (!nr) continue;
                *recs = nr; *cap = nc;
            }
            ZipRec *r = &(*recs)[(*cnt)++];
            memset(r, 0, sizeof(*r));
            snprintf(r->name, sizeof(r->name), "%s", nrel);
            r->size = (uint32_t)st.st_size;
        }
    }
    closedir(d);
}

int saves_stream_zip(int client_fd, const char *ps, const char *uid, const char *title,
                     const char *save, const char *source) {
    (void)source;
    char usb_root[64] = "";
    pthread_mutex_lock(&g_sv_mtx); snprintf(usb_root, sizeof(usb_root), "%s", g_sv_usb_root); pthread_mutex_unlock(&g_sv_mtx);
    if (!usb_root[0] || !is_hex_uid(uid) || !is_title_valid(title) || !is_save_name_ok(save)) return -1;

    char root[MAX_PATH_LEN];
    snprintf(root, sizeof(root), "%s/backup/saves/%s/%s/%s/%s",
             usb_root, strcmp(ps, "ps5") == 0 ? "ps5" : "ps4", uid, title, save);
    struct stat st;
    if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) return -1;

    ZipRec *recs = NULL; int cnt = 0, cap = 0;
    zip_collect(root, "", &recs, &cnt, &cap);
    if (cnt == 0) { free(recs); return -1; }

    char hdr[512];
    int hl = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: application/zip\r\n"
        "Content-Disposition: attachment; filename=\"%s_%s.zip\"\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n\r\n", title, save);
    if (!send_raw(client_fd, hdr, (size_t)hl)) { free(recs); return -1; }

    unsigned char *buf = (unsigned char *)malloc(65536);
    uint32_t off = 0, cd_size = 0;
    for (int i = 0; i < cnt && buf; i++) {
        char fp[MAX_PATH_LEN]; snprintf(fp, sizeof(fp), "%s/%s", root, recs[i].name);
        uint32_t crc = 0;
        int fd = open(fp, O_RDONLY);
        if (fd >= 0) {
            ssize_t n;
            while ((n = read(fd, buf, 65536)) > 0) crc = crc32_update(crc, buf, (size_t)n);
            close(fd);
        }
        recs[i].crc = crc;
        recs[i].offset = off;
        uint16_t nl = (uint16_t)strlen(recs[i].name);
        unsigned char lh[30]; memset(lh, 0, sizeof(lh));
        put32(lh, 0x04034b50U); put16(lh + 4, 20); put32(lh + 14, crc);
        put32(lh + 18, recs[i].size); put32(lh + 22, recs[i].size); put16(lh + 26, nl);
        send_raw(client_fd, lh, 30);
        send_raw(client_fd, recs[i].name, nl);
        off += 30 + nl;
        fd = open(fp, O_RDONLY);
        if (fd >= 0) {
            ssize_t n;
            while ((n = read(fd, buf, 65536)) > 0) { send_raw(client_fd, buf, (size_t)n); off += (uint32_t)n; }
            close(fd);
        }
    }
    uint32_t cd_off = off;
    for (int i = 0; i < cnt; i++) {
        uint16_t nl = (uint16_t)strlen(recs[i].name);
        unsigned char ch[46]; memset(ch, 0, sizeof(ch));
        put32(ch, 0x02014b50U); put16(ch + 4, 20); put16(ch + 6, 20);
        put32(ch + 16, recs[i].crc); put32(ch + 20, recs[i].size); put32(ch + 24, recs[i].size);
        put16(ch + 28, nl); put32(ch + 42, recs[i].offset);
        send_raw(client_fd, ch, 46);
        send_raw(client_fd, recs[i].name, nl);
        cd_size += 46 + nl;
    }
    unsigned char eocd[22]; memset(eocd, 0, sizeof(eocd));
    put32(eocd, 0x06054b50U); put16(eocd + 8, (uint16_t)cnt); put16(eocd + 10, (uint16_t)cnt);
    put32(eocd + 12, cd_size); put32(eocd + 16, cd_off);
    send_raw(client_fd, eocd, 22);
    free(buf); free(recs);
    return 0;
}

void *saves_worker_thread(void *arg) {
    (void)arg;
    log_msg("saves", "save backup daemon started");
    uint64_t last_run = 0;
    while (g_running) {
        if (g_restore.queued) {
            run_restore_job();
            continue;
        }
        uint64_t now = now_mono_ms();
        uint64_t iv = (uint64_t)g_sv_cfg.interval_sec * 1000ULL;
        if (g_sv_wake || last_run == 0 || (now - last_run) >= iv) {
            g_sv_wake = false;
            run_backup_pass();
            last_run = now_mono_ms();
        }
        for (int i = 0; i < 10 && g_running && !g_sv_wake && !g_restore.queued; i++) {
            usleep(200 * 1000);
        }
    }
    log_msg("saves", "save backup daemon stopped");
    return NULL;
}
