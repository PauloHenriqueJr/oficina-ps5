#include "common.h"
#include "icon_png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int sceAppInstUtilInitialize(void);
int sceAppInstUtilAppInstallAll(void *);
int sceAppInstUtilTerminate(void);

static bool file_matches(const char *path, const void *data, size_t len) {
    size_t flen = 0;
    char *cur = read_file_alloc(path, &flen);
    if (!cur) return false;
    bool ok = (flen == len && memcmp(cur, data, len) == 0);
    free(cur);
    return ok;
}

int launcher_install_tile(bool force) {
    const char *base = "/user/app/" OFICINA_TITLE_ID;
    const char *sysdir = "/user/app/" OFICINA_TITLE_ID "/sce_sys";
    char param_path[256], icon_path[256], param_json[1024];

    snprintf(param_path, sizeof(param_path), "%s/param.json", sysdir);
    snprintf(icon_path, sizeof(icon_path), "%s/icon0.png", sysdir);

    int plen = snprintf(param_json, sizeof(param_json),
        "{\n"
        "  \"titleId\": \"" OFICINA_TITLE_ID "\",\n"
        "  \"applicationCategoryType\": 65536,\n"
        "  \"contentVersion\": \"01.012.000\",\n"
        "  \"localizedParameters\": {\n"
        "    \"defaultLanguage\": \"en-US\",\n"
        "    \"en-US\": { \"titleName\": \"" OFICINA_NAME "\" },\n"
        "    \"pt-BR\": { \"titleName\": \"" OFICINA_NAME "\" },\n"
        "    \"es-ES\": { \"titleName\": \"" OFICINA_NAME "\" },\n"
        "    \"fr-FR\": { \"titleName\": \"" OFICINA_NAME "\" },\n"
        "    \"de-DE\": { \"titleName\": \"" OFICINA_NAME "\" },\n"
        "    \"it-IT\": { \"titleName\": \"" OFICINA_NAME "\" },\n"
        "    \"ja-JP\": { \"titleName\": \"" OFICINA_NAME "\" },\n"
        "    \"zh-Hans\": { \"titleName\": \"" OFICINA_NAME "\" }\n"
        "  },\n"
        "  \"deeplinkUri\": \"http://127.0.0.1:%d/\"\n"
        "}\n",
        OFICINA_PORT);

    if (!force &&
        file_matches(param_path, param_json, (size_t)plen) &&
        file_matches(icon_path, ICON_PNG, ICON_PNG_LEN)) {
        log_msg("sys", "tile " OFICINA_TITLE_ID " already up to date");
        return 0;
    }

    ensure_dir_recursive(base);
    ensure_dir_recursive(sysdir);
    write_file_atomic(param_path, param_json, (size_t)plen);
    write_file_atomic(icon_path, (const char *)ICON_PNG, ICON_PNG_LEN);
    chmod(param_path, 0644);
    chmod(icon_path, 0644);

    pthread_mutex_lock(&g_appinst_mtx);
    int err = sceAppInstUtilInitialize();
    if (err != 0) log_msg("sys", "sceAppInstUtilInitialize: 0x%x (continuing)", (unsigned)err);
    err = sceAppInstUtilAppInstallAll(NULL);
    sceAppInstUtilTerminate();
    pthread_mutex_unlock(&g_appinst_mtx);

    log_msg("sys", "tile " OFICINA_TITLE_ID " registered (rc=0x%x)", (unsigned)err);
    return err;
}
