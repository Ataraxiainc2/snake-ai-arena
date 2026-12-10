#include "records.h"

#include <algorithm>
#include <ctime>

#include "canvas.h"
#include "rules.h"
#include "text.h"

namespace game {

const std::vector<int> Settings::SNAKE_CHOICES{0, 10, 20, 50, 100, 200};
const std::vector<int> Settings::SPEED_CHOICES{5, 10, 15, 20, 30};

void Settings::boardSize(int board, int& w, int& h) {
    // square cells filling the 13:6 picture; AUTO is decided by the snake count
    static const int SIZES[BOARDS][2] = {{0, 0}, {130, 60}, {195, 90}, {260, 120}, {390, 180}};
    w = SIZES[std::clamp(board, 0, BOARDS - 1)][0];
    h = SIZES[std::clamp(board, 0, BOARDS - 1)][1];
}

int Settings::maxSnakes(int board) {
    int w, h;
    boardSize(board == AUTO ? BOARDS - 1 : board, w, h);
    return w - 2;
}

std::vector<int> Settings::snakeChoices(int board) {
    int most = maxSnakes(board);
    std::vector<int> v;
    for (int n : SNAKE_CHOICES)
        if (n < most) v.push_back(n);
    v.push_back(most);
    v.push_back(EXACT);
    return v;
}

void Settings::fitSnakes() {
    exactSnakes = std::clamp(exactSnakes, MIN_EXACT, maxSnakes(board));
    if (snakes == 0 || snakes == EXACT) return;
    int fit = 0;
    for (int n : snakeChoices(board))
        if (n != EXACT && n <= snakes) fit = n;
    snakes = fit;
}

int Settings::rivalsKillAt(int touch, int w, int h, int snakes) {
    if (touch == TOUCH_300) return sbr::Rules::ENEMY_COLLISION;
    if (touch != TOUCH_AUTO || snakes <= 0) return sbr::Rules::NEVER;
    // The original game gives each snake about 675 cells (26 snakes on 195 x 90) and the rule from 300 points. With
    // that room the rule is the original; tighter, it waits for longer snakes (only the leaders carry it); crowded,
    // a snake cannot get round the others and the rule never applies.
    int room = w * h / snakes;
    return room >= 600 ? 300 : room >= 450 ? 400 : room >= 300 ? 500 : sbr::Rules::NEVER;
}

double Settings::foodPerSnake(int food) { return food == SCARCE ? 0.4 : food == PLENTY ? 1.6 : 0.8; }

Settings Settings::load(const std::string& file) {
    bool ok = false;
    Json j = Json::parse(readFile(file), &ok);
    return ok ? fromJson(j) : Settings();
}

Settings Settings::fromJson(const Json& j) {
    Settings s;
    if (j.type != Json::OBJECT) return s;
    s.humans = std::clamp(int(j.num("humans", s.humans)), 0, 4);
    s.board = std::clamp(int(j.num("board", AUTO)), 0, BOARDS - 1);
    // a count the board cannot hold (the 400 of older versions) becomes the most it holds
    s.snakes = std::clamp(int(j.num("snakes", 0)), EXACT, maxSnakes(s.board));
    s.exactSnakes = int(j.num("snakes_exact", s.exactSnakes));
    s.fitSnakes();
    s.dqnOnly = j.flag("dqn_only");
    s.touch = std::clamp(int(j.num("touch", TOUCH_NEVER)), 0, TOUCHES - 1);
    s.comeback = std::clamp(int(j.num("comeback", BACK_ALWAYS)), 0, COMEBACKS - 1);
    int tps = int(j.num("turns_per_second", 15));
    if (std::find(SPEED_CHOICES.begin(), SPEED_CHOICES.end(), tps) != SPEED_CHOICES.end()) s.turnsPerSecond = tps;
    s.food = std::clamp(int(j.num("food", NORMAL)), 0, FOODS - 1);
    s.showRanking = j.flag("ranking_in_game");
    s.voice = j.flag("voice", true);
    s.aiAfterEpisode = j.flag("ai_after_episode", true);
    s.lockedBudget = j.flag("locked_budget");
    s.lockedFuel = std::max(0LL, (long long)j.num("locked_fuel", 0));
    const Json& names = j["names"];
    for (size_t i = 0; i < s.names.size() && names.type == Json::ARRAY && i < names.a.size(); i++)
        s.names[i] = names.a[i].type == Json::STRING ? names.a[i].s : "";
    return s;
}

bool Settings::save(const std::string& file) const { return writeFile(file, toJson().dump()); }

Json Settings::toJson() const {
    Json j = Json::object();
    j.set("humans", double(humans)).set("snakes", double(snakes)).set("snakes_exact", double(exactSnakes)).set("board", double(board));
    j.set("dqn_only", dqnOnly).set("touch", double(touch)).set("comeback", double(comeback)).set("turns_per_second", double(turnsPerSecond)).set("food", double(food));
    j.set("ranking_in_game", showRanking).set("voice", voice).set("ai_after_episode", aiAfterEpisode).set("locked_budget", lockedBudget).set("locked_fuel", double(lockedFuel));
    Json n;
    n.type = Json::ARRAY;
    for (auto& s : names) n.a.push_back(jsonString(s));
    j.set("names", n);
    return j;
}

std::string Settings::nameOf(int i) const {
    std::string typed = i >= 0 && i < int(names.size()) ? names[size_t(i)] : "";
    while (!typed.empty() && typed.back() == ' ') typed.pop_back();
    while (!typed.empty() && typed.front() == ' ') typed.erase(typed.begin());
    if (!typed.empty()) return clip(typed, MAX_NAME);
    if (humans == 1) return tr("Tú", "You", "Você");
    return fmt(tr("Jugador %1", "Player %1", "Jogador %1"), {std::to_string(i + 1)});
}

Players::Players(std::string file) : file_(std::move(file)) {
    bool ok = false;
    Json j = Json::parse(readFile(file_), &ok);
    if (!ok || j.type != Json::OBJECT) return;
    for (auto& [name, o] : j.o) {
        Player p;
        p.name = name;
        p.best = (long long)o.num("best");
        p.bestDay = o.str("best_day");
        p.bestPlace = int(o.num("best_place"));
        p.foods = (long long)o.num("foods");
        p.games = int(o.num("games"));
        p.episodes = int(o.num("episodes"));
        players_.push_back(p);
    }
}

Player& Players::slot(const std::string& name) {
    for (auto& p : players_)
        if (p.name == name) return p;
    Player p;
    p.name = name;
    players_.push_back(p);
    return players_.back();
}

Player Players::of(const std::string& name) const {
    for (auto& p : players_)
        if (p.name == name) return p;
    Player p;
    p.name = name;
    return p;
}

const Player* Players::best() const {
    const Player* b = nullptr;
    for (auto& p : players_)
        if (p.best > 0 && (!b || p.best > b->best)) b = &p;
    return b;
}

void Players::startGame(const std::vector<std::string>& names) {
    for (auto& n : names) slot(n).games++;
    save();
}

void Players::update(const std::string& name, long long score, int place, long long foods, bool episodeEnded) {
    Player& p = slot(name);
    if (score > p.best) {
        p.best = score;
        p.bestDay = today();
    }
    p.bestPlace = p.bestPlace == 0 ? place : std::min(p.bestPlace, place);
    p.foods += foods;
    if (episodeEnded) p.episodes++;
}

bool Players::save() const {
    Json j = Json::object();
    for (auto& p : players_) {
        Json o = Json::object();
        o.set("best", double(p.best)).set("best_day", p.bestDay).set("best_place", double(p.bestPlace));
        o.set("foods", double(p.foods)).set("games", double(p.games)).set("episodes", double(p.episodes));
        j.set(p.name, o);
    }
    return writeFile(file_, j.dump());
}

History::History(std::string file) : file_(std::move(file)) {
    bool ok = false;
    Json j = Json::parse(readFile(file_), &ok);
    if (ok && j.type == Json::ARRAY) matches_ = j.a;
}

void History::add(const Json& match) {
    matches_.insert(matches_.begin(), match);
    if (int(matches_.size()) > KEEP) matches_.resize(KEEP);
}

bool History::save() const {
    Json j;
    j.type = Json::ARRAY;
    j.a = matches_;
    return writeFile(file_, j.dump());
}

namespace {
std::string timeText(const char* format) {
    std::time_t t = std::time(nullptr);
    std::tm local{};
#ifdef _MSC_VER
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char b[32];
    std::strftime(b, sizeof b, format, &local);
    return b;
}
}  // namespace

std::string today() { return timeText("%Y-%m-%d"); }
std::string localTime() { return timeText("%Y-%m-%d %H:%M:%S"); }

}  // namespace game
