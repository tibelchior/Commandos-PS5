// Sound and the splash screen: SDL's dummy audio driver (ps5/patches/sdl2) hands every mixed block to ut_ps5_audio_play.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstdarg>
#include <cstring>
#include <ctime>
#include <string>

#include <pthread.h>
#include <unistd.h>


extern "C" {
int sceSystemServiceHideSplashScreen(void);
int sceUserServiceInitialize(const void *params);
int sceUserServiceGetInitialUser(int32_t *user_id);
int scePadInit(void);
int scePadOpen(int32_t user_id, int32_t port_type, int32_t index, const void *params);
int scePadGetHandle(int32_t user_id, int32_t port_type, int32_t index);
int scePadRead(int32_t handle, void *samples, int32_t capacity);
int sceAudioOutInit(void);
int sceAudioOutOpen(int32_t user, int32_t type, int32_t index, uint32_t grain, uint32_t rate, uint32_t format);
int sceAudioOutOutput(int32_t port, const void *samples);
int sceKernelUsleep(uint32_t microseconds);
const char *ut_ps5_data_dir(void);
}

namespace {


// Everything goes to commandos.log while the port is brought up on hardware (create data/quiet to keep problems only).
bool log_wanted(const char *text) {
    static const bool quiet = std::getenv("COMMANDOS_QUIET") != nullptr;
    if (!quiet) return true;
    for (const char *word : {"fail", "no ", "missing", "disabled", "error", "software renderer"})
        if (std::strstr(text, word)) return true;
    return false;
}

void note(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void note(const char *fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (!log_wanted(line)) return;
    std::fprintf(stderr, "[ps5-io] %s\n", line);
}

// ---- sound
constexpr int kGrain = 256;
constexpr int kAudioAlreadyInitialised = int(0x8026000e);
int32_t g_port = -1;
int g_peak = 0, g_blocks = 0, g_out_errors = 0;
bool g_audio_failed = false;

bool audio_open() {
    if (g_port >= 0) return true;
    if (g_audio_failed) return false;
    const int init = sceAudioOutInit();
    if (init < 0 && init != kAudioAlreadyInitialised) {
        note("sceAudioOutInit failed: 0x%08x", unsigned(init));
        g_audio_failed = true;
        return false;
    }
    const int32_t port = sceAudioOutOpen(0xff, 0, 0, kGrain, 48000, 1);  // system user's main port, S16 stereo
    if (port < 0) {
        note("sceAudioOutOpen failed: 0x%08x", unsigned(port));
        g_audio_failed = true;
        return false;
    }
    g_port = port;
    note("sound output open: 48 kHz stereo, port %d", int(port));
    return true;
}

}  // namespace

// One line in the log, for the SDL patch and the presenter.
extern "C" void ut_ps5_log(const char *text) { note("%s", text); }

// Called by SDL's dummy audio driver for each mixed block; blocks at the console's pace.
extern "C" void ut_ps5_audio_play(const void *frames, int count) {
    if (!audio_open()) {
        sceKernelUsleep(uint32_t(int64_t(count) * 1000000 / 48000));  // keep the game's clock moving
        return;
    }
    alignas(64) static int16_t block[kGrain * 2];
    const int16_t *src = static_cast<const int16_t *>(frames);
    for (int done = 0; done < count; done += kGrain) {
        const int n = count - done < kGrain ? count - done : kGrain;
        std::memcpy(block, src + done * 2, size_t(n) * 4);
        if (n < kGrain) std::memset(block + n * 2, 0, size_t(kGrain - n) * 4);
        for (int i = 0; i < kGrain * 2; i++) {
            const int v = block[i] < 0 ? -block[i] : block[i];
            if (v > g_peak) g_peak = v;
        }
        const int rc = sceAudioOutOutput(g_port, block);
        if (rc < 0) {
            if (g_out_errors++ < 5) note("sceAudioOutOutput failed: 0x%08x", unsigned(rc));
            sceKernelUsleep(5000);
        }
        ++g_blocks;
    }
}

// The shell keeps the launch background over the title's frames until this is called.
extern "C" void ut_ps5_hide_splash(void) {
    static bool done = false;
    if (done) return;
    done = true;
    note("splash dismissed: %d", sceSystemServiceHideSplashScreen());
}

