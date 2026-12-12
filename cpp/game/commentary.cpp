#include "commentary.h"

#include <algorithm>
#include <vector>

#include "rules.h"
#include "text.h"

namespace game {

namespace {

constexpr int TOP = 5;
constexpr size_t MAX_ANSWER = 4096, MAX_MODEL = 160;

std::string kindOf(const Snapshot& s, const sbr::Standings::Row& r) {
    if (r.snake < int(s.humans.size())) return "human player";
    if (s.tactics == 0 || r.name.rfind("DQN ", 0) == 0) return "learning DQN snake";
    return "AI-written tactic";
}

// "A snake dies on <what> from N points", or never.
std::string ruleLine(const char* what, int at) {
    return at >= sbr::Rules::NEVER ? std::string("A snake never dies on ") + what
                                   : std::string("A snake dies on ") + what + " from " + std::to_string(at) + " points";
}

std::string row(const Snapshot& s, const sbr::Standings::Row& r) {
    const bool human = r.snake < int(s.humans.size());
    std::string name = human || r.name.rfind("DQN ", 0) == 0 ? r.name : speakable(r.name);
    std::string line = "place " + std::to_string(r.place) + ": " + name + " (" + kindOf(s, r) + "), " +
                       std::to_string(r.episode) + " points this episode, best ever " + std::to_string(r.best);
    if (r.deaths > 0)
        line += ", died " + std::to_string(r.deaths) + (r.deaths == 1 ? " time" : " times") + " (own body " + std::to_string(r.self) + ", wall " +
                std::to_string(r.wall) + ", other snakes " + std::to_string(r.rival) + ", hunger " + std::to_string(r.hunger) + ")";
    if (!r.killer.empty()) line += ", most often killed by " + speakable(r.killer);
    return line + "\n";
}

}  // namespace

bool Commentary::available() const { return host_ && host_->ai_ready && host_->ai_ready() == 1; }

bool Commentary::ask(const Snapshot& s, bool ended) {
    if (ticket_ > 0 || !available() || !host_->ai_ask || s.standings.empty()) return false;
    ticket_ = host_->ai_ask(prompt(s, ended).c_str());
    return ticket_ > 0;
}

void Commentary::poll() {
    if (ticket_ <= 0 || !host_->ai_answer) return;
    std::vector<char> text(MAX_ANSWER), model(MAX_MODEL);
    const int got = host_->ai_answer(ticket_, text.data(), text.size(), model.data(), model.size());
    if (got == 0) return;
    ticket_ = 0;
    ready_ = true;
    failed_ = got < 0;
    text_ = got > 0 ? text.data() : "";
    model_ = got > 0 ? model.data() : "";
}

bool Commentary::take(std::string& text, std::string& model, bool& failed) {
    if (!ready_) return false;
    ready_ = false;
    text = text_;
    model = model_;
    failed = failed_;
    return true;
}

std::string Commentary::prompt(const Snapshot& s, bool ended) {
    const char* language = lang() == Lang::ES ? "Latin American Spanish" : lang() == Lang::PT ? "Brazilian Portuguese" : "English";
    std::string p = "You comment on Snake Battle Royale for its human players. " + std::to_string(s.snakes) +
                    " snakes share a wrapping grid and score by eating: tactics written by AI models, DQN snakes that learn "
                    "while they play, and " + std::to_string(s.humans.size()) + (s.humans.size() == 1 ? " human player" : " human players") +
                    ". " + ruleLine("its own body", s.selfAt) + "; " + ruleLine("the walls", s.wallsAt) +
                    (s.rivalsKillAt >= sbr::Rules::NEVER ? std::string("; touching another snake never kills in this match")
                                                         : ", from " + std::to_string(s.rivalsKillAt) + " on any snake") +
                    " (each " + std::to_string(s.warningTurns) + " turns after reaching its score).\n\n";
    p += ended ? "Episode " + std::to_string(s.episode) + " has just ended. Its top five:\n"
               : "Episode " + std::to_string(s.episode) + " so far, turn " + std::to_string(s.turn) + ". Its top five:\n";
    for (int i = 0; i < TOP && i < int(s.standings.size()); i++) p += row(s, s.standings[size_t(i)]);
    bool any = false;
    for (size_t i = TOP; i < s.standings.size(); i++) {
        const sbr::Standings::Row& r = s.standings[i];
        if (r.snake >= int(s.humans.size())) continue;
        if (!any) p += "The human players further down:\n";
        any = true;
        p += row(s, r);
    }
    p += "\nIn ";
    p += language;
    p += ", in at most 60 words of plain text that will be read aloud, say what stood out in this episode and give the "
         "human players one concrete tip. No lists, symbols or markdown; write numbers as a person would say them.";
    return p;
}

}  // namespace game
