#include "common.h"

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <unistd.h>

pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t g_appinst_mtx = PTHREAD_MUTEX_INITIALIZER;
DownloadItem    g_items[MAX_DOWNLOADS];
int             g_item_count = 0;
int             g_next_id = 1;
HistoryItem     g_history[MAX_HISTORY];
int             g_history_count = 0;
AppSettings     g_settings;
DebridConfig    g_debrid;
volatile int    g_running = 1;
volatile int    g_active_dl_id = -1;
char            g_local_ip[64] = "127.0.0.1";

static void on_signal(int sig) {
    (void)sig;
    g_running = 0;
}

static int process_name(pid_t pid, char *out, size_t n) {
    unsigned char buf[4096];
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PID, (int)pid };
    size_t sz = sizeof(buf);
    if (sysctl(mib, 4, buf, &sz, NULL, 0) != 0 || sz < 447 + 20) return 0;
    snprintf(out, n, "%.19s", (const char *)buf + 447);
    return out[0] != 0;
}

static void replace_running_copy(void) {
    int sfd = open(OFICINA_STOP_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (sfd >= 0) close(sfd);

    size_t plen = 0;
    char *oldp = read_file_alloc(OFICINA_PID_FILE, &plen);
    if (oldp) {
        pid_t old = (pid_t)atoi(oldp);
        free(oldp);
        if (old > 1 && old != getpid() && kill(old, 0) == 0) {
            char mine[24] = "", theirs[24] = "";
            int named = process_name(getpid(), mine, sizeof(mine)) &&
                        process_name(old, theirs, sizeof(theirs));
            if (named && strcmp(mine, theirs) == 0) {
                for (int t = 0; t < 60 && kill(old, 0) == 0; t++) usleep(100 * 1000);
                if (kill(old, 0) == 0) {
                    kill(old, SIGKILL);
                    usleep(300 * 1000);
                }
            }
        }
    }
    unlink(OFICINA_STOP_FILE);
}

int main(void) {
    mkdir(OFICINA_DATA_DIR, 0777);
    int bfd = open(OFICINA_DATA_DIR "/boot.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (bfd >= 0) {
        const char *m = "Oficina v1.0.0 main() reached\n";
        write(bfd, m, strlen(m));
        close(bfd);
    }

    replace_running_copy();

    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGPIPE, SIG_IGN);

    ensure_dir_recursive(OFICINA_DATA_DIR);
    ensure_dir_recursive("/data/downloads");

    char pid_str[32];
    int pn = snprintf(pid_str, sizeof(pid_str), "%d\n", (int)getpid());
    write_file_atomic(OFICINA_PID_FILE, pid_str, (size_t)pn);

    detect_local_ip(g_local_ip, sizeof(g_local_ip));
    log_msg("sys", "========================================");
    log_msg("sys", "Oficina v%s starting on %s:%d (pid %d)",
            OFICINA_VERSION, g_local_ip, OFICINA_PORT, (int)getpid());

    settings_load();
    debrid_load();
    queue_load();
    history_load();

    if (dl_engine_init() != 0) {
        log_msg("sys", "FATAL: dl_engine_init failed");
        return 1;
    }
    saves_init();

    char toast_body[160];
    snprintf(toast_body, sizeof(toast_body), "%s http://%s:%d",
             tr_lang("Painel em", "Panel at", "Panel en", "Panneau sur", "Panel unter", "Pannello su", "パネル:", "面板地址:"),
             g_local_ip, OFICINA_PORT);
    ps5_notify(tr_lang(OFICINA_NAME " ativo", OFICINA_NAME " running", OFICINA_NAME " activo",
                       OFICINA_NAME " actif", OFICINA_NAME " aktiv", OFICINA_NAME " attivo",
                       OFICINA_NAME " 起動中", OFICINA_NAME " 运行中"), toast_body, false);

    pthread_t th_dl, th_pkg, th_saves, th_server;
    pthread_attr_t pattr;
    pthread_attr_init(&pattr);
    pthread_attr_setstacksize(&pattr, WORKER_STACK_SZ);
    pthread_create(&th_dl, &pattr, dl_worker_thread, NULL);
    pthread_create(&th_pkg, &pattr, pkg_worker_thread, NULL);
    pthread_create(&th_saves, &pattr, saves_worker_thread, NULL);
    pthread_create(&th_server, &pattr, http_server_thread, NULL);
    pthread_attr_destroy(&pattr);

    launcher_install_tile(false);

    while (g_running) {
        if (access(OFICINA_STOP_FILE, F_OK) == 0) {
            log_msg("sys", "stop flag detected, exiting cleanly");
            g_running = 0;
            break;
        }
        sleep(1);
    }

    log_msg("sys", "shutting down...");
    saves_stop();
    pthread_join(th_server, NULL);
    pthread_join(th_dl, NULL);
    pthread_join(th_pkg, NULL);
    pthread_join(th_saves, NULL);
    dl_engine_term();
    unlink(OFICINA_PID_FILE);
    unlink(OFICINA_STOP_FILE);
    log_msg("sys", "Oficina stopped cleanly");
    return 0;
}
