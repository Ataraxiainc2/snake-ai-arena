// The Snake ROM's game outside EmuGaMind, as ISSAGAMDROID runs it: a host with plain-file downloads, frames paced at
// the game's rate, a scripted pad, and chosen frames written as pictures (PPM) to check the screens. Built for the PC
// and for the phone (run over adb, with the phone's real heat and battery) to measure the budget and the frame time
// there (whole board and follow camera apart).
//
//   game_harness <rom dir> <work dir> [snakes] [humans] [seconds of play]
//
// No AI model by default (the game must say nothing about AI); HARNESS_AI="some text" stands for a player's model
// that answers that text two seconds after it is asked (no model is called), and the menu's X asks it.
//
// The rom dir holds what the ROM unpacks to (game.cfg, tactics/<bundle>, tactics/manifest.json); saves and the cache
// go under the work dir, pictures to <work dir>/frames.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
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

// The player's AI model, made up: ready only with HARNESS_AI; its answer is that text, two seconds after the ask.
std::string aiPromptFile;
std::chrono::steady_clock::time_point aiAskedAt;
int aiReady() { return std::getenv("HARNESS_AI") ? 1 : 0; }
int aiAsk(const char* prompt) {
    if (!aiReady()) return 0;
    aiAskedAt = std::chrono::steady_clock::now();
    if (FILE* f = std::fopen(aiPromptFile.c_str(), "wb")) {
        std::fputs(prompt, f);
        std::fclose(f);
    }
    std::printf("[ai] asked (%zu characters)\n", std::strlen(prompt));
    static int ticket = 0;
    return ++ticket;
}
int aiAnswer(int, char* text, size_t size, char* model, size_t modelSize) {
    if (std::chrono::steady_clock::now() - aiAskedAt < std::chrono::seconds(2)) return 0;
    std::snprintf(text, size, "%s", std::getenv("HARNESS_AI"));
    std::snprintf(model, modelSize, "%s", "Harness · fake answer");
    return int(std::strlen(text));
}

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
    if (std::getenv("HARNESS_TPS")) s.set("turns_per_second", double(std::atoi(std::getenv("HARNESS_TPS"))));
    if (std::getenv("HARNESS_DQN_ONLY")) s.set("dqn_only", true);
    if (std::getenv("HARNESS_FOOD")) s.set("food", double(std::atoi(std::getenv("HARNESS_FOOD"))));
    // HARNESS_TOUCH: whether touching another snake kills (0 never, 1 auto, 2 from 300 points)
    if (std::getenv("HARNESS_TOUCH")) s.set("touch", double(std::atoi(std::getenv("HARNESS_TOUCH"))));
    if (std::getenv("HARNESS_COMEBACK")) s.set("comeback", double(std::atoi(std::getenv("HARNESS_COMEBACK"))));
    // HARNESS_EXACT=N: the setup's exact count, N snakes
    if (std::getenv("HARNESS_WALLS_EXACT"))
        s.set("walls_at", -1.0).set("walls_at_exact", double(std::atoi(std::getenv("HARNESS_WALLS_EXACT"))));
    if (std::getenv("HARNESS_EXACT")) s.set("snakes", -1.0).set("snakes_exact", double(std::atoi(std::getenv("HARNESS_EXACT"))));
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
    host.ai_ready = aiReady;
    host.ai_ask = aiAsk;
    host.ai_answer = aiAnswer;
    aiPromptFile = work + "/ai_prompt.txt";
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
    // with a made-up AI, the menu's X asks it and the match goes on; its comment is pictured once it came
    const bool ai = aiReady();
    const int tail = ai ? 4 * fps : 0;
    std::vector<Press> presses = {{play, GD_START}, {end, GD_START}, {end + 20, GD_DOWN}, {end + 40, ai ? GD_X : GD_B},
                                  {end + 70 + tail, GD_START}, {end + 90 + tail, GD_RIGHT}, {end + 110 + tail, GD_A}};
    std::vector<std::pair<int, std::string>> shots = {{5, "setup"}, {play + 2, "preparing"}, {end - 1, "playing"},
                                                      {end + 30, "menu"}, {end + 140 + tail, "final"}};
    if (ai) shots.push_back({end + 40 + 3 * fps, "ai_comment"});
    // HARNESS_SHOT_EVERY=S: a picture every S seconds of play too (to catch an episode's end)
    if (const char* e = std::getenv("HARNESS_SHOT_EVERY"))
        for (int f = play + std::atoi(e) * fps; std::atoi(e) > 0 && f < end; f += std::atoi(e) * fps)
            shots.push_back({f, "t" + std::to_string((f - play) / fps)});
    // the follow camera (X) from half the run until 4 s before the end, timed apart; then Y (the burst, pictured a
    // third of the way in) on the whole board, and X again for the last 2 s ("playing" shows it)
    std::vector<int> xPresses;
    if (humans > 0 && seconds >= 20) {
        xPresses = {play + seconds * fps / 2, end - 4 * fps, end - 2 * fps};
        for (int x : xPresses) presses.push_back({x, GD_X});
        presses.push_back({end - 3 * fps, GD_Y});
        shots.push_back({end - 3 * fps - 1, "board"});
        shots.push_back({end - 3 * fps + 12, "burst"});
        shots.push_back({xPresses[0] + 2 * fps, "follow"});
        // and the next frames one by one: how far the follow camera moves the board each frame
        for (int k = 1; k <= 8; k++) shots.push_back({xPresses[0] + 2 * fps + k, "follow_" + std::to_string(k)});
    }
    for (int k = 1; k < seconds / 5; k++) shots.push_back({play + k * 5 * fps, "play_" + std::to_string(k * 5) + "s"});
    // RT shows the live standings a quarter of the way in (pictured a second later) and hides them a second after that
    if (seconds >= 8) {
        const int rt = play + seconds * fps / 4;
        presses.push_back({rt, GD_RT});
        presses.push_back({rt + 2 * fps, GD_RT});
        shots.push_back({rt + fps, "standings"});
    }
    // HARNESS_KEYBOARD=1: before the match, the name keyboard: Names, then A (capital by itself), right, A (small),
    // X (Shift), right, A (capital), pictured; Start keeps the name ("setup_named")
    if (std::getenv("HARNESS_KEYBOARD")) {
        for (auto [frame, button] : std::vector<std::pair<int, uint32_t>>{
                 {20, GD_UP}, {30, GD_A}, {40, GD_A}, {50, GD_RIGHT}, {60, GD_A}, {70, GD_X}, {80, GD_RIGHT}, {90, GD_A}, {110, GD_START}})
            presses.push_back({frame, button});
        shots.push_back({100, "keyboard"});
        shots.push_back({120, "setup_named"});
    }
    // HARNESS_TYPE=N (with an exact row): N rows down (2: the Snakes row), A, then right (+1) and up (+10), pictured
    // while typing ("typing"), A keeps it ("typed")
    if (std::getenv("HARNESS_TYPE")) {
        int downs = std::max(1, std::atoi(std::getenv("HARNESS_TYPE")));
        for (int i = 0; i < downs; i++) presses.push_back({4 + i * 2, GD_DOWN});
        for (auto [frame, button] : std::vector<std::pair<int, uint32_t>>{{40, GD_A}, {50, GD_RIGHT}, {60, GD_UP}, {80, GD_A}})
            presses.push_back({frame, button});
        shots.push_back({70, "typing"});
        shots.push_back({90, "typed"});
    }
    gd_input in{};
    auto next = std::chrono::steady_clock::now();
    // each match frame's time (the game's frame call: drawing and the turns' bookkeeping), whole board and follow apart
    std::vector<double> frameMs[2];
    bool following = false;
    // HARNESS_STATE=1: a save state a third of the way into the match, loaded back two thirds in (pictured both times:
    // the restored board is the saved one), and a damaged state refused
    const bool stateTest = std::getenv("HARNESS_STATE") && std::string(std::getenv("HARNESS_STATE")) == "1";
    const int saveAt = play + seconds * fps / 3, loadAt = play + 2 * seconds * fps / 3;
    std::vector<uint8_t> state;
    int savedFrame = -1;
    for (int frame = 0; frame <= end + 150 + tail; frame++) {
        if (stateTest && frame >= saveAt && savedFrame < 0 && frame < loadAt) {
            // a save can wait a frame or two (the pause between episodes): retry until it is taken
            size_t n = g->state_size(game);
            if (n > 0) {
                state.resize(n);
                size_t written = g->save_state(game, state.data(), n);
                if (written == n) {
                    savedFrame = frame;
                    writePpm(frames + "/state_saved.ppm", px, g->width, g->height);
                    std::printf("state: %zu bytes saved at frame %d\n", n, frame);
                }
            }
        }
        if (stateTest && frame == loadAt) {
            uint8_t junk[16] = {1, 2, 3};
            int refused = g->load_state(game, junk, sizeof junk);
            int loaded = savedFrame >= 0 ? g->load_state(game, state.data(), state.size()) : 0;
            std::printf("state: damaged one %s; saved one %s at frame %d\n", refused ? "LOADED (wrong)" : "refused",
                        loaded ? "loaded" : "NOT LOADED", frame);
        }
        in.buttons[0] = 0;
        for (auto& p : presses)
            if (p.frame == frame) in.buttons[0] = p.buttons;
        if (std::find(xPresses.begin(), xPresses.end(), frame) != xPresses.end()) following = !following;
        // the player steers in a slow square so the snake lives a while
        if (frame > play && frame < end && humans > 0) in.buttons[0] |= (frame / 45) % 4 == 0 ? GD_UP : (frame / 45) % 4 == 1 ? GD_RIGHT
                                                                        : (frame / 45) % 4 == 2 ? GD_DOWN : GD_LEFT;
        const auto t0 = std::chrono::steady_clock::now();
        g->frame(game, &in, &f);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (frame > play + 5 * fps && frame < end) frameMs[following].push_back(ms);
        if (stateTest && (frame == loadAt + 1 || frame == loadAt + 3 * fps))
            writePpm(frames + (frame == loadAt + 1 ? "/state_loaded.ppm" : "/state_after.ppm"), px, g->width, g->height);
        for (auto& s2 : shots)
            if (s2.first == frame) writePpm(frames + "/" + s2.second + ".ppm", px, g->width, g->height);
        next += std::chrono::microseconds(1000000 / fps);
        std::this_thread::sleep_until(next);
    }
    g->destroy(game);
    if (stateTest && savedFrame >= 0) {
        // EmuGaMind's "continue": the state goes into a game just opened, before its first frame
        void* fresh = g->create(&host);
        int loaded = fresh ? g->load_state(fresh, state.data(), state.size()) : 0;
        gd_input none{};
        for (int frame = 0; fresh && frame < 8 * fps; frame++) {
            g->frame(fresh, &none, &f);
            std::this_thread::sleep_for(std::chrono::microseconds(1000000 / fps));
        }
        writePpm(frames + "/state_fresh.ppm", px, g->width, g->height);
        std::printf("state: into a game just opened %s\n", loaded ? "loaded" : "NOT LOADED");
        if (fresh) g->destroy(fresh);
    }
    const char* view[2] = {"whole board", "follow camera"};
    for (int k = 0; k < 2; k++) {
        auto& v = frameMs[k];
        if (v.empty()) continue;
        std::sort(v.begin(), v.end());
        double sum = 0;
        for (double x : v) sum += x;
        std::printf("frame time, %s: %zu frames, average %.2f ms, 99th percentile %.2f ms, slowest %.2f ms (a frame "
                    "every %.1f ms at %d fps)\n",
                    view[k], v.size(), sum / double(v.size()), v[v.size() * 99 / 100], v.back(), 1000.0 / fps, fps);
    }
    std::printf("done: pictures in %s\n", frames.c_str());
    return 0;
}
