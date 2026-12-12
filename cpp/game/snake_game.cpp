// Snake Battle Royale on ISSAGAMDROID: the game module a ROM carries (gamdroid.h). Every screen is drawn here and
// played with the pad alone: the setup, the name keyboard, the match with its messages, the standings in
// the game menu (Start) and the final report. The match itself is match.h; the tactics bundle comes from updates.h;
// the player's own AI model comments an episode through commentary.h.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "canvas.h"
#include "commentary.h"
#include "gamdroid.h"
#include "match.h"
#include "records.h"
#include "text.h"
#include "updates.h"

namespace game {

namespace {

constexpr int W = 1560, H = 720;  // 13:6, the phones' screen; cells of 4/6/8/12 px fill it on every board
constexpr int FPS = 60;  // the display's pace: the board moves 15 turns a second, the follow camera glides
constexpr int64_t GAP_NS = 400'000'000;  // longer between two frames: the console was paused
constexpr int REPEAT_START = FPS * 2 / 5, REPEAT_EVERY = FPS * 2 / 15;  // a held direction repeats after 0.4 s
constexpr int STICK = 16000;

constexpr uint32_t BG = 0x0E1216, PANEL = 0x000000, WHITE = 0xFFFFFF, DIM = 0x90A4AE, ACCENT = 0x00C846,
                   GOLD = 0xFFD54F, RED = 0xFF5252, SELECT = 0x1E3A2A, BUDGET_COLOR = 0xB0BEC5;

enum Screen { SETUP, KEYBOARD, MATCH, MENU, FINAL };

enum Row { PLAYERS, SNAKES, BOARD, RIVALS, FOOD, SPEED, COMEBACK, BODY, WALLS, TOUCH, WARNING, STARVATION, BUDGET, VOICE,
           AI, NAMES, PLAY, ROWS };
constexpr int VISIBLE_ROWS = 12;  // the setup's rows on screen at once; the list scrolls with the selection

// Buttons pressed this frame (edges) with auto-repeat on the directions; the stick counts as the d-pad.
struct Pads {
    uint32_t held[GAMDROID_PADS] = {}, pressed[GAMDROID_PADS] = {};
    int repeat[GAMDROID_PADS][4] = {};

    static uint32_t withStick(const gd_input& in, int p) {
        uint32_t b = in.buttons[p];
        if (in.stick_x[p] < -STICK) b |= GD_LEFT;
        if (in.stick_x[p] > STICK) b |= GD_RIGHT;
        if (in.stick_y[p] < -STICK) b |= GD_UP;
        if (in.stick_y[p] > STICK) b |= GD_DOWN;
        return b;
    }

    void read(const gd_input& in) {
        static constexpr uint32_t DIRS[4] = {GD_UP, GD_DOWN, GD_LEFT, GD_RIGHT};
        for (int p = 0; p < GAMDROID_PADS; p++) {
            uint32_t now = withStick(in, p);
            pressed[p] = now & ~held[p];
            for (int d = 0; d < 4; d++) {
                if (now & DIRS[d]) {
                    int r = ++repeat[p][d];
                    if (r > REPEAT_START && (r - REPEAT_START) % REPEAT_EVERY == 0) pressed[p] |= DIRS[d];
                } else {
                    repeat[p][d] = 0;
                }
            }
            held[p] = now;
        }
    }

    // Every pad's presses together: any player can drive the menus.
    uint32_t any() const {
        uint32_t b = 0;
        for (auto p : pressed) b |= p;
        return b;
    }
};

int64_t steadyNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void panel(Canvas& c, int x, int y, int w, int h, int alpha = 200) {
    c.blend(x, y, w, h, PANEL, alpha);
    c.frame(x, y, w, h, 2, 0x37474F);
}

// The name keyboard: letters only, KEY_ROWS rows of up to KEY_COLS, in capitals or small letters (Shift), then a row
// of four wide keys: Shift, space, delete, done.
const char* const UPPER[] = {"ABCDEFGHIJKLM", "NÑOPQRSTUVWXY", "ZÁÉÍÓÚÜÇÃÕ"};
const char* const LOWER[] = {"abcdefghijklm", "nñopqrstuvwxy", "záéíóúüçãõ"};
constexpr int KEY_ROWS = 3, KEY_COLS = 13, KEY_W = 110, KEY_H = 84;
const char* const SHIFT = "shift";
const char* const DELETE = "⌫";
const char* const DONE = "OK";
// The last row's keys: where each starts and how many columns it spans.
constexpr int WIDE_START[4] = {0, 3, 7, 10}, WIDE_SPAN[4] = {3, 4, 3, 3};

struct Game {
    const gd_host* host;
    std::string saveDir;
    Settings settings;
    std::unique_ptr<Updates> updates;
    std::unique_ptr<Match> match;
    Pads pads;
    Screen screen = SETUP;
    int row = PLAY, namePlayer = 0;
    int kbRow = 0, kbCol = 0, kbPlayer = 0;
    bool kbUpper = true;  // capitals: by Shift (until pressed again), or for one letter at a word's start
    bool kbAuto = true;   // kbUpper is the word's first capital, set by the keyboard itself
    // What the match shows over the board, each switched by a shoulder button: LB the buttons' help and the players'
    // points, RB the line of turns, episode, snakes and speed.
    bool showHelp = true, showStatus = true;
    std::string kbText;
    int menuScroll = 0, menuButton = 0;
    bool typing = false;  // the selected row's exact number is being typed
    int typedBefore = 0;  // and what it was, for B
    int setupTop = 0;     // the first setup row on screen
    int finalScroll = 0;
    std::vector<std::pair<std::string, uint32_t>> report;
    int64_t lastFrame = 0;
    int64_t frameNo = 0;     // frames drawn, for what pulses
    bool follow = false;        // X: the camera follows the first player, cells twice the size
    int burst = 0;              // Y: frames left of "where am I" (the others dimmed, a ring closing on the head)
    // The follow camera's centre in board cells (fractions too) and its speed, cells a second: a critically damped
    // spring pulls it toward the first player's head every frame, so the board glides between turns; kept while the
    // player waits to respawn.
    double camX = 0, camY = 0, camVX = 0, camVY = 0;
    bool camSet = false;
    Commentary ai;
    std::string aiText, aiModel, aiSay;  // the comment on screen, its model, and what the voice still has to read
    int64_t aiUntil = 0;                 // frame: the comment leaves the screen
    bool aiFailed = false, wasEnded = false;
    std::string lastMatch;  // one line about the last match, for the setup
    std::string bestPlayer;

    explicit Game(const gd_host* h) : host(h), saveDir(h->save_dir), ai(h) {
        setLang(h->lang ? h->lang : "en");
        settings = Settings::load(saveDir + "/settings.json");
        updates = std::make_unique<Updates>(h);
        readHistory();
    }

    ~Game() { endMatch(false); }

    void readHistory() {
        Players players(saveDir + "/players.json");
        bestPlayer.clear();
        if (const Player* p = players.best())
            bestPlayer = fmt(tr("Mejor jugador humano: %1 · %2 (%3)", "Best human player: %1 · %2 (%3)",
                                "Melhor jogador humano: %1 · %2 (%3)"),
                             {p->name, counted(p->best, POINTS), p->bestDay});
        History h(saveDir + "/games.json");
        lastMatch.clear();
        if (h.matches().empty()) return;
        const Json& m = h.matches().front();
        lastMatch = fmt(tr("Última partida: %1 · %2 · %3 · %4", "Last match: %1 · %2 · %3 · %4", "Última partida: %1 · %2 · %3 · %4"),
                        {m.str("date"), counted((long long)m.num("snakes"), game::SNAKES), counted((long long)m.num("turns"), TURNS),
                         m["budget"].str("text")});
    }

    // ---- setup ----

    std::string value(int r) const {
        const Settings& s = settings;
        switch (r) {
            case PLAYERS:
                return s.humans == 0 ? tr("ninguno (solo mirar)", "none (watch)", "nenhum (só assistir)") : std::to_string(s.humans);
            case SNAKES:
                if (s.snakes == Settings::EXACT) return exact(s.exactSnakes);
                return s.snakes == 0 ? tr("automático", "auto", "automático") : std::to_string(s.snakes);
            case BOARD: {
                if (s.board == Settings::AUTO) return tr("automático", "auto", "automático");
                static const char* const NAMES[3][4] = {{"pequeño", "mediano", "grande", "enorme"},
                                                        {"small", "medium", "large", "huge"},
                                                        {"pequeno", "médio", "grande", "enorme"}};
                int w, h;
                Settings::boardSize(s.board, w, h);
                return std::string(NAMES[int(lang())][s.board - 1]) + " (" + std::to_string(w) + "×" + std::to_string(h) + ")";
            }
            case RIVALS:
                return s.dqnOnly ? tr("solo serpientes DQN", "only DQN snakes", "só cobras DQN")
                                 : tr("modelos de IA y DQN", "AI models and DQN", "modelos de IA e DQN");
            case TOUCH:
                return s.touch == Settings::TOUCH_300     ? killsFrom(300)
                       : s.touch == Settings::TOUCH_EXACT ? exact(s.exactTouch)
                       : s.touch == Settings::TOUCH_AUTO  ? tr("automático (según el espacio)", "auto (by the room)", "automático (pelo espaço)")
                                                          : tr("no mata", "never kills", "não mata");
            case BODY:
                return ruleValue(s.selfAt, s.exactSelfAt, automatic(killsFrom(sbr::Rules::SELF_COLLISION)));
            case WALLS:
                return ruleValue(s.wallsAt, s.exactWallsAt, automatic(killsFrom(sbr::Rules::WALL_COLLISION)));
            case WARNING:
                if (s.warning == Settings::EXACT) return exact(s.exactWarning);
                if (s.warning == Settings::AUTO_RULE) return automatic(counted(sbr::Rules::RULE_WARNING_TURNS, TURNS));
                return s.warning == 0 ? tr("ninguno: aplica al llegar", "none: applies at once", "nenhum: vale ao chegar")
                                      : counted(s.warning, TURNS);
            case STARVATION:
                if (s.starvation == Settings::EXACT) return exact(s.exactStarvation);
                if (s.starvation == Settings::AUTO_RULE) return automatic(counted(sbr::Rules::STARVATION_TURNS, TURNS));
                return counted(s.starvation, TURNS);
            case COMEBACK:
                return s.comeback == Settings::BACK_NEVER
                           ? tr("queda fuera hasta la próxima ronda", "out until the next round", "fica fora até a próxima rodada")
                       : s.comeback == Settings::BACK_AUTO
                           ? tr("automático (vuelve hasta que cae la mitad)", "auto (back until half have fallen)",
                                "automático (volta até cair a metade)")
                           : tr("vuelve a jugar", "plays on", "volta a jogar");
            case SPEED:
                return s.speed == Settings::EXACT ? exact(s.exactSpeed) + "/s" : counted(s.speed, TURNS) + "/s";
            case FOOD:
                return s.food == Settings::SCARCE       ? tr("escasa", "scarce", "escassa")
                       : s.food == Settings::PLENTY     ? tr("abundante", "plenty", "abundante")
                       : s.food == Settings::EXACT_FOOD ? exact(s.exactFood)
                                                        : tr("automática (normal)", "auto (normal)", "automática (normal)");
            case BUDGET:
                return s.lockedBudget ? tr("fijo (torneos)", "fixed (tournaments)", "fixo (torneios)")
                                      : tr("medido en este equipo", "measured on this device", "medido neste aparelho");
            case VOICE: return s.voice ? tr("sí", "yes", "sim") : tr("no", "no", "não");
            case AI:
                return s.aiAfterEpisode ? tr("al final de cada episodio", "at each episode's end", "no fim de cada episódio")
                                        : tr("solo desde el menú (Start)", "only from the menu (Start)", "só pelo menu (Start)");
            case NAMES:
                if (s.humans == 0) return "—";
                return fmt(tr("Jugador %1: %2", "Player %1: %2", "Jogador %1: %2"), {std::to_string(namePlayer + 1), s.nameOf(namePlayer)});
            default: return "";
        }
    }

    static const char* label(int r) {
        switch (r) {
            case PLAYERS: return tr("Jugadores", "Players", "Jogadores");
            case SNAKES: return tr("Serpientes", "Snakes", "Cobras");
            case BOARD: return tr("Tablero", "Board", "Tabuleiro");
            case RIVALS: return tr("Rivales", "Rivals", "Rivais");
            case TOUCH: return tr("Tocar a otra serpiente", "Touching another snake", "Tocar outra cobra");
            case BODY: return tr("Chocar con su cuerpo", "Hitting its own body", "Bater no próprio corpo");
            case WALLS: return tr("Chocar con la pared", "Hitting the wall", "Bater na parede");
            case WARNING: return tr("Aviso antes de cada regla", "Warning before each rule", "Aviso antes de cada regra");
            case STARVATION: return tr("Morir de hambre tras", "Starving after", "Morrer de fome após");
            case COMEBACK: return tr("Después de morir", "After dying", "Depois de morrer");
            case SPEED: return tr("Velocidad", "Speed", "Velocidade");
            case FOOD: return tr("Comida", "Food", "Comida");
            case BUDGET: return tr("Tiempo de pensar", "Thinking budget", "Tempo de pensar");
            case VOICE: return tr("Voz (mensajes leídos)", "Voice (messages read aloud)", "Voz (mensagens lidas)");
            case AI: return tr("Comentario de tu IA", "Your AI's comment", "Comentário da sua IA");
            case NAMES: return tr("Nombres", "Names", "Nomes");
            default: return "";
        }
    }

    static int cycle(int v, const std::vector<int>& choices, int d) {
        auto it = std::find(choices.begin(), choices.end(), v);
        int i = it == choices.end() ? 0 : int(it - choices.begin());
        int n = int(choices.size());
        return choices[size_t((i + d + n) % n)];
    }

    void change(int r, int d) {
        Settings& s = settings;
        switch (r) {
            case PLAYERS:
                s.humans = (s.humans + d + 5) % 5;
                namePlayer = std::min(namePlayer, std::max(0, s.humans - 1));
                break;
            case SNAKES: s.snakes = cycle(s.snakes, Settings::snakeChoices(s.board), d); break;
            case BOARD:
                s.board = (s.board + d + Settings::BOARDS) % Settings::BOARDS;
                s.fitSnakes();
                break;
            case RIVALS: s.dqnOnly = !s.dqnOnly; break;
            case TOUCH: s.touch = (s.touch + d + Settings::TOUCHES) % Settings::TOUCHES; break;
            case COMEBACK: s.comeback = (s.comeback + d + Settings::COMEBACKS) % Settings::COMEBACKS; break;
            case SPEED: s.speed = cycle(s.speed, Settings::SPEED_CHOICES, d); break;
            case FOOD: s.food = (s.food + d + Settings::FOODS) % Settings::FOODS; break;
            case BODY: s.selfAt = cycle(s.selfAt, Settings::SELF_CHOICES, d); break;
            case WALLS: s.wallsAt = cycle(s.wallsAt, Settings::WALL_CHOICES, d); break;
            case WARNING: s.warning = cycle(s.warning, Settings::WARNING_CHOICES, d); break;
            case STARVATION: s.starvation = cycle(s.starvation, Settings::STARVATION_CHOICES, d); break;
            case BUDGET: s.lockedBudget = !s.lockedBudget; break;
            case VOICE: s.voice = !s.voice; break;
            case AI: s.aiAfterEpisode = !s.aiAfterEpisode; break;
            case NAMES:
                if (s.humans > 0) namePlayer = (namePlayer + d + s.humans) % s.humans;
                break;
            default: break;
        }
    }

    void activate(int r) {
        if (r == PLAY) {
            startMatch();
        } else if (Typed t = typed(r); t.value) {
            typing = true;
            typedBefore = *t.value;
        } else if (r == NAMES) {
            if (settings.humans == 0) return;
            kbPlayer = namePlayer;
            kbText = settings.names[size_t(kbPlayer)];
            kbRow = kbCol = 0;
            kbUpper = kbAuto = kbText.empty() || kbText.back() == ' ';
            screen = KEYBOARD;
        } else {
            change(r, 1);
        }
    }

    // The setup's rows on screen: the AI comment's only when the player has a model (nothing about AI otherwise).
    std::vector<int> rows() const {
        std::vector<int> v;
        for (int r = 0; r < ROWS; r++)
            if (r != AI || ai.available()) v.push_back(r);
        return v;
    }
    static int rowY(int position) { return 84 + position * 38; }

    // A row's exact number while "exact" is chosen on it: where it is kept and its range (value null: not typed).
    struct Typed {
        int* value = nullptr;
        int low = 0, high = 0;
    };
    Typed typed(int r) {
        Settings& s = settings;
        switch (r) {
            case SNAKES:
                if (s.snakes == Settings::EXACT) return {&s.exactSnakes, Settings::MIN_EXACT, Settings::maxSnakes(s.board)};
                break;
            case SPEED:
                if (s.speed == Settings::EXACT) return {&s.exactSpeed, 1, Settings::MAX_SPEED};
                break;
            case FOOD:
                if (s.food == Settings::EXACT_FOOD) return {&s.exactFood, 1, Settings::MAX_TYPED};
                break;
            case TOUCH:
                if (s.touch == Settings::TOUCH_EXACT) return {&s.exactTouch, 1, Settings::MAX_TYPED};
                break;
            case BODY:
                if (s.selfAt == Settings::EXACT) return {&s.exactSelfAt, 1, Settings::MAX_TYPED};
                break;
            case WALLS:
                if (s.wallsAt == Settings::EXACT) return {&s.exactWallsAt, 1, Settings::MAX_TYPED};
                break;
            case WARNING:
                if (s.warning == Settings::EXACT) return {&s.exactWarning, 0, Settings::MAX_TYPED};
                break;
            case STARVATION:
                if (s.starvation == Settings::EXACT) return {&s.exactStarvation, Settings::MIN_STARVATION, Settings::MAX_TYPED};
                break;
            default: break;
        }
        return {};
    }

    static std::string automatic(const std::string& what) {
        return fmt(tr("automático (%1)", "auto (%1)", "automático (%1)"), {what});
    }
    static std::string exact(int n) { return fmt(tr("exacto: %1", "exact: %1", "exato: %1"), {std::to_string(n)}); }
    static std::string killsFrom(int score) {
        return fmt(tr("mata desde %1 puntos", "kills from %1 points", "mata a partir de %1 pontos"), {std::to_string(score)});
    }
    // A rule's score on its row: automatic, a score, never, or the exact one.
    static std::string ruleValue(int v, int exactValue, const std::string& automatic) {
        if (v == Settings::EXACT) return exact(exactValue);
        if (v == Settings::AUTO_RULE) return automatic;
        if (v >= sbr::Rules::NEVER) return tr("nunca mata", "never kills", "nunca mata");
        return killsFrom(v);
    }

    // The exact number, typed on its row: ←→ one, ↑↓ ten, LB RB a hundred; A keeps it, B goes back.
    void typeNumber(uint32_t b) {
        Typed t = typed(row);
        if (!t.value) {
            typing = false;
            return;
        }
        int& n = *t.value;
        if (b & GD_LEFT) n -= 1;
        if (b & GD_RIGHT) n += 1;
        if (b & GD_DOWN) n -= 10;
        if (b & GD_UP) n += 10;
        if (b & GD_LB) n -= 100;
        if (b & GD_RB) n += 100;
        n = std::clamp(n, t.low, t.high);
        if (b & GD_B) n = typedBefore;
        if (b & (GD_A | GD_B | GD_START)) typing = false;
    }

    void setupInput() {
        uint32_t b = pads.any();
        if (typing) {
            typeNumber(b);
            return;
        }
        const std::vector<int> shown = rows();
        const int n = int(shown.size());
        int at = int(std::find(shown.begin(), shown.end(), row) - shown.begin());
        if (at == n) at = n - 1;  // the AI row went away
        if (b & GD_UP) at = (at + n - 1) % n;
        if (b & GD_DOWN) at = (at + 1) % n;
        row = shown[size_t(at)];
        if (b & GD_LEFT) change(row, -1);
        if (b & GD_RIGHT) change(row, 1);
        if (b & GD_A) activate(row);
        else if (b & GD_START) startMatch();
    }

    void drawSetup(Canvas& c) {
        c.clear(BG);
        c.text(W / 2, 14, "Snake Battle Royale", ACCENT, Size::TITLE, Align::CENTER);
        const std::vector<int> shown = rows();
        const int count = int(shown.size());
        const int at = int(std::find(shown.begin(), shown.end(), row) - shown.begin());
        if (at < setupTop) setupTop = at;
        if (at >= setupTop + VISIBLE_ROWS) setupTop = at - VISIBLE_ROWS + 1;
        setupTop = std::clamp(setupTop, 0, std::max(0, count - VISIBLE_ROWS));
        if (setupTop > 0) c.text(W / 2, rowY(0) - 30, "↑", DIM, Size::TEXT, Align::CENTER);
        if (setupTop + VISIBLE_ROWS < count) c.text(W / 2, rowY(VISIBLE_ROWS) - 8, "↓", DIM, Size::TEXT, Align::CENTER);
        for (int k = setupTop; k < count && k < setupTop + VISIBLE_ROWS; k++) {
            const int r = shown[size_t(k)], y = rowY(k - setupTop);
            bool sel = r == row;
            if (sel) c.fill(300, y - 3, 960, 35, SELECT);
            if (r == PLAY) {
                c.text(W / 2, y, std::string("▶ ") + tr("Jugar", "Play", "Jogar"), sel ? GOLD : WHITE, Size::LARGE, Align::CENTER);
                continue;
            }
            c.text(640, y, label(r), sel ? WHITE : DIM, Size::LARGE, Align::RIGHT);
            bool off = r == NAMES && settings.humans == 0;
            const bool typedRow = typing && sel;
            std::string v = sel && !off ? "‹ " + value(r) + " ›" : value(r);
            c.text(680, y, v, off ? DIM : typedRow ? ACCENT : sel ? GOLD : WHITE, Size::LARGE);
            if (sel && r == NAMES && !off) c.text(1250, y + 4, tr("A: escribir", "A: type", "A: escrever"), DIM, Size::TEXT);
            if (sel && !typing && typed(r).value)
                c.text(1250, y + 4, tr("A: elegir número", "A: set the number", "A: escolher número"), DIM, Size::TEXT);
        }
        int y = 548;
        c.text(W / 2, y, tr("Tácticas: ", "Tactics: ", "Táticas: ") + updates->status(), DIM, Size::TEXT, Align::CENTER);
        y += 28;
        if (!bestPlayer.empty()) c.text(W / 2, y, bestPlayer, GOLD, Size::TEXT, Align::CENTER);
        y += 28;
        if (!lastMatch.empty()) c.text(W / 2, y, clip(lastMatch, 180), DIM, Size::SMALL, Align::CENTER);
        c.text(W / 2, H - 30,
               typing ? tr("←→: 1 · ↑↓: 10 · LB RB: 100 · A: aceptar · B: volver", "←→: 1 · ↑↓: 10 · LB RB: 100 · A: accept · B: back",
                           "←→: 1 · ↑↓: 10 · LB RB: 100 · A: aceitar · B: voltar")
                      : tr("↑↓ elegir · ←→ cambiar · A: aceptar · Start: jugar", "↑↓ choose · ←→ change · A: accept · Start: play",
                           "↑↓ escolher · ←→ mudar · A: aceitar · Start: jogar"),
               typing ? WHITE : DIM, Size::TEXT, Align::CENTER);
    }

    // ---- name keyboard ----

    static int keyX(int col) { return (W - KEY_COLS * KEY_W) / 2 + col * KEY_W; }
    static int keyY(int r) { return 180 + r * KEY_H; }

    // The key at a row and column (empty past a row's last letter); the last row's wide keys by WIDE_START.
    std::string keyAt(int r, int col) const {
        if (r == KEY_ROWS) return col < WIDE_START[1] ? SHIFT : col < WIDE_START[2] ? " " : col < WIDE_START[3] ? DELETE : DONE;
        std::string keys = kbUpper ? UPPER[r] : LOWER[r];
        size_t i = 0;
        for (int k = 0; i < keys.size(); k++) {
            size_t start = i;
            nextChar(keys, i);
            if (k == col) return keys.substr(start, i - start);
        }
        return "";
    }

    void press(const std::string& k) {
        if (k == DONE) {
            settings.names[size_t(kbPlayer)] = kbText;
            settings.save(saveDir + "/settings.json");
            screen = SETUP;
        } else if (k == SHIFT) {
            kbUpper = !kbUpper;
            kbAuto = false;
        } else if (k == DELETE) {
            size_t i = kbText.size();
            while (i > 0 && (static_cast<unsigned char>(kbText[i - 1]) & 0xC0) == 0x80) i--;  // UTF-8 continuation bytes
            if (i > 0) kbText.erase(i - 1);
            if (kbText.empty()) kbUpper = kbAuto = true;
        } else if (!k.empty() && Canvas::length(kbText) < Settings::MAX_NAME) {
            kbText += k;
            if (k == " " && !kbUpper) kbUpper = kbAuto = true;  // a capital starts each word
            else if (k != " " && kbAuto) kbUpper = kbAuto = false;
        }
    }

    void keyboardInput() {
        uint32_t b = pads.any();
        if (b & GD_UP) kbRow = (kbRow + KEY_ROWS) % (KEY_ROWS + 1);
        if (b & GD_DOWN) kbRow = (kbRow + 1) % (KEY_ROWS + 1);
        if (b & GD_LEFT) kbCol = (kbCol + KEY_COLS - 1) % KEY_COLS;
        if (b & GD_RIGHT) kbCol = (kbCol + 1) % KEY_COLS;
        // the letter rows are not all as long: a column past a row's end moves to its last key
        if (b & (GD_UP | GD_DOWN | GD_LEFT | GD_RIGHT))
            while (kbCol > 0 && keyAt(kbRow, kbCol).empty()) kbCol--;
        if (b & GD_A) press(keyAt(kbRow, kbCol));
        if (b & GD_B) press(DELETE);
        if (b & GD_X) press(SHIFT);
        if (b & GD_Y) press(" ");
        if (b & GD_START) press(DONE);
    }

    void drawKeyboard(Canvas& c) {
        c.clear(BG);
        c.text(W / 2, 24, fmt(tr("Nombre del jugador %1", "Player %1's name", "Nome do jogador %1"), {std::to_string(kbPlayer + 1)}),
               DIM, Size::LARGE, Align::CENTER);
        c.fill(W / 2 - 300, 76, 600, 60, 0x1C252C);
        c.text(W / 2, 86, kbText + "_", WHITE, Size::TITLE, Align::CENTER);
        for (int r = 0; r < KEY_ROWS; r++) {
            for (int col = 0; col < KEY_COLS; col++) {
                std::string k = keyAt(r, col);
                if (k.empty()) continue;
                bool sel = r == kbRow && col == kbCol;
                c.fill(keyX(col) + 3, keyY(r) + 3, KEY_W - 6, KEY_H - 6, sel ? ACCENT : 0x26323A);
                c.text(keyX(col) + KEY_W / 2, keyY(r) + 16, k, WHITE, Size::TITLE, Align::CENTER);
            }
        }
        const std::string names[4] = {kbUpper ? tr("Mayús", "Shift", "Maiúsc") : tr("mayús", "shift", "maiúsc"),
                                      tr("espacio", "space", "espaço"), tr("borrar", "delete", "apagar"),
                                      tr("listo", "done", "pronto")};
        for (int i = 0; i < 4; i++) {
            bool sel = kbRow == KEY_ROWS && kbCol >= WIDE_START[i] && kbCol < WIDE_START[i] + WIDE_SPAN[i];
            int x = keyX(WIDE_START[i]), y = keyY(KEY_ROWS);
            uint32_t color = sel ? ACCENT : i == 0 && kbUpper ? 0x37474F : 0x26323A;
            c.fill(x + 3, y + 3, WIDE_SPAN[i] * KEY_W - 6, KEY_H - 6, color);
            c.text(x + WIDE_SPAN[i] * KEY_W / 2, y + 22, names[i], WHITE, Size::LARGE, Align::CENTER);
        }
        c.text(W / 2, H - 30,
               tr("A: escribir · B: borrar · X: mayúsculas · Y: espacio · Start: listo",
                  "A: type · B: delete · X: capitals · Y: space · Start: done",
                  "A: escrever · B: apagar · X: maiúsculas · Y: espaço · Start: pronto"),
               DIM, Size::TEXT, Align::CENTER);
    }

    // ---- match ----

    void startMatch(std::shared_ptr<const Match::Resume> resume = nullptr) {
        settings.save(saveDir + "/settings.json");
        match = std::make_unique<Match>(host, settings, updates->current(), updates->rom(), saveDir, std::move(resume));
        screen = MATCH;
        aiText.clear();
        aiSay.clear();
        aiUntil = 0;
        wasEnded = false;
        camSet = false;
    }

    void endMatch(bool showReport) {
        if (!match) return;
        Json r = match->finish();
        if (showReport) buildReport(r, *match);
        match.reset();
        readHistory();
        screen = showReport ? FINAL : SETUP;
        finalScroll = 0;
    }

    // Where the board is on screen: all of it, or (the follow camera) a window round the first player's head that
    // wraps round the board's edges as the board does.
    struct View {
        int cs = 1, ox = 0, oy = 0;              // cell size; where the window's first cell is drawn
        int x0 = 0, y0 = 0, cols = 1, rows = 1;  // the window, in board cells
        int w = 1, h = 1;                        // the board
        // The screen position of a board cell; false when it is outside the window.
        bool place(int cell, int& sx, int& sy) const {
            int x = ((cell % w) - x0 + w) % w, y = ((cell / w) - y0 + h) % h;
            if (x >= cols || y >= rows) return false;
            sx = ox + x * cs;
            sy = oy + y * cs;
            return true;
        }
    };
    static constexpr int FOLLOW_ZOOM = 2;
    static constexpr int BURST_FRAMES = FPS * 6 / 5;

    static View wholeBoard(const Snapshot& s) {
        View v;
        v.w = v.cols = s.width;
        v.h = v.rows = s.height;
        v.cs = std::max(1, std::min(W / s.width, H / s.height));
        v.ox = (W - s.width * v.cs) / 2;
        v.oy = (H - s.height * v.cs) / 2;
        return v;
    }

    // `d` taken round the board's wrap: the shortest way, between -size/2 and size/2.
    static double wrapped(double d, int size) {
        d = std::fmod(d, double(size));
        if (d > size / 2.0) d -= size;
        if (d < -size / 2.0) d += size;
        return d;
    }

    // One frame of the follow camera: a critically damped spring toward the head's centre, crossing the board's
    // wrap the short way. A far jump (a respawn, X pressed) is taken at once.
    void moveCamera(const Snapshot& s) {
        if (s.humans.empty() || s.humans[0].head < 0) return;
        const double tx = s.humans[0].head % s.width + 0.5, ty = s.humans[0].head / s.width + 0.5;
        const double dx = wrapped(tx - camX, s.width), dy = wrapped(ty - camY, s.height);
        const View whole = wholeBoard(s);
        const int cols = std::max(1, W / (whole.cs * FOLLOW_ZOOM)), rows = std::max(1, H / (whole.cs * FOLLOW_ZOOM));
        if (!camSet || std::abs(dx) > cols / 3.0 || std::abs(dy) > rows / 3.0) {
            camX = tx;
            camY = ty;
            camVX = camVY = 0;
            camSet = true;
            return;
        }
        constexpr double OMEGA = 10.0, DT = 1.0 / FPS;  // about 3 cells behind at 15 turns a second
        camVX += (OMEGA * OMEGA * dx - 2 * OMEGA * camVX) * DT;
        camVY += (OMEGA * OMEGA * dy - 2 * OMEGA * camVY) * DT;
        camX = std::fmod(camX + camVX * DT + s.width, double(s.width));
        camY = std::fmod(camY + camVY * DT + s.height, double(s.height));
    }

    // The match's view now: the whole board, or the follow camera's window, moved by whole pixels between cells.
    View viewOf(const Snapshot& s) const {
        View v = wholeBoard(s);
        if (!follow || s.humans.empty() || !camSet) return v;
        v.cs *= FOLLOW_ZOOM;
        const int cols = std::min(s.width, W / v.cs), rows = std::min(s.height, H / v.cs);
        // the window's left edge in cells, its whole part the first column and its fraction a shift in pixels
        const double left = camX - cols / 2.0, top = camY - rows / 2.0;
        const double fx = std::floor(left), fy = std::floor(top);
        v.x0 = ((int(fx) % s.width) + s.width) % s.width;
        v.y0 = ((int(fy) % s.height) + s.height) % s.height;
        // one more column and row cover the edge the shift uncovers (unless the window already holds the board)
        v.cols = std::min(s.width, cols + 1);
        v.rows = std::min(s.height, rows + 1);
        v.ox = (W - cols * v.cs) / 2 - int(std::lround((left - fx) * v.cs));
        v.oy = (H - rows * v.cs) / 2 - int(std::lround((top - fy) * v.cs));
        return v;
    }

    void matchInput() {
        Match& m = *match;
        uint32_t b = pads.any();
        if (m.state() == Match::State::FAILED) {
            if (b & (GD_A | GD_B | GD_START)) endMatch(false);
            return;
        }
        if (m.state() != Match::State::PLAYING) return;
        // each pad steers its player's snake
        for (int p = 0; p < m.humans() && p < GAMDROID_PADS; p++) {
            uint32_t h = pads.held[p];
            if (h & GD_UP) m.steer(p, 0);
            else if (h & GD_DOWN) m.steer(p, 1);
            else if (h & GD_LEFT) m.steer(p, 2);
            else if (h & GD_RIGHT) m.steer(p, 3);
        }
        if ((b & GD_Y) && m.humans() > 0) burst = BURST_FRAMES;
        if ((b & GD_X) && m.humans() > 0) {
            follow = !follow;
            camSet = false;  // from the head at once, then gliding
        }
        // B puts the AI's comment away; with none showing, B at an episode's end ends the match
        const bool commentShown = aiUntil > frameNo;
        if ((b & GD_B) && commentShown) aiUntil = 0;
        if (b & GD_LB) showHelp = !showHelp;
        if (b & GD_RB) showStatus = !showStatus;
        if (b & GD_RT) settings.showRanking = !settings.showRanking;
        if (m.episodeEnded()) {
            // the panel's two buttons: A the next episode, B ends the match
            if ((b & GD_B) && !commentShown) {
                endMatch(true);
                return;
            }
            if (b & GD_A) m.goOn();
        }
        if (b & GD_START) {
            screen = MENU;
            menuScroll = 0;
            menuButton = 0;
        }
    }

    // The board in the view: each body cell a little smaller than its cell, joined to the same snake's next segment,
    // so two touching snakes read as two; heads (and food) fill their cell. `percent` < 100 dims every snake.
    static void drawBoard(Canvas& c, const Snapshot& s, const View& v, int percent = 100) {
        c.clear(0x000000);
        const int gap = v.cs >= 3 ? std::max(1, v.cs / 5) : 0;
        const int body = v.cs - gap;
        for (int y = 0; y < v.rows; y++) {
            const size_t row = size_t((v.y0 + y) % v.h) * size_t(v.w);
            const int sy = v.oy + y * v.cs;
            for (int x = 0; x < v.cols; x++) {
                const size_t cell = row + size_t((v.x0 + x) % v.w);
                uint32_t col = s.cells[cell];
                if (!col) continue;
                const uint8_t link = s.links[cell];
                const int sx = v.ox + x * v.cs;
                if (col == WHITE) {  // food stays bright
                    c.fill(sx, sy, v.cs, v.cs, col);
                    continue;
                }
                if (percent < 100) col = scale(col, percent);
                if (link & Snapshot::HEAD_CELL) {
                    c.fill(sx, sy, v.cs, v.cs, col);
                    continue;
                }
                c.fill(sx, sy, body, body, col);
                if (link & Snapshot::LINK_RIGHT) c.fill(sx + body, sy, gap, body, col);
                if (link & Snapshot::LINK_DOWN) c.fill(sx, sy + body, body, gap, col);
            }
        }
    }

    // Each player's snake drawn again on top, exactly as wide as every other snake (the same path), in its own vivid
    // colour even where another snake crosses it (snakes overlap until 300 points), so the player always sees it
    // whole and sees it eat. The head keeps the match's red flash while a rule changes for it. Y adds a burst: the
    // others dim and a big ring closes in on the head. The name shows while the board holds.
    void drawPlayers(Canvas& c, const Snapshot& s, const View& v, bool hold) const {
        constexpr uint32_t ALERT = 0xFF3232;
        const int gap = v.cs >= 3 ? std::max(1, v.cs / 5) : 0;
        const int body = v.cs - gap;
        for (auto& h : s.humans) {
            if (h.body.empty()) continue;
            int sx, sy;
            // food under the player's own body stays visible
            for (int cell : h.body)
                if (cell != h.head && s.cells[size_t(cell)] != WHITE && v.place(cell, sx, sy))
                    c.fill(sx, sy, body, body, h.color);
            // each segment joined to the next one toward the head, as drawBoard joins every snake
            for (size_t k = 1; k < h.body.size(); k++) {
                const int lo = std::min(h.body[k], h.body[k - 1]), hi = std::max(h.body[k], h.body[k - 1]);
                if (!v.place(lo, sx, sy)) continue;
                if (hi == lo + 1 && hi / s.width == lo / s.width) c.fill(sx + body, sy, gap, body, h.color);
                else if (hi == lo + s.width) c.fill(sx, sy + body, body, gap, h.color);
            }
            if (v.place(h.head, sx, sy)) c.fill(sx, sy, v.cs, v.cs, s.cells[size_t(h.head)] == ALERT ? ALERT : h.headColor);
            if (!v.place(h.head, sx, sy)) continue;
            const int x = sx + v.cs / 2, y = sy + v.cs / 2;
            if (burst > 0) {
                // from beyond the screen's height down to the head
                const int big = 3 * v.cs + (H - 3 * v.cs) * burst / BURST_FRAMES;
                c.ring(x, y, big + 3, 11, 0x000000);
                c.ring(x, y, big, 5, WHITE);
            }
            if (hold) c.text(x, std::max(0, y - 40), h.name, WHITE, Size::LARGE, Align::CENTER);
        }
    }

    void drawMatch(Canvas& c) {
        Match& m = *match;
        if (m.state() == Match::State::FAILED) {
            c.clear(BG);
            c.text(W / 2, H / 2 - 40, tr("La partida no pudo empezar", "The match could not start", "A partida não pôde começar"), RED,
                   Size::LARGE, Align::CENTER);
            c.text(W / 2, H / 2 + 10, tr("A: volver", "A: back", "A: voltar"), DIM, Size::TEXT, Align::CENTER);
            return;
        }
        auto snap = m.snapshot();
        if (m.state() == Match::State::PREPARING || !snap) {
            c.clear(BG);
            c.text(W / 2, H / 2 - 60, "Snake Battle Royale", ACCENT, Size::TITLE, Align::CENTER);
            c.text(W / 2, H / 2 + 10, m.preparing(), WHITE, Size::LARGE, Align::CENTER);
            return;
        }
        const Snapshot& s = *snap;
        bool hold = m.holdFrames() > 0;
        if (follow) moveCamera(s);
        const View v = viewOf(s);
        drawBoard(c, s, v, burst > 0 ? 30 : 100);
        drawPlayers(c, s, v, hold);
        if (burst > 0) burst--;
        // messages at the top centre
        int y = 6;
        const int textWidth = 1100;
        for (auto& msg : m.messages()) {
            int chars = std::max(1, textWidth / Canvas::charWidth(Size::TEXT));
            int lines = (Canvas::length(msg.text) + chars - 1) / chars;
            int height = std::max(1, lines) * Canvas::lineHeight(Size::TEXT) + 6;
            c.blend(W / 2 - textWidth / 2 - 10, y, textWidth + 20, height, PANEL, 150);
            c.paragraph(W / 2 - textWidth / 2, y + 3, textWidth, msg.text, msg.color, Size::TEXT, Align::CENTER);
            y += height + 2;
        }
        // the players' points, bottom left, and the buttons that find their snakes: small, over a see-through band
        // that leaves the board visible (LB hides them)
        const int scoreH = Canvas::lineHeight(Size::TEXT) + 2;
        int py = H - 4 - int(s.humans.size()) * scoreH;
        if (!s.humans.empty() && showHelp) {
            std::string hint = std::string(tr("Y: buscar tu serpiente · X: ", "Y: find your snake · X: ", "Y: achar sua cobra · X: ")) +
                               (follow ? tr("ver todo el tablero", "whole board", "ver o tabuleiro todo")
                                       : tr("acercar la cámara", "zoom in", "aproximar a câmera")) +
                               (settings.showRanking ? tr(" · RT: ocultar posiciones", " · RT: hide standings", " · RT: ocultar posições")
                                                     : tr(" · RT: posiciones", " · RT: standings", " · RT: posições")) +
                               tr(" · LB: ocultar", " · LB: hide", " · LB: ocultar");
            const int hh = Canvas::lineHeight(Size::SMALL) + 2;
            c.blend(4, py - hh - 1, Canvas::textWidth(hint, Size::SMALL) + 10, hh, PANEL, 110);
            c.text(9, py - hh, hint, 0xE0E6EA, Size::SMALL);
        }
        for (auto& h : s.humans) {
            if (!showHelp) break;
            std::string t = h.name + ": " + std::to_string(h.score);
            if (h.episodeBest > h.score)
                t += fmt(tr(" (mejor del episodio %1)", " (episode best %1)", " (melhor do episódio %1)"), {std::to_string(h.episodeBest)});
            c.blend(4, py - 1, Canvas::textWidth(t, Size::TEXT) + 10, scoreH, PANEL, 110);
            c.text(9, py, t, h.color, Size::TEXT);
            py += scoreH;
        }
        // bottom right: how the device keeps up, faint (RB hides it)
        std::string hud = fmt(tr("turno %1 · episodio %2 · %3 · %4 turnos/s · turno %5 ms · %6",
                                 "turn %1 · episode %2 · %3 · %4 turns/s · turn %5 ms · %6",
                                 "turno %1 · episódio %2 · %3 · %4 turnos/s · turno %5 ms · %6"),
                              {num(s.turn), std::to_string(s.episode), counted(s.snakes, game::SNAKES), fixed(s.turnsPerSecond, 1),
                               fixed(s.tickMs, 1), s.budget});
        if (showStatus) {
            const int hudH = Canvas::lineHeight(Size::SMALL) + 2;
            int hw = Canvas::textWidth(hud, Size::SMALL);
            c.blend(W - hw - 12, H - hudH - 2, hw + 10, hudH, PANEL, 60);
            c.text(W - 7, H - hudH - 1, hud, 0x6E7C84, Size::SMALL, Align::RIGHT);
        }
        if (settings.showRanking && !s.standings.empty()) drawRanking(c, s);
        if (m.countdown() && hold) {
            int n = (m.holdFrames() + FPS - 1) / FPS;
            c.text(W / 2, H / 2 - 90, std::to_string(std::max(1, n)), WHITE, Size::DIGITS, Align::CENTER);
        }
        // a player out of the episode watches until the next one
        if (!m.episodeEnded() && !s.humans.empty() && s.humans[0].out)
            c.text(W / 2, 60, fmt(tr("Fuera hasta la próxima ronda · quedan %1", "Out until the next round · %1 left",
                                     "Fora até a próxima rodada · restam %1"), {num(s.left)}),
                   WHITE, Size::LARGE, Align::CENTER);
        if (m.episodeEnded()) drawEpisodeEnd(c, s, m.episodeWaitLeftMs());
        drawComment(c);
    }

    // ---- the player's AI model ----

    static constexpr int COMMENT_FRAMES = 40 * FPS;

    // An episode's end asks for a comment (if the setup wants one); the answer shows for COMMENT_FRAMES and is read
    // aloud before anything else. Without a model none of this runs.
    void commentary() {
        if (!match) return;
        const bool ended = match->episodeEnded();
        if (ended && !wasEnded && settings.aiAfterEpisode)
            if (auto snap = match->snapshot()) ai.ask(*snap, true);
        wasEnded = ended;
        if (frameNo % 15 == 0) ai.poll();
        std::string text, model;
        bool failed = false;
        if (!ai.take(text, model, failed)) return;
        aiFailed = failed;
        aiText = text;
        aiModel = model;
        aiSay = failed ? "" : text;
        aiUntil = frameNo + (failed ? 4 * FPS : COMMENT_FRAMES);
    }

    void askComment() {
        if (auto snap = match->snapshot()) ai.ask(*snap, false);
    }

    void drawComment(Canvas& c) const {
        const int w = 1100, x = (W - w) / 2;
        if (ai.waiting()) {
            std::string t = tr("Tu IA está escribiendo un comentario…", "Your AI is writing a comment…", "Sua IA está escrevendo um comentário…");
            int tw = Canvas::textWidth(t, Size::TEXT) + 20, th = Canvas::lineHeight(Size::TEXT) + 6;
            c.blend((W - tw) / 2, H - 150, tw, th, PANEL, 190);
            c.text(W / 2, H - 147, t, DIM, Size::TEXT, Align::CENTER);
            return;
        }
        if (aiUntil <= frameNo) return;
        if (aiFailed) {
            std::string t = tr("Tu IA no respondió esta vez", "Your AI did not answer this time", "Sua IA não respondeu desta vez");
            int tw = Canvas::textWidth(t, Size::TEXT) + 20, th = Canvas::lineHeight(Size::TEXT) + 6;
            c.blend((W - tw) / 2, H - 150, tw, th, PANEL, 190);
            c.text(W / 2, H - 147, t, DIM, Size::TEXT, Align::CENTER);
            return;
        }
        const int perLine = std::max(1, (w - 40) / Canvas::charWidth(Size::TEXT));
        const int lines = (Canvas::length(aiText) + perLine - 1) / perLine + 1;  // a line spare for the wrapping
        const int lh = Canvas::lineHeight(Size::TEXT), sh = Canvas::lineHeight(Size::SMALL);
        const int h = 16 + sh + 6 + lines * lh;
        const int y = H - 110 - h;
        panel(c, x, y, w, h, 225);
        c.text(x + 20, y + 8, std::string(tr("Comentario de tu IA", "Your AI's comment", "Comentário da sua IA")) + " · " + aiModel +
                                  tr(" · B: cerrar", " · B: close", " · B: fechar"),
               DIM, Size::SMALL);
        c.paragraph(x + 20, y + 14 + sh, w - 40, aiText, WHITE, Size::TEXT);
    }

    static sbr::Standings::Labels labels() {
        sbr::Standings::Labels l;
        if (lang() == Lang::ES) {
            l.now = "ahora";
            l.best = "mejor";
            l.self = "cuerpo";
            l.wall = "pared";
            l.hunger = "hambre";
            l.average = "prom";
            l.foods = "comida";
            l.game = "part";
            l.killer = "la mata";
        } else if (lang() == Lang::PT) {
            l.now = "agora";
            l.best = "melhor";
            l.self = "corpo";
            l.wall = "parede";
            l.hunger = "fome";
            l.average = "méd";
            l.foods = "comida";
            l.game = "part";
            l.killer = "quem mata";
        }
        return l;
    }

    static void drawRanking(Canvas& c, const Snapshot& s) {
        int rows = std::min<int>(10, int(s.standings.size()));
        int lh = Canvas::lineHeight(Size::SMALL);
        std::string head = sbr::Standings::header(labels());
        int w = Canvas::textWidth(head, Size::SMALL) + 16;
        int x = W - w - 6, y = 60;
        c.blend(x, y, w, (rows + 1) * lh + 10, PANEL, 160);
        c.text(x + 8, y + 4, head, DIM, Size::SMALL, Align::LEFT, 255, false);
        for (int i = 0; i < rows; i++) {
            auto& r = s.standings[size_t(i)];
            c.text(x + 8, y + 4 + (i + 1) * lh, sbr::Standings::line(r), s.colors[size_t(r.snake)], Size::SMALL, Align::LEFT, 255, false);
        }
    }

    static constexpr int END_W = 960, END_H = 440, END_BUTTONS_Y = (H + END_H) / 2 - 70;

    static void drawEpisodeEnd(Canvas& c, const Snapshot& s, int64_t leftMs) {
        int w = END_W, h = END_H, x = (W - w) / 2, y = (H - h) / 2;
        panel(c, x, y, w, h, 215);
        c.text(W / 2, y + 16, fmt(tr("Fin del episodio %1", "Episode %1 is over", "Fim do episódio %1"), {std::to_string(s.episode)}), GOLD,
               Size::TITLE, Align::CENTER);
        int ry = y + 76;
        auto line = [&](const sbr::Standings::Row& r, uint32_t color) {
            c.text(x + 60, ry, std::to_string(r.place) + ". " + clip(r.name, 40), color, Size::LARGE);
            c.text(x + w - 60, ry, counted(r.episode, POINTS), WHITE, Size::LARGE, Align::RIGHT);
            ry += 34;
        };
        for (int i = 0; i < 6 && i < int(s.standings.size()); i++)
            line(s.standings[size_t(i)], s.colors[size_t(s.standings[size_t(i)].snake)]);
        // the players further down, too
        for (auto& r : s.standings)
            if (r.place > 6 && r.snake < int(s.humans.size())) line(r, s.colors[size_t(r.snake)]);
        // two buttons: go on (by itself when the wait ends) or end the match
        const int by = END_BUTTONS_Y + 8, bw = w / 2 - 50, bh = 50;
        c.blend(x + 30, by, bw, bh, ACCENT, 60);
        c.blend(W / 2 + 20, by, bw, bh, RED, 60);
        c.text(x + 30 + bw / 2, by + 10,
               fmt(tr("A: siguiente episodio (%1 s)", "A: next episode (%1 s)", "A: próximo episódio (%1 s)"),
                   {std::to_string(std::max<int64_t>(0, leftMs / 1000))}),
               WHITE, Size::TEXT, Align::CENTER);
        c.text(W / 2 + 20 + bw / 2, by + 10, tr("B: terminar la partida", "B: end the match", "B: encerrar a partida"), WHITE,
               Size::TEXT, Align::CENTER);
    }

    // ---- the game menu: every snake's standings, go on or end ----

    static constexpr int MENU_ROWS = 28;

    void menuInput() {
        uint32_t b = pads.any();
        auto snap = match->snapshot();
        int last = std::max(0, (snap ? int(snap->standings.size()) : 0) - MENU_ROWS);
        if (b & GD_UP) menuScroll = std::max(0, menuScroll - 1);
        if (b & GD_DOWN) menuScroll = std::min(last, menuScroll + 1);
        if (b & (GD_LB | GD_LT)) menuScroll = std::max(0, menuScroll - MENU_ROWS);
        if (b & (GD_RB | GD_RT)) menuScroll = std::min(last, menuScroll + MENU_ROWS);
        if (b & (GD_LEFT | GD_RIGHT)) menuButton ^= 1;
        // X asks the player's AI about the episode so far, then the match goes on
        bool askAi = ai.available() && !ai.waiting() && (b & GD_X);
        if (askAi) askComment();
        if ((b & (GD_B | GD_START)) || askAi || ((b & GD_A) && menuButton == 0)) {
            screen = MATCH;
            match->frame(FPS, true);  // the players are marked before anything moves
        } else if ((b & GD_A) && menuButton == 1) {
            endMatch(true);
        }
    }

    void drawMenu(Canvas& c) {
        auto snap = match->snapshot();
        if (snap) drawBoard(c, *snap, wholeBoard(*snap));
        else c.clear(BG);
        c.blend(0, 0, W, H, PANEL, 215);
        c.text(W / 2, 12, tr("Posiciones de este episodio", "This episode's standings", "Posições deste episódio"), GOLD, Size::LARGE,
               Align::CENTER);
        if (snap) {
            int lh = Canvas::lineHeight(Size::SMALL);
            int x = 20, y = 56;
            c.text(x, y, sbr::Standings::detailHeader(labels()), DIM, Size::SMALL, Align::LEFT, 255, false);
            for (int i = menuScroll; i < int(snap->standings.size()) && i < menuScroll + MENU_ROWS; i++) {
                y += lh;
                auto& r = snap->standings[size_t(i)];
                c.text(x, y, sbr::Standings::detail(r), snap->colors[size_t(r.snake)], Size::SMALL, Align::LEFT, 255, false);
            }
        }
        const char* buttons[2] = {tr("Seguir jugando", "Go on playing", "Continuar jogando"),
                                  tr("Terminar la partida", "End the match", "Terminar a partida")};
        for (int i = 0; i < 2; i++) {
            int x = i == 0 ? W / 4 : 3 * W / 4;
            if (i == menuButton) c.fill(x - 220, H - 66, 440, 44, SELECT);
            c.text(x, H - 60, buttons[i], i == menuButton ? GOLD : WHITE, Size::LARGE, Align::CENTER);
        }
        if (ai.available()) {
            const bool busy = ai.waiting();
            c.text(W / 2, H - 126,
                   busy ? tr("Tu IA está escribiendo un comentario…", "Your AI is writing a comment…", "Sua IA está escrevendo um comentário…")
                        : tr("X: comentario de tu IA sobre este episodio", "X: your AI's comment on this episode",
                             "X: comentário da sua IA sobre este episódio"),
                   busy ? DIM : ACCENT, Size::TEXT, Align::CENTER);
        }
        c.text(W / 2, H - 92,
               tr("↑↓ LB RB: recorrer · ←→ elegir · A: aceptar · B: seguir", "↑↓ LB RB: scroll · ←→ choose · A: accept · B: go on",
                  "↑↓ LB RB: percorrer · ←→ escolher · A: aceitar · B: seguir"),
               DIM, Size::SMALL, Align::CENTER);
    }

    // ---- the final report ----

    void buildReport(const Json& r, const Match&) {
        report.clear();
        auto add = [&](const std::string& s, uint32_t color = WHITE) { report.emplace_back(s, color); };
        int secs = int(r.num("play_seconds"));
        add(fmt(tr("%1 · %2 · %3 min %4 s jugados", "%1 · %2 · %3 min %4 s played", "%1 · %2 · %3 min %4 s jogados"),
                {counted((long long)r.num("turns"), TURNS), counted((long long)r.num("episodes"), EPISODES), std::to_string(secs / 60),
                 std::to_string(secs % 60)}));
        add(fmt(tr("%1 en un tablero de %2 · %3/s · semilla %4", "%1 on a %2 board · %3/s · seed %4",
                   "%1 num tabuleiro de %2 · %3/s · semente %4"),
                {counted((long long)r.num("snakes"), game::SNAKES), r.str("board"), counted((long long)r.num("turns_per_second"), TURNS),
                 std::to_string((long long)r.num("seed"))}));
        const Json& b = r["budget"];
        add(tr("Tiempo de pensar: ", "Thinking budget: ", "Tempo de pensar: ") + b.str("text"), BUDGET_COLOR);
        if (!b.flag("locked") && b.num("lowest") > 0 && b.num("lowest") != b.num("highest"))
            add(fmt(tr("   entre %1 y %2 por jugada durante la partida (calor y batería)",
                       "   between %1 and %2 per move during the match (heat and battery)",
                       "   entre %1 e %2 por jogada durante a partida (calor e bateria)"),
                    {num((long long)b.num("lowest")), num((long long)b.num("highest"))}),
                BUDGET_COLOR);
        const Json& tm = r["turn_ms"];
        if (tm.num("average") > 0)
            add(fmt(tr("   un turno tardó %1 ms de media, %2 ms el más lento", "   a turn took %1 ms on average, %2 ms the slowest",
                       "   um turno levou %1 ms em média, %2 ms o mais lento"),
                    {fixed(tm.num("average"), 1), fixed(tm.num("max"), 1)}),
                BUDGET_COLOR);
        const Json& t = r["tactics"];
        if (!t.str("sha256").empty())
            add(fmt(tr("Tácticas: compiladas %1 · %2", "Tactics: built %1 · %2", "Táticas: compiladas %1 · %2"),
                    {t.str("built"), t.flag("updated") ? tr("actualizadas", "updated", "atualizadas")
                                                       : tr("copia de la ROM", "the ROM's copy", "cópia da ROM")}),
                DIM);
        add("");
        add(tr("Posiciones (puntos del episodio · mejor · ranking)", "Standings (episode points · best · ranking)",
               "Posições (pontos do episódio · melhor · ranking)"),
            GOLD);
        for (auto& e : r["standings"].a)
            add(fmt("%1. %2 · %3 · %4 · %5", {std::to_string(int(e.num("place"))), e.str("name"), std::to_string(int(e.num("episode"))),
                                               std::to_string(int(e.num("best"))), fixed(e.num("ranking"), 1)}),
                e.flag("human") ? GOLD : WHITE);
        add("");
        add(tr("Guardado con tus partidas (y en tu Drive): el aprendizaje DQN, tus récords y este informe.",
               "Kept with your saves (and in your Drive): the DQN learning, your records and this report.",
               "Guardado com seus jogos salvos (e no seu Drive): o aprendizado DQN, seus recordes e este relatório."),
            DIM);
    }

    void finalInput() {
        uint32_t b = pads.any();
        int last = std::max(0, int(report.size()) - 22);
        if (b & GD_UP) finalScroll = std::max(0, finalScroll - 1);
        if (b & GD_DOWN) finalScroll = std::min(last, finalScroll + 1);
        if (b & (GD_A | GD_B | GD_START)) screen = SETUP;
    }

    void drawFinal(Canvas& c) {
        c.clear(BG);
        c.text(W / 2, 14, tr("Fin de la partida", "The match is over", "Fim da partida"), GOLD, Size::TITLE, Align::CENTER);
        int y = 70, lh = Canvas::lineHeight(Size::TEXT);
        for (int i = finalScroll; i < int(report.size()) && y < H - 60; i++, y += lh)
            c.text(40, y, clip(report[size_t(i)].first, 140), report[size_t(i)].second, Size::TEXT);
        c.text(W / 2, H - 32,
               tr("↑↓ recorrer · A: volver a la preparación", "↑↓ scroll · A: back to the setup", "↑↓ percorrer · A: voltar à preparação"), DIM,
               Size::TEXT, Align::CENTER);
    }

    // ---- the voice ----

    int64_t nextLineAt = 0;  // frame: a second between two lines, so the voice never cuts one off

    // One line at a time, when the phone's voice is free (and the player wants it).
    void speak() {
        if (!settings.voice || !host->speak || !host->speaking || frameNo < nextLineAt) return;
        if (match->state() != Match::State::PLAYING || host->speaking()) return;
        // the AI's comment goes before the match's lines
        if (!aiSay.empty()) {
            if (host->speak(aiSay.c_str())) {
                aiSay.clear();
                nextLineAt = frameNo + FPS;
            }
            return;
        }
        std::string line = match->nextToSpeak();
        if (!line.empty() && host->speak(line.c_str())) nextLineAt = frameNo + FPS;
    }

    // ---- save states ----

    // A state: STATE_TAG, STATE_VERSION, the setup (settings.json's fields), then 0 (no match: the setup screen) or 1
    // and the match being played (Match::writeState). There is always one: before a match is under way (still
    // preparing) it is the setup screen's. Built when its size is asked and handed over when it is saved, if no frame
    // went by in between.
    static constexpr uint32_t STATE_TAG = 0x53524253;  // "SBRS"
    static constexpr uint32_t STATE_VERSION = 2;  // 1: before the walls and rivals had a warning (still read)
    std::vector<uint8_t> state;
    int64_t stateFrame = -1;

    void buildState() {
        sbr::StateWriter m;
        const bool playing = match && (screen == MATCH || screen == MENU) && match->writeState(m);
        sbr::StateWriter w;
        w.pod(STATE_TAG);
        w.pod(STATE_VERSION);
        w.str((playing ? match->settings() : settings).toJson().dump());
        w.pod(uint8_t(playing));
        w.raw(m.out.data(), m.out.size());
        state = std::move(w.out);
        stateFrame = frameNo;
    }

    size_t stateSize() {
        buildState();
        return state.size();
    }

    size_t saveState(void* data, size_t size) {
        if (stateFrame != frameNo || state.empty()) buildState();
        if (state.size() > size) return 0;
        std::memcpy(data, state.data(), state.size());
        size_t n = state.size();
        state.clear();
        stateFrame = -1;
        return n;
    }

    // Everything is read and checked before the game changes: a state that does not read leaves it as it was.
    bool loadState(const void* data, size_t size) {
        sbr::StateReader r(data, size);
        if (r.pod<uint32_t>() != STATE_TAG) return false;
        const uint32_t version = r.pod<uint32_t>();
        if (version < 1 || version > STATE_VERSION) return false;
        bool ok = false;
        Json setup = Json::parse(r.str(1 << 16), &ok);
        bool playing = r.pod<uint8_t>() != 0;
        if (!ok || !r.ok) return false;
        std::shared_ptr<Match::Resume> resume;
        if (playing) {
            resume = std::make_shared<Match::Resume>();
            if (!Match::Resume::read(r, *resume, int(version))) return false;
        }
        if (!r.done()) return false;
        Settings loaded = Settings::fromJson(setup);
        if (version == 1) {
            // saved before the rules could be set: the scores they were played with then
            loaded.selfAt = 100;
            loaded.wallsAt = 200;
        }
        if (resume && resume->arena.humans != std::clamp(loaded.humans, 0, sbr::Rules::MAX_HUMANS)) return false;
        // the match on screen gives way to the saved one, its learning kept; it is recorded only when no match comes
        // back in its place (the restored one is recorded when it ends)
        if (match) {
            match->finish(!resume);
            match.reset();
        }
        settings = loaded;
        if (resume) {
            startMatch(resume);
        } else {
            screen = SETUP;
            readHistory();
        }
        return true;
    }

    // ---- one frame ----

    int frame(const gd_input& in, const gd_frame& f) {
        int64_t now = steadyNs();
        bool gap = lastFrame != 0 && now - lastFrame > GAP_NS;
        lastFrame = now;
        frameNo++;
        pads.read(in);
        updates->poll();
        switch (screen) {
            case SETUP: setupInput(); break;
            case KEYBOARD: keyboardInput(); break;
            case MATCH: matchInput(); break;
            case MENU: menuInput(); break;
            case FINAL: finalInput(); break;
        }
        if (screen == MATCH && match) {
            match->frame(FPS, gap);
            commentary();
            speak();
        }
        Canvas c(f.pixels, f.width, f.height, int(f.pitch / 4));
        switch (screen) {
            case SETUP: drawSetup(c); break;
            case KEYBOARD: drawKeyboard(c); break;
            case MATCH: drawMatch(c); break;
            case MENU: drawMenu(c); break;
            case FINAL: drawFinal(c); break;
        }
        return 1;
    }
};

void* create(const gd_host* host) {
    if (!host || host->abi != GAMDROID_ABI) return nullptr;
    return new Game(host);
}

void destroy(void* g) { delete static_cast<Game*>(g); }

int frame(void* g, const gd_input* in, const gd_frame* f) { return static_cast<Game*>(g)->frame(*in, *f); }

void reset(void* g) {
    Game* game = static_cast<Game*>(g);
    game->endMatch(false);
    game->screen = SETUP;
}

// The match saves at each episode's end, every minute of play and when it ends; the setup when it changes.
void save(void* g) {
    Game* game = static_cast<Game*>(g);
    game->settings.save(game->saveDir + "/settings.json");
}

size_t stateSize(void* g) { return static_cast<Game*>(g)->stateSize(); }

size_t saveState(void* g, void* data, size_t size) { return static_cast<Game*>(g)->saveState(data, size); }

int loadState(void* g, const void* data, size_t size) { return static_cast<Game*>(g)->loadState(data, size) ? 1 : 0; }

// No sound yet; save states of the setup and of a match being played.
const gd_game GAME = {GAMDROID_ABI, W, H, double(FPS), create, destroy, frame, reset, save, nullptr,
                      stateSize, saveState, loadState};

}  // namespace

}  // namespace game

#ifdef _WIN32
#define GAME_EXPORT  // the PC harness links the game in
#else
#define GAME_EXPORT __attribute__((visibility("default")))
#endif

extern "C" GAME_EXPORT const gd_game* gamdroid_game(void) { return &game::GAME; }
