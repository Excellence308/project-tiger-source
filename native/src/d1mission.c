// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: the mission that runs on this PC's own servers, for F10 > Tester.
//
// The start scripts name two places of this session, on This PC only: D1_MISSION_STATE, the folder the mission's script
// host writes where it is to, and D1_MISSION_CONTROL, the file the activity host takes its commands from. Without them
// (Our servers) there is nothing here and the page doesn't show it.
#include <dirent.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

#include "d1.h"
#include "d1mission.h"

static const char* setting(const char* name) {
    const char* v = getenv(name);
    return v && *v ? v : NULL;
}

int d1_mission_parse(const char* text, D1Mission* m) {
    memset(m, 0, sizeof *m);
    if (sscanf(text, "mission\t%63[^\t\n]\t%d\t%d", m->world, &m->activity, &m->step) != 3) return 0;
    for (const char* p = strchr(text, '\n'); p && *++p; p = strchr(p, '\n')) {
        int n = (int)strcspn(p, "\r\n");
        if (n < 2 || p[1] != '\t') continue;
        if (p[0] == 's' && m->steps < D1_MISSION_STEPS) snprintf(m->name[m->steps++], sizeof m->name[0], "%.*s", n - 2, p + 2);
        if (p[0] == 'w' && m->waits < D1_MISSION_WAITS) snprintf(m->wait[m->waits++], sizeof m->wait[0], "%.*s", n - 2, p + 2);
    }
    return m->step >= 0 && m->step < m->steps;
}

static int mission_now(D1Mission* m) {
    static D1Mission last;
    static time_t read_at;
    static int have;
    const char* folder = setting("D1_MISSION_STATE");
    time_t now = time(NULL);
    if (!folder) return 0;
    if (now != read_at) {
        read_at = now;
        have = 0;
        // Each mission has its own file, touched once a second while it runs: the newest is the one that is played.
        char path[1200], best[1200] = "";
        time_t newest = now - 5;
        DIR* d = opendir(folder);
        for (struct dirent* e; d && (e = readdir(d));) {
            size_t n = strlen(e->d_name);
            struct stat st;
            if (n < 4 || strcmp(e->d_name + n - 4, ".txt")) continue;
            snprintf(path, sizeof path, "%s/%s", folder, e->d_name);
            if (stat(path, &st) || st.st_mtime < newest) continue;
            newest = st.st_mtime;
            snprintf(best, sizeof best, "%s", path);
        }
        if (d) closedir(d);
        FILE* f = *best ? fopen(best, "rb") : NULL;
        if (f) {
            static char text[16384];
            text[fread(text, 1, sizeof text - 1, f)] = 0;
            fclose(f);
            have = d1_mission_parse(text, &last);
        }
    }
    if (have) *m = last;
    return have;
}

int d1_mission_now(D1Mission* m) {  // the panel's thread asks, and the one that takes the keys
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    int have = mission_now(m);
    pthread_mutex_unlock(&lock);
    return have;
}

// The launcher's two files. Their path holds the Windows user's name, so it is read as Windows has it.
#ifdef _WIN32
typedef wchar_t PathChar;
#define PATH_(s) L##s
#define path_env _wgetenv
#define path_open _wfopen
#define path_len wcslen
#define path_remove _wremove
#define path_rename _wrename
#else
typedef char PathChar;
#define PATH_(s) s
#define path_env getenv
#define path_open fopen
#define path_len strlen
#define path_remove unlink
#define path_rename rename
#endif
static long long report_ms, report_until;  // the request that waits for its answer (0: none), and until when

int d1_report_ready(void) {
    const PathChar* p = path_env(PATH_("D1_REPORT_REQUEST"));
    return p && *p;
}

int d1_report_ask(const float* pos, const char* note) {
    const PathChar* path = path_env(PATH_("D1_REPORT_REQUEST"));
    PathChar tmp[1100];
    size_t n = path ? path_len(path) : 0;
    if (!n || n + 5 > sizeof tmp / sizeof *tmp) return 0;
    memcpy(tmp, path, n * sizeof *tmp);
    memcpy(tmp + n, PATH_(".tmp"), 5 * sizeof *tmp);
    char said[400], at[120] = "null";
    size_t k = 0;
    for (const char* c = note; *c && k < sizeof said - 1; c++)
        if (*c >= 0x20 && *c < 0x7f && *c != '"' && *c != '\\') said[k++] = *c;
    said[k] = 0;
    if (pos) snprintf(at, sizeof at, "[%.3f,%.3f,%.3f]", pos[0], pos[1], pos[2]);
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    long long ms = (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
    FILE* f = path_open(tmp, PATH_("wb"));
    if (!f) return 0;
    int ok = fprintf(f, "{\"schema\":1,\"requested_unix_ms\":%lld,\"note\":\"%s\",\"position\":%s,\"screenshot_requested\":true}", ms, said, at) > 0;
    ok = !fclose(f) && ok;
#ifdef _WIN32
    if (ok) path_remove(path);  // Windows renames over nothing
#endif
    if (!ok || path_rename(tmp, path)) {
        path_remove(tmp);
        return 0;
    }
    report_ms = ms;
    report_until = ms / 1000 + 60;
    return 1;
}

int d1_report_answer(char* out, size_t n) {
    static time_t looked;
    time_t now = time(NULL);
    if (!report_ms || now == looked) return 0;
    looked = now;
    const PathChar* path = path_env(PATH_("D1_REPORT_RESULT"));
    FILE* f = path && *path ? path_open(path, PATH_("rb")) : NULL;
    char text[1024] = "", mine[64], id[40] = "", why[300] = "";
    if (f) {
        text[fread(text, 1, sizeof text - 1, f)] = 0;
        fclose(f);
    }
    snprintf(mine, sizeof mine, "\"requested_unix_ms\":%lld,", report_ms);
    if (strstr(text, mine) && strchr(text, '}')) {
        const char *i = strstr(text, "\"id\":\""), *m = strstr(text, "\"message\":\"");
        if (i) sscanf(i + 6, "%39[^\"]", id);
        if (m) sscanf(m + 11, "%299[^\"]", why);
        if (strstr(text, "\"ok\":true")) snprintf(out, n, "Report sent: %s", id);
        else snprintf(out, n, "The report was not sent: %s", why);
    } else if (now > report_until) snprintf(out, n, "No answer from the launcher about the report.");
    else return 0;
    report_ms = 0;
    return 1;
}

int d1_mission_ask(const char* command) {
    const char* path = setting("D1_MISSION_CONTROL");
    FILE* f = path ? fopen(path, "ab") : NULL;
    if (!f) return 0;
    int ok = fprintf(f, "sandbox %s\n", command) > 0;
    ok = !fclose(f) && ok;
    d1_log("[tester] sandbox %s%s", command, ok ? "" : ": not handed over");
    return ok;
}
