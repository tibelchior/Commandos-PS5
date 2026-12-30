/* Launch glue for the installed title. The console mounts the title folder as /app0:
 *   /app0/game/     your Commandos folder (GOG), read only
 *   /app0/rebased/  comandos.exe (BCD: coman_mp.exe) prepared by the build (tools/rebase.py)
 *   /app0/fonts/    Liberation fonts
 *   /app0/data/     everything written: commandos.log (previous run commandos.prev.log), saves, settings
 * If /app0/data cannot be written, /data/commandos (BCD: /data/commandos_bcd) is used instead. */
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <SDL.h>

int __real_main(int argc, char **argv);
void __real_exit(int code);
void __real__exit(int code);
int sceSystemServiceLoadExec(const char *path, char *const argv[]);

#ifndef GAME_BTCOD
#define GAME_TITLE "Commandos: Behind Enemy Lines"
#define GAME_EXE   "Comandos.exe"
#define FALLBACK   "/data/commandos"
#else
#define GAME_TITLE "Commandos: Beyond the Call of Duty"
#define GAME_EXE   "coman_mp.exe"
#define FALLBACK   "/data/commandos_bcd"
#endif

static char g_data[256] = "/app0/data";
static char g_cwd[1024] = "/app0";

const char *ut_ps5_data_dir(void) { return g_data; }

/* A title has no working directory to speak of (getcwd and chdir fault or are refused): kept here instead.
 * The runtime starts relative guest paths from it (hle_path.c). */
char *__wrap_getcwd(char *buf, size_t size)
{
    size_t n = strlen(g_cwd) + 1;
    if (!buf) { if (!(buf = malloc(n))) return NULL; }
    else if (size < n) { errno = ERANGE; return NULL; }
    memcpy(buf, g_cwd, n);
    return buf;
}

int __wrap_chdir(const char *path)
{
    char full[2048];
    struct stat st;
    if (path[0] == '/') snprintf(full, sizeof full, "%s", path);
    else snprintf(full, sizeof full, "%s/%s", g_cwd, path);
    if (stat(full, &st) != 0) return -1;
    if (!S_ISDIR(st.st_mode)) { errno = ENOTDIR; return -1; }
    snprintf(g_cwd, sizeof g_cwd, "%s", full);
    return 0;
}

/* realpath is refused to a title (EPERM): the name is tidied here and checked with stat. There are no links. */
char *__wrap_realpath(const char *path, char *resolved)
{
    char full[2048], out[2048] = "";
    size_t n = 0;
    struct stat st;
    if (!path || !*path) { errno = ENOENT; return NULL; }
    if (path[0] == '/') snprintf(full, sizeof full, "%s", path);
    else snprintf(full, sizeof full, "%s/%s", g_cwd, path);
    for (const char *p = full; *p;) {
        while (*p == '/') p++;
        const char *e = strchr(p, '/');
        size_t len = e ? (size_t)(e - p) : strlen(p);
        if (len == 2 && p[0] == '.' && p[1] == '.') {
            while (n && out[--n] != '/') {}
        } else if (len && !(len == 1 && p[0] == '.')) {
            out[n++] = '/';
            memcpy(out + n, p, len);
            n += len;
        }
        out[n] = 0;
        p += len;
    }
    if (!n) strcpy(out, "/");
    if (stat(out, &st) != 0) return NULL;
    if (!resolved) return strdup(out);
    strcpy(resolved, out);
    return resolved;
}

/* Every way out asks the system to close the title: ending the process by itself shows an error screen. */
static void leave(int code)
{
    static int leaving;
    if (!leaving++) {
        fprintf(stderr, "[ps5] exit %d, asking the system to close the title\n", code);
        fflush(NULL);
        usleep(300 * 1000);
        sceSystemServiceLoadExec("exit", NULL);
        usleep(1500 * 1000);
    }
    __real__exit(code);
}
void __wrap_exit(int code) { leave(code); }
void __wrap__exit(int code) { leave(code); }

static int writable(const char *dir)
{
    char probe[300];
    mkdir(dir, 0777);
    snprintf(probe, sizeof probe, "%s/.write-test", dir);
    FILE *f = fopen(probe, "w");
    if (!f) return 0;
    fclose(f);
    remove(probe);
    return 1;
}

static void *game_thread(void *arg)
{
    (void)arg;
    static char data[256];
    snprintf(data, sizeof data, "%s", g_data);
    static char *args[] = {"commandos", "--game", "/app0/game", "--rebased", "/app0/rebased", "--data", data,
                           "--fullscreen", NULL};
    return (void *)(intptr_t)__real_main(8, args);
}

int __wrap_main(int argc, char **argv)
{
    (void)argc, (void)argv;
    if (!writable(g_data)) { snprintf(g_data, sizeof g_data, FALLBACK); mkdir(g_data, 0777); }
    char log[300], prev[300];
    snprintf(log, sizeof log, "%s/commandos.log", g_data);
    snprintf(prev, sizeof prev, "%s/commandos.prev.log", g_data);
    rename(log, prev);
    /* a title's stderr is not a descriptor to dup2 onto: the streams are reopened on the file */
    if (freopen(log, "a", stderr)) setvbuf(stderr, NULL, _IOLBF, 0);
    if (freopen(log, "a", stdout)) setvbuf(stdout, NULL, _IOLBF, 0);
    time_t now = time(NULL);
    fprintf(stderr, "[ps5] " GAME_TITLE " starting, %s", ctime(&now));
    fprintf(stderr, "[ps5] data %s, main at %p\n", g_data, (void *)&__wrap_main);
    struct stat st;
    fprintf(stderr, "[ps5] /app0/game/" GAME_EXE " %s\n", stat("/app0/game/" GAME_EXE, &st) ? "MISSING" : "present");

    /* SDL has no window system or sound server here: its dummy drivers, with frames and sound routed by the patch */
    SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
    SDL_SetHint(SDL_HINT_AUDIODRIVER, "dummy");
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    setenv("HLE_PACETRACE", "1", 0);   /* the game's pacing in the log every 5 s, while the port is new */

    /* the recompiled game runs on its caller's stack and needs a large one (64 MiB, as the Mac build links) */
    pthread_attr_t attr;
    pthread_t t;
    void *ret = NULL;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 64u << 20);
    int rc = pthread_create(&t, &attr, game_thread, NULL);
    if (rc) { fprintf(stderr, "[ps5] no game thread: %d\n", rc); leave(1); }
    pthread_join(t, &ret);
    leave((int)(intptr_t)ret);
    return 0;
}
