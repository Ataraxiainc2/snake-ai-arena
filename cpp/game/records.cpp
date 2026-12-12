#include "records.h"

#include <algorithm>
#include <ctime>

#include "canvas.h"
#include "rules.h"
#include "text.h"

namespace game {

const std::vector<int> Settings::SNAKE_CHOICES{0, 10, 20, 50, 100, 200};
const std::vector<int> Settings::SPEED_CHOICES{5, 10, 15, 20, 30, EXACT};
const std::vector<int> Settings::SELF_CHOICES{AUTO_RULE, 50, 100, 200, sbr::Rules::NEVER, EXACT};
const std::vector<int> Settings::WALL_CHOICES{AUTO_RULE, 100, 200, 400, sbr::Rules::NEVER, EXACT};
const std::vector<int> Settings::WARNING_CHOICES{AUTO_RULE, 0, 300, 600, 1200, EXACT};
const std::vector<int> Settings::STARVATION_CHOICES{AUTO_RULE, 750, 1500, 3000, EXACT};

namespace {
int pick(int v, int exact, int automatic) { return v == Settings::EXACT ? exact : v == Settings::AUTO_RULE ? automatic : v; }
int choice(int v, const std::vector<int>& choices, int fallback) {
    return std::find(choices.begin(), choices.end(), v) != choices.end() ? v : fallback;
}
}  // namespace

Settings::Rules Settings::rulesFor(int w, int h, int count) const {
    Rules r;
    r.foods = food == EXACT_FOOD ? std::clamp(exactFood, 1, w * h / 4)
                                 : std::max(MIN_FOODS, int(std::nearbyint(count * foodPerSnake(food))));
    // Automatic: the original game's 100 and 200. Tried on the phone's 388 snakes (4 seeds of 30,000 turns), they
    // ranked the tactics the most alike from seed to seed (0.62); half the board's width and its width (200, 390)
    // the least (0.42), 50 and 100 in between (0.53).
    r.selfAt = pick(selfAt, exactSelfAt, sbr::Rules::SELF_COLLISION);
    r.wallsAt = pick(wallsAt, exactWallsAt, sbr::Rules::WALL_COLLISION);
    r.rivalsAt = rivalsKillAt(w, h, count);
    r.warning = pick(warning, exactWarning, sbr::Rules::RULE_WARNING_TURNS);
    r.starvation = pick(starvation, exactStarvation, sbr::Rules::STARVATION_TURNS);
    return r;
}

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

int Settings::rivalsKillAt(int w, int h, int count) const {
    if (touch == TOUCH_300) return sbr::Rules::ENEMY_COLLISION;
    if (touch == TOUCH_EXACT) return exactTouch;
    if (touch != TOUCH_AUTO || count <= 0) return sbr::Rules::NEVER;
    // The original game gives each snake about 675 cells (26 snakes on 195 x 90) and the rule from 300 points. With
    // that room the rule is the original; tighter, it waits for longer snakes (only the leaders carry it); crowded,
    // a snake cannot get round the others and the rule never applies.
    int room = w * h / count;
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
    s.exactTouch = std::clamp(int(j.num("touch_exact", s.exactTouch)), 1, MAX_TYPED);
    s.comeback = std::clamp(int(j.num("comeback", BACK_ALWAYS)), 0, COMEBACKS - 1);
    s.speed = choice(int(j.num("turns_per_second", 15)), SPEED_CHOICES, 15);
    s.exactSpeed = std::clamp(int(j.num("speed_exact", s.exactSpeed)), 1, MAX_SPEED);
    s.food = std::clamp(int(j.num("food", NORMAL)), 0, FOODS - 1);
    s.exactFood = std::clamp(int(j.num("food_exact", s.exactFood)), 1, MAX_TYPED);
    s.selfAt = choice(int(j.num("self_at", AUTO_RULE)), SELF_CHOICES, AUTO_RULE);
    s.exactSelfAt = std::clamp(int(j.num("self_at_exact", s.exactSelfAt)), 1, MAX_TYPED);
    s.wallsAt = choice(int(j.num("walls_at", AUTO_RULE)), WALL_CHOICES, AUTO_RULE);
    s.exactWallsAt = std::clamp(int(j.num("walls_at_exact", s.exactWallsAt)), 1, MAX_TYPED);
    s.warning = choice(int(j.num("warning", AUTO_RULE)), WARNING_CHOICES, AUTO_RULE);
    s.exactWarning = std::clamp(int(j.num("warning_exact", s.exactWarning)), 0, MAX_TYPED);
    s.starvation = choice(int(j.num("starvation", AUTO_RULE)), STARVATION_CHOICES, AUTO_RULE);
    s.exactStarvation = std::clamp(int(j.num("starvation_exact", s.exactStarvation)), MIN_STARVATION, MAX_TYPED);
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
    j.set("dqn_only", dqnOnly).set("touch", double(touch)).set("touch_exact", double(exactTouch)).set("comeback", double(comeback));
    j.set("turns_per_second", double(speed)).set("speed_exact", double(exactSpeed)).set("food", double(food)).set("food_exact", double(exactFood));
    j.set("self_at", double(selfAt)).set("self_at_exact", double(exactSelfAt)).set("walls_at", double(wallsAt)).set("walls_at_exact", double(exactWallsAt));
    j.set("warning", double(warning)).set("warning_exact", double(exactWarning)).set("starvation", double(starvation)).set("starvation_exact", double(exactStarvation));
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
