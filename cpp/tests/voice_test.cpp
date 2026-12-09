// What the game says aloud and what it asks the player's AI, checked on the PC:
// - every line the voice can read (rule changes, deaths, records, each report, every fact), in Spanish, English and
//   Portuguese, with numbers as large as a long match makes them: none may hold a run of more than 4 digits, an ISO
//   date, an underscore or the screen's symbols (· | %);
// - the AI comment without a model (nothing asked) and with one whose answer is made up here (no model is called).
#include <cstdio>
#include <filesystem>
#include <regex>
#include <string>
#include <vector>

#include "commentary.h"
#include "records.h"
#include "text.h"
#include "watch.h"

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what.c_str());
        failures++;
    }
}

void heard(const std::string& line) {
    static const std::regex digits("[0-9]{5,}"), iso("[0-9]{4}-[0-9]{2}-[0-9]{2}");
    std::printf("  %s\n", line.c_str());
    check(!std::regex_search(line, digits), "more than 4 digits in a row: " + line);
    check(!std::regex_search(line, iso), "an ISO date: " + line);
    for (const char* bad : {"_", "·", "|", "%"}) check(line.find(bad) == std::string::npos, std::string("'") + bad + "' in: " + line);
}

// The fake console's AI: off, or a model that answers the second time it is asked for the answer.
bool aiOn = false;
int polls = 0;
std::string asked;
int aiReady() { return aiOn ? 1 : 0; }
int aiAsk(const char* prompt) {
    if (!aiOn) return 0;
    asked = prompt;
    polls = 0;
    return 7;
}
int aiAnswer(int ticket, char* text, size_t size, char* model, size_t modelSize) {
    if (ticket != 7) return -1;
    if (++polls < 2) return 0;
    std::snprintf(text, size, "%s", "Un comentario inventado para la prueba.");
    std::snprintf(model, modelSize, "%s", "Test · fake-model");
    return 1;
}

}  // namespace

int main() {
    using namespace game;
    const std::string work = (std::filesystem::temp_directory_path() / "sbr_voice_test").string();
    std::filesystem::create_directories(work);
    for (const char* code : {"es", "en", "pt"}) {
        setLang(code);
        std::printf("[%s]\n", code);
        sbr::ArenaConfig cfg;
        cfg.width = 60;
        cfg.height = 30;
        cfg.snakes = 8;
        cfg.humans = 1;
        cfg.foods = 1;
        sbr::Arena a(cfg, {}, nullptr);
        const char* tactics[] = {"Anthropic-Claude_Opus_5.5_High_IAN", "IFM-K2_Horizon_375B_A23B", "Alibaba-Qwen3.8_Flash",
                                 "Microsoft-MAI-Code-1.1-Flash"};
        for (int i = 0; i < 4; i++) {
            a.snakes[size_t(i + 1)]->name = tactics[i];
            a.snakes[size_t(i + 1)]->kind = sbr::Kind::TACTIC;
        }
        a.snakes.back()->name = "Philosopher_184";  // a learner past the philosophers' list (a writer on screen)
        for (auto& s : a.snakes) {
            s->score = 1267 + s->id;
            s->episodeBest = 54321;
            s->maxScore = 1267698;
            s->foodsEaten = 98765;
            s->epsilon = 0.05;
        }
        a.foods.assign(23456, 0);
        sbr::Brain brain(1);
        brain.size = 1267698;
        Players players(work + "/players.json");
        players.startGame({"Dan"});
        players.update("Dan", 1267698, 1, 98765, true);
        std::vector<uint32_t> colors(a.snakes.size(), 0xFFFFFF);
        WatchContext ctx;
        ctx.arena = &a;
        ctx.brain = &brain;
        ctx.players = &players;
        ctx.colors = &colors;
        ctx.nameOf = [](const sbr::Snake& s) {
            return s.kind == sbr::Kind::HUMAN ? std::string("Dan") : s.kind == sbr::Kind::DQN ? "DQN " + writer(s.name) : s.name;
        };
        ctx.playerName = [](int) { return std::string("Dan"); };
        ctx.humans = 1;
        Watch w(ctx);
        // the player's own events are always read; then one of each for a rival
        std::vector<sbr::GameEvent> events;
        for (int who : {0, 1})
            for (auto& e : std::vector<std::pair<std::string, std::string>>{{"warn100", ""}, {"rule100", ""}, {"walls", ""},
                                                                          {"rivals", ""}, {"ten", "12345"}, {"died", "self"},
                                                                          {"died", "wall"}, {"died", "starvation"},
                                                                          {"died", std::string("collision with ") + tactics[0]}}) {
                events.push_back(sbr::GameEvent{who, e.first, e.second});
                w.take(events, 1000);
                for (std::string t; !(t = w.nextToSpeak(1000)).empty();) heard(t);
            }
        w.reportAll(2000, heard);
        // a date aloud: today and yesterday in words, another day with its month's name
        {
            ForVoice ear;
            check(day(today()) == tr("hoy", "today", "hoje"), "today aloud: " + day(today()));
            check(day("2025-03-14") == tr("14 de marzo de 2025", "March 14, 2025", "14 de março de 2025"), "a date aloud: " + day("2025-03-14"));
            heard(day("2025-03-14"));
        }
    }

    // the AI comment: nothing without a model; with one, the prompt and the (made up) answer
    setLang("es");
    gd_host host{};
    host.ai_ready = aiReady;
    host.ai_ask = aiAsk;
    host.ai_answer = aiAnswer;
    Snapshot snap;
    snap.snakes = 400;
    snap.episode = 3;
    snap.tactics = 19;
    snap.humans.resize(1);
    sbr::Standings::Row top{};
    top.place = 1;
    top.snake = 5;
    top.name = "Anthropic-Claude_Opus_5.5_High_IAN";
    top.episode = 274;
    top.best = 274;
    sbr::Standings::Row me{};
    me.place = 37;
    me.snake = 0;
    me.name = "Dan";
    me.episode = 23;
    me.best = 120;
    me.deaths = 1;
    me.wall = 1;
    snap.standings = {top, me};
    Commentary off(&host);
    check(!off.available() && !off.ask(snap, true), "no model: nothing is asked");
    aiOn = true;
    Commentary on(&host);
    check(on.available() && on.ask(snap, true) && on.waiting(), "a model: the comment is asked");
    check(asked.find("Claude Opus 5.5 High IAN") != std::string::npos && asked.find("place 37: Dan") != std::string::npos &&
              asked.find("Latin American Spanish") != std::string::npos && asked.find("died 1 time ") != std::string::npos,
          "the prompt carries the episode: " + asked);
    std::string text, model;
    bool failed = true;
    on.poll();
    check(on.waiting() && !on.take(text, model, failed), "the answer is still coming");
    on.poll();
    check(!on.waiting() && on.take(text, model, failed) && !failed && text == "Un comentario inventado para la prueba." &&
              model == "Test · fake-model",
          "the answer arrives once");
    check(!on.take(text, model, failed), "and only once");
    std::printf("prompt (%zu characters):\n%s\n", asked.size(), asked.c_str());
    std::filesystem::remove_all(work);
    std::printf(failures ? "%d FAILED\n" : "voice and AI comment ok\n", failures);
    return failures ? 1 : 0;
}
