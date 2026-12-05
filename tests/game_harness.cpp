// The Snake ROM's game outside EmuGaMind, as ISSAGAMDROID runs it: a host with plain-file downloads, frames paced at
// 30 a second, a scripted pad, and chosen frames written as pictures (PPM) to check the screens. Built for the PC and
// for the phone (run over adb, with the phone's real heat and battery) to measure the budget there.
//
//   game_harness <rom dir> <work dir> [snakes] [humans] [seconds of play]
//
// The rom dir holds what the ROM unpacks to (game.cfg, tactics/<bundle>, tactics/manifest.json); saves and the cache
// go under the work dir, pictures to <work dir>/frames.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "gamdroid.h"
#ifdef __ANDROID__
#include <android/thermal.h>
#endif
#include "json.h"

extern "C" const gd_game* gamdroid_game(void);

namespace fs = std::filesystem;

namespace {

void logLine(const char* t) { std::printf("[game] %s\n", t); }
void notice(const char* t, unsigned) { std::printf("[notice] %s\n", t); }

// A download is a copy: an absolute path or file:// (no network on the PC test).
int fetch(const char* url, const char* path) {
    std::string u = url;
    if (u.rfind("file://", 0) == 0) u = u.substr(7);
    std::error_code ec;
    fs::copy_file(u, path, fs::copy_options::overwrite_existing, ec);
    static int ticket = 0;
    ticket += 2;
    return ec ? ticket + 1 : ticket;  // odd: failed
}
int fetchStatus(int ticket) { return ticket % 2 ? -1 : 1; }
#ifdef __ANDROID__
// On the phone (adb shell): the real heat, and the battery from the kernel's files, which the shell may read.
AThermalManager* thermalManager() {
    static AThermalManager* m = AThermal_acquireManager();
    return m;
}
int thermal() { return thermalManager() ? int(AThermal_getCurrentThermalStatus(thermalManager())) : -1; }
float headroom(int seconds) { return thermalManager() ? AThermal_getThermalHeadroom(thermalManager(), seconds) : -1.0f; }
int readNumber(const char* path) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return -1;
    int v = -1;
    if (std::fscanf(f, "%d", &v) != 1) v = -1;
    std::fclose(f);
    return v;
}
int battery(int* charging) {
    char s[32] = {};
    if (FILE* f = std::fopen("/sys/class/power_supply/battery/status", "rb")) {
        if (!std::fgets(s, sizeof s, f)) s[0] = 0;
        std::fclose(f);
    }
    *charging = std::string(s).rfind("Discharging", 0) != 0;
    return readNumber("/sys/class/power_supply/battery/capacity");
}
#else
int thermal() { return std::getenv("HARNESS_THERMAL") ? std::atoi(std::getenv("HARNESS_THERMAL")) : 0; }
float headroom(int) { return 0.3f; }
int battery(int* charging) {
    *charging = 1;
    return 80;
}
#endif

// The voice: each line printed; it is free again at once (the game still waits a second between lines).
int speak(const char* t) {
    std::printf("[voice] %s\n", t);
    return 1;
}
int speaking() { return 0; }

void writePpm(const std::string& file, const std::vector<uint32_t>& px, int w, int h) {
    FILE* f = std::fopen(file.c_str(), "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    std::vector<unsigned char> row(size_t(w) * 3);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t c = px[size_t(y) * size_t(w) + size_t(x)];
            row[size_t(x) * 3] = (c >> 16) & 0xFF;
            row[size_t(x) * 3 + 1] = (c >> 8) & 0xFF;
            row[size_t(x) * 3 + 2] = c & 0xFF;
        }
        std::fwrite(row.data(), 1, row.size(), f);
    }
    std::fclose(f);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: game_harness <rom dir> <work dir> [snakes] [humans] [seconds]\n");
        return 2;
    }
    std::string romDir = argv[1], work = argv[2];
    int snakes = argc > 3 ? std::atoi(argv[3]) : 0;
    int humans = argc > 4 ? std::atoi(argv[4]) : 1;
    int seconds = argc > 5 ? std::atoi(argv[5]) : 20;
    std::string saves = work + "/saves", cache = work + "/cache", frames = work + "/frames";
    for (auto& d : {saves, cache, frames}) fs::create_directories(d);
    // the setup this run plays
    game::Json s = game::Json::object();
    s.set("humans", double(humans)).set("snakes", double(snakes)).set("turns_per_second", 15.0);
    game::writeFile(saves + "/settings.json", s.dump());

    const gd_game* g = gamdroid_game();
    gd_host host{};
    host.abi = GAMDROID_ABI;
    host.rom_dir = romDir.c_str();
    host.save_dir = saves.c_str();
    host.cache_dir = cache.c_str();
    host.lang = std::getenv("HARNESS_LANG") ? std::getenv("HARNESS_LANG") : "es";
    host.cpu_cores = int(std::thread::hardware_concurrency());
    host.log = logLine;
    host.notice = notice;
    host.fetch = fetch;
    host.fetch_status = fetchStatus;
    host.thermal_status = thermal;
    host.thermal_headroom = headroom;
    host.battery = battery;
    host.speak = speak;
    host.speaking = speaking;
    void* game = g->create(&host);
    if (!game) return 1;
    std::vector<uint32_t> px(size_t(g->width) * size_t(g->height));
    gd_frame f{px.data(), g->width, g->height, size_t(g->width) * 4};

    // the script: frame number -> buttons pressed on pad 0 that frame, and frames to keep as pictures
    struct Press {
        int frame;
        uint32_t buttons;
    };
    int fps = int(g->fps);
    int play = 10 * fps;  // the match starts at frame 10
    int end = play + seconds * fps;
    std::vector<Press> presses = {{play, GD_START}, {end, GD_START}, {end + 20, GD_DOWN}, {end + 40, GD_B},
                                  {end + 70, GD_START}, {end + 90, GD_RIGHT}, {end + 110, GD_A}};
    std::vector<std::pair<int, std::string>> shots = {
        {5, "setup"}, {play + 2, "preparing"}, {end - 1, "playing"}, {end + 30, "menu"}, {end + 140, "final"}};
    if (humans > 0 && seconds >= 20) {
        // 3 s before the end Y (the "where am I" burst, pictured a third of the way in), then X (the follow camera
        // for the last 2 s: "playing" shows it)
        presses.push_back({end - 3 * fps, GD_Y});
        presses.push_back({end - 2 * fps, GD_X});
        shots.push_back({end - 3 * fps - 1, "board"});
        shots.push_back({end - 3 * fps + 12, "burst"});
    }
    for (int k = 1; k < seconds / 5; k++) shots.push_back({play + k * 5 * fps, "play_" + std::to_string(k * 5) + "s"});
    gd_input in{};
    auto next = std::chrono::steady_clock::now();
    for (int frame = 0; frame <= end + 150; frame++) {
        in.buttons[0] = 0;
        for (auto& p : presses)
            if (p.frame == frame) in.buttons[0] = p.buttons;
        // the player steers in a slow square so the snake lives a while
        if (frame > play && frame < end && humans > 0) in.buttons[0] |= (frame / 45) % 4 == 0 ? GD_UP : (frame / 45) % 4 == 1 ? GD_RIGHT
                                                                        : (frame / 45) % 4 == 2 ? GD_DOWN : GD_LEFT;
        g->frame(game, &in, &f);
        for (auto& s2 : shots)
            if (s2.first == frame) writePpm(frames + "/" + s2.second + ".ppm", px, g->width, g->height);
        next += std::chrono::microseconds(1000000 / fps);
        std::this_thread::sleep_until(next);
    }
    g->destroy(game);
    std::printf("done: pictures in %s\n", frames.c_str());
    return 0;
}
