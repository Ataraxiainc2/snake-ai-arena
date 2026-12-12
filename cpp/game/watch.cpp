#include "watch.h"

#include <algorithm>
#include <ctime>

#include "text.h"

namespace game {

namespace {

constexpr int64_t REPORT_MS = 8000, LONG_MS = 12000;
constexpr int MAX_MESSAGES = 6;
constexpr int MAX_SPOKEN = 6;  // lines waiting to be heard
constexpr int LEAD_LENGTH = 5;
constexpr int64_t LEAD_GAP_MS = 10000, TOP_MS = 240000;
constexpr int TOP = 5;
constexpr uint32_t WHITE = 0xFFFFFF, GOLD = 0xFFD54F;
const std::string COLLISION = "collision with ";

struct Fact {
    const char *es, *en, *pt;
};

const Fact FACTS[] = {
    {"Dato de historia: en 1951 Marvin Minsky construyó SNARC, una de las primeras máquinas que aprendían, con 40 neuronas artificiales hechas de válvulas.",
     "History: in 1951 Marvin Minsky built SNARC, one of the first learning machines, with 40 artificial neurons made of vacuum tubes.",
     "História: em 1951 Marvin Minsky construiu o SNARC, uma das primeiras máquinas que aprendiam, com 40 neurônios artificiais feitos de válvulas."},
    {"Dato de historia: en 1959 Arthur Samuel creó un programa de damas que mejoraba jugando contra sí mismo, y llamó a eso aprendizaje automático.",
     "History: in 1959 Arthur Samuel wrote a checkers program that improved by playing against itself, and called it machine learning.",
     "História: em 1959 Arthur Samuel criou um programa de damas que melhorava jogando contra si mesmo, e chamou isso de aprendizado de máquina."},
    {"Dato de historia: en 1989 Chris Watkins describió el Q-learning: aprender cuánto vale cada acción en cada situación solo con las recompensas.",
     "History: in 1989 Chris Watkins described Q-learning: learning what each action is worth in each situation from rewards alone.",
     "História: em 1989 Chris Watkins descreveu o Q-learning: aprender quanto vale cada ação em cada situação só com as recompensas."},
    {"Dato de historia: en 1992 TD-Gammon, de Gerald Tesauro, llegó a nivel de maestro en backgammon jugando millones de partidas contra sí mismo.",
     "History: in 1992 Gerald Tesauro's TD-Gammon reached master level at backgammon by playing millions of games against itself.",
     "História: em 1992 o TD-Gammon, de Gerald Tesauro, chegou ao nível de mestre no gamão jogando milhões de partidas contra si mesmo."},
    {"Dato de historia: en 2015 la red DQN de DeepMind aprendió 49 títulos de Atari 2600 a partir de los píxeles y la puntuación. Las serpientes DQN de esta arena aplican el mismo método.",
     "History: in 2015 DeepMind's DQN learned 49 Atari 2600 titles from the pixels and the score alone. The DQN snakes in this arena apply the same method.",
     "História: em 2015 a rede DQN da DeepMind aprendeu 49 títulos de Atari 2600 a partir dos pixels e da pontuação. As cobras DQN desta arena aplicam o mesmo método."},
    {"Dato de historia: en 2016 AlphaGo venció al campeón Lee Sedol en Go, cuyas posiciones legales, unas 10 a la 170, superan a los átomos del universo observable.",
     "History: in 2016 AlphaGo beat champion Lee Sedol at Go, whose legal positions, about 10 to the 170, outnumber the atoms in the observable universe.",
     "História: em 2016 o AlphaGo venceu o campeão Lee Sedol no Go, cujas posições legais, cerca de 10 elevado a 170, superam os átomos do universo observável."},
    {"Cómo aprende el DQN ahora: cada serpiente DQN ve 23 números, como peligros cerca y hacia dónde está la comida, y una red de dos capas de 64 neuronas calcula cuánto vale cada una de sus 4 jugadas.",
     "How the DQN learns now: each DQN snake sees 23 numbers, such as nearby dangers and where the food is, and a network of two layers of 64 neurons estimates what each of its 4 moves is worth.",
     "Como o DQN aprende agora: cada cobra DQN vê 23 números, como perigos perto e onde está a comida, e uma rede de duas camadas de 64 neurônios calcula quanto vale cada uma das suas 4 jogadas."},
    {"Cómo aprende el DQN ahora: al principio explora, es decir, a veces se mueve al azar para descubrir cosas nuevas; a medida que aprende explora menos y usa más lo que sabe.",
     "How the DQN learns now: at first it explores, moving at random now and then to find new things; as it learns it explores less and uses more of what it knows.",
     "Como o DQN aprende agora: no começo ele explora, às vezes se move ao acaso para descobrir coisas novas; conforme aprende, explora menos e usa mais o que sabe."},
    {"Cómo aprende el DQN ahora: guarda miles de jugadas en una memoria y vuelve a estudiar algunas al azar, para no olvidar lo que aprendió antes.",
     "How the DQN learns now: it keeps thousands of moves in a memory and studies a random few again, so it does not forget what it learned before.",
     "Como o DQN aprende agora: guarda milhares de jogadas numa memória e volta a estudar algumas ao acaso, para não esquecer o que aprendeu antes."},
    {"Cómo aprende el DQN ahora: comer le da 15 puntos de premio y morir le quita 15; acercarse a la comida suma un poco y alejarse resta un poco.",
     "How the DQN learns now: eating is a reward of 15 and dying a penalty of 15; getting closer to food adds a little and moving away takes a little.",
     "Como o DQN aprende agora: comer dá 15 de prêmio e morrer tira 15; chegar perto da comida soma um pouco e se afastar tira um pouco."},
    {"Cómo aprendemos los humanos: las neuronas de dopamina avisan cuando algo sale mejor de lo esperado; esa señal se parece mucho a la que usa el DQN para aprender.",
     "How we humans learn: dopamine neurons signal when something turns out better than expected; that signal is much like the one the DQN learns from.",
     "Como nós humanos aprendemos: os neurônios de dopamina avisam quando algo sai melhor do que o esperado; esse sinal se parece muito com o que o DQN usa para aprender."},
    {"Cómo aprendemos los humanos: mientras dormimos, el cerebro repasa lo que vivimos en el día, algo parecido a la memoria de jugadas del DQN.",
     "How we humans learn: while we sleep, the brain replays what we lived through during the day, a bit like the DQN's memory of moves.",
     "Como nós humanos aprendemos: enquanto dormimos, o cérebro repassa o que vivemos no dia, algo parecido com a memória de jogadas do DQN."},
    {"Cómo aprendemos los humanos: una persona domina esta arena en minutos porque transfiere lo que aprendió en otras tareas; un DQN parte de cero y necesita miles de episodios.",
     "How we humans learn: a person masters this arena in minutes by transferring what they learned in other tasks; a DQN starts from zero and needs thousands of episodes.",
     "Como nós humanos aprendemos: uma pessoa domina esta arena em minutos porque transfere o que aprendeu em outras tarefas; um DQN parte do zero e precisa de milhares de episódios."},
    {"Sobre los modelos de IA: sus serpientes no aprenden mientras juegan; siguen la estrategia que cada modelo escribió y solo mejoran cuando el modelo reescribe su táctica.",
     "About the AI models: their snakes do not learn while playing; they follow the strategy each model wrote and improve only when the model rewrites its tactic.",
     "Sobre os modelos de IA: as cobras deles não aprendem enquanto jogam; seguem a estratégia que cada modelo escreveu e só melhoram quando o modelo reescreve sua tática."},
};
constexpr int FACT_COUNT = int(sizeof(FACTS) / sizeof(FACTS[0]));
const Fact DQN_ONLY{"Todas las rivales son serpientes DQN: no tienen estrategia escrita, aprenden por ensayo y error.",
                    "Every rival is a DQN snake: none has a written strategy, they learn by trial and error.",
                    "Todas as rivais são cobras DQN: não têm estratégia escrita, aprendem por tentativa e erro."};

}  // namespace

Watch::Watch(WatchContext ctx) : ctx_(std::move(ctx)) {
    schedule_ = {
        {5000, 300000, 0, &Watch::best},     {20000, 300000, 0, &Watch::player}, {50000, 180000, 0, &Watch::models},
        {75000, 180000, 0, &Watch::dqn},     {90000, 90000, 0, &Watch::food},    {110000, 240000, 0, &Watch::fact},
        {30000, 600000, 0, &Watch::hint},    {12000, 420000, 0, &Watch::rules},
    };
    for (auto& e : schedule_) e.due = e.first;
    fact_ = int(std::time(nullptr) / 240);
}

uint32_t Watch::colorOf(int id) const {
    return ctx_.colors && id >= 0 && id < int(ctx_.colors->size()) ? (*ctx_.colors)[size_t(id)] & 0xFFFFFF : WHITE;
}

std::string Watch::words(const sbr::Snake& s) const {
    std::string n = ctx_.nameOf(s);
    return s.kind == sbr::Kind::TACTIC ? speakable(n) : n;
}

void Watch::add(Message m) {
    std::lock_guard<std::mutex> g(lock_);
    messages_.push_back(std::move(m));
    while (int(messages_.size()) > MAX_MESSAGES) {
        auto drop = std::find_if(messages_.begin(), messages_.end(), [](const Message& x) { return !x.report; });
        messages_.erase(drop != messages_.end() ? drop : messages_.begin());
    }
}

void Watch::say(const std::string& text, uint32_t color, int64_t now, Voice voice, bool report, int64_t ms) {
    add(Message{text, color, now + ms, report});
    speak(text, voice, now);
}

void Watch::say(const std::function<std::string()>& line, uint32_t color, int64_t now, Voice voice, bool report, int64_t ms) {
    add(Message{line(), color, now + ms, report});
    std::string spoken;
    {
        ForVoice ear;
        spoken = line();
    }
    speak(spoken, voice, now);
}

void Watch::announce(const std::string& text, uint32_t color, int64_t now, int64_t ms, bool spoken) {
    if (spoken) say(text, color, now, Voice::PLAYER, true, ms);
    else add(Message{text, color, now + ms, true});
}

// A line waits to be heard while it is fresh; at most MAX_SPOKEN wait, the least urgent and oldest dropped first.
void Watch::speak(const std::string& text, Voice voice, int64_t now) {
    static constexpr int64_t FRESH_MS[4] = {8000, 15000, 90000, 6000};
    ForVoice ear;
    // the screen's separators read as pauses, brackets as commas
    std::string t = text;
    for (size_t p; (p = t.find(" · ")) != std::string::npos;) t.replace(p, std::string(" · ").size(), ". ");
    for (size_t p; (p = t.find(" (")) != std::string::npos;) t.replace(p, 2, ", ");
    for (size_t p; (p = t.find(')')) != std::string::npos;) t.erase(p, 1);
    // the AI models by their model name in plain words
    if (ctx_.arena)
        for (auto& sp : ctx_.arena->snakes) {
            if (sp->kind != sbr::Kind::TACTIC) continue;
            const std::string shown = ctx_.nameOf(*sp), heard = speakable(shown);
            for (size_t p = 0; (p = t.find(shown, p)) != std::string::npos; p += heard.size()) t.replace(p, shown.size(), heard);
        }
    // an underscore left in a name is read as a space
    for (char& c : t)
        if (c == '_') c = ' ';
    std::lock_guard<std::mutex> g(lock_);
    for (auto& w : toSpeak_)
        if (w.text == t) return;
    toSpeak_.push_back(Spoken{t, voice, now + FRESH_MS[int(voice)], spokenOrder_++});
    while (int(toSpeak_.size()) > MAX_SPOKEN) {
        auto worst = std::max_element(toSpeak_.begin(), toSpeak_.end(), [](const Spoken& a, const Spoken& b) {
            return a.voice != b.voice ? a.voice < b.voice : a.order > b.order;
        });
        toSpeak_.erase(worst);
    }
}

std::string Watch::nextToSpeak(int64_t now) {
    std::lock_guard<std::mutex> g(lock_);
    toSpeak_.erase(std::remove_if(toSpeak_.begin(), toSpeak_.end(), [now](const Spoken& w) { return w.until < now; }),
                   toSpeak_.end());
    if (toSpeak_.empty()) return "";
    auto next = std::min_element(toSpeak_.begin(), toSpeak_.end(), [](const Spoken& a, const Spoken& b) {
        return a.voice != b.voice ? a.voice < b.voice : a.order < b.order;
    });
    std::string t = next->text;
    toSpeak_.erase(next);
    return t;
}

std::vector<Message> Watch::current(int64_t now) const {
    std::lock_guard<std::mutex> g(lock_);
    std::vector<Message> v;
    for (auto& m : messages_)
        if (m.until >= now) v.push_back(m);
    return v;
}

void Watch::reportAll(int64_t now, const std::function<void(const std::string&)>& heard) {
    auto drain = [&] {
        for (std::string t; !(t = nextToSpeak(now)).empty();) heard(t);
    };
    top5(now);
    drain();
    for (auto& e : schedule_) {
        (this->*e.action)(now);
        drain();
    }
    for (int k = 0; k <= FACT_COUNT; k++) {
        fact(now);
        drain();
    }
}

void Watch::take(std::vector<sbr::GameEvent>& events, int64_t now) {
    for (auto& e : events) event(e, now);
    events.clear();
    leader(now);
    if (now - lastTop_ >= TOP_MS) {
        lastTop_ = now;
        top5(now);
    }
    for (auto& e : schedule_) {
        if (now < e.due) continue;
        e.due = now + e.every;
        (this->*e.action)(now);
    }
}

void Watch::event(const sbr::GameEvent& e, int64_t now) {
    const sbr::Arena& a = *ctx_.arena;
    if (e.snake < 0 || e.snake >= int(a.snakes.size())) return;
    std::string n = ctx_.nameOf(*a.snakes[size_t(e.snake)]);
    std::string t;
    if (e.kind == "warn100") {
        t = fmt(tr("%1 llegó a %2 puntos: pronto chocar con su propio cuerpo lo matará",
                   "%1 reached %2 points: soon hitting its own body will kill it",
                   "%1 chegou a %2 pontos: logo bater no próprio corpo vai matá-lo"), {n, std::to_string(a.cfg.selfAt)});
    } else if (e.kind == "rule100") {
        t = fmt(tr("Desde ahora, si %1 choca con su propio cuerpo, muere", "From now on, if %1 hits its own body, it dies",
                   "A partir de agora, se %1 bater no próprio corpo, morre"), {n});
    } else if (e.kind == "warn200") {
        t = fmt(tr("%1 llegó a %2 puntos: pronto las paredes lo matarán", "%1 reached %2 points: soon the walls will kill it",
                   "%1 chegou a %2 pontos: logo as paredes vão matá-lo"), {n, std::to_string(a.cfg.wallsAt)});
    } else if (e.kind == "walls") {
        t = fmt(tr("Desde ahora, si %1 choca con la pared, muere", "From now on, if %1 hits the wall, it dies",
                   "A partir de agora, se %1 bater na parede, morre"), {n});
    } else if (e.kind == "warnrivals") {
        t = fmt(tr("%1 llegó a %2 puntos: pronto tocar a cualquier serpiente lo matará",
                   "%1 reached %2 points: soon touching any snake will kill it",
                   "%1 chegou a %2 pontos: logo tocar qualquer cobra vai matá-lo"),
                {n, std::to_string(a.cfg.rivalsKillAt)});
    } else if (e.kind == "rivals") {
        t = fmt(tr("Desde ahora, si %1 toca a cualquier serpiente, muere", "From now on, if %1 touches any snake, it dies",
                   "A partir de agora, se %1 tocar qualquer cobra, morre"), {n});
    } else if (e.kind == "ten") {
        int64_t turns = std::atoll(e.detail.c_str());
        if (turns <= 0 || turns >= record_) return;
        record_ = turns;
        auto line = [n, turns] {
            return fmt(tr("%1 llegó a 10 puntos en %2, el más rápido hasta ahora", "%1 reached 10 points in %2, the fastest so far",
                          "%1 chegou a 10 pontos em %2, o mais rápido até agora"), {n, counted(turns, TURNS)});
        };
        say(line, colorOf(e.snake), now, e.snake < ctx_.humans ? Voice::PLAYER : Voice::GAME);
        return;
    } else if (e.kind == "died") {
        t = death(n, e.detail);
    } else {
        return;
    }
    const sbr::Snake* who = ctx_.arena && e.snake >= 0 && e.snake < int(ctx_.arena->snakes.size())
                                ? ctx_.arena->snakes[size_t(e.snake)].get() : nullptr;
    Voice voice = who && who->kind == sbr::Kind::HUMAN ? Voice::PLAYER : e.kind == "ten" ? Voice::GAME : Voice::RIVAL;
    // A rule milestone teaches the rule: read aloud the first time a rival reaches it, then only shown (hundreds of
    // snakes reach 100 points); the player's own are always read.
    bool rule = e.kind == "warn100" || e.kind == "rule100" || e.kind == "warn200" || e.kind == "walls" ||
                e.kind == "warnrivals" || e.kind == "rivals";
    if (rule && voice != Voice::PLAYER && !taught_.insert(e.kind).second) {
        add(Message{t, colorOf(e.snake), now + MESSAGE_MS, false});
        return;
    }
    say(t, colorOf(e.snake), now, voice);
}

std::string Watch::death(const std::string& n, const std::string& code) const {
    if (code == "self") return fmt(tr("%1 chocó con su propio cuerpo y murió", "%1 hit its own body and died", "%1 bateu no próprio corpo e morreu"), {n});
    if (code == "wall") return fmt(tr("%1 chocó con la pared y murió", "%1 hit the wall and died", "%1 bateu na parede e morreu"), {n});
    if (code == "starvation") return fmt(tr("%1 murió de hambre", "%1 starved to death", "%1 morreu de fome"), {n});
    if (code.rfind(COLLISION, 0) == 0) {
        std::string k = code.substr(COLLISION.size());
        for (auto& s : ctx_.arena->snakes)
            if (s->name == k) {
                k = ctx_.nameOf(*s);
                break;
            }
        return fmt(tr("%1 chocó con %2 y murió", "%1 hit %2 and died", "%1 bateu em %2 e morreu"), {n, k});
    }
    return fmt(tr("%1 murió", "%1 died", "%1 morreu"), {n});
}

void Watch::leader(int64_t now) {
    const sbr::Snake* top = nullptr;
    for (auto& s : ctx_.arena->snakes)
        if (s->alive && (!top || s->score > top->score)) top = s.get();
    // two snakes trading first place would announce it every turn: a new leader at most every LEAD_GAP_MS
    if (!top || top->body.size() < LEAD_LENGTH || top->id == leader_ || now - leaderAt_ < LEAD_GAP_MS) return;
    leader_ = top->id;
    leaderAt_ = now;
    say(fmt(tr("%1 va primero", "%1 takes the lead", "%1 está em primeiro"), {ctx_.nameOf(*top)}), colorOf(top->id), now, Voice::GAME);
}

void Watch::top5(int64_t now) {
    std::vector<const sbr::Snake*> v;
    for (auto& s : ctx_.arena->snakes) v.push_back(s.get());
    std::stable_sort(v.begin(), v.end(), [](auto* x, auto* y) { return x->rankingScore() > y->rankingScore(); });
    const int n = std::min(TOP, int(v.size()));
    if (n == 0) return;
    say([&] {
        std::string list;
        for (int i = 0; i < n; i++) {
            const sbr::Snake& s = *v[size_t(i)];
            if (!forVoice()) {
                if (i) list += "  |  ";
                list += std::to_string(i + 1) + ". " + ctx_.nameOf(s) + " (" + fixed(s.rankingScore(), 1) + ")";
            } else {
                // aloud only the names, in order: "X, Y, Z y W"
                list += (i == 0 ? "" : i == n - 1 ? tr(" y ", " and ", " e ") : ", ") + words(s);
            }
        }
        return forVoice() ? fmt(tr("Las mejores de siempre: %1", "The best ever: %1", "As melhores de sempre: %1"), {list})
                          : tr("Históricamente: ", "Historically: ", "Historicamente: ") + list;
    }, WHITE, now, Voice::INFO);
}

void Watch::player(int64_t now) {
    if (ctx_.humans == 0) return;
    int i = nextPlayer_;
    nextPlayer_ = (nextPlayer_ + 1) % ctx_.humans;
    const sbr::Arena& a = *ctx_.arena;
    const sbr::Snake& s = *a.snakes[size_t(i)];
    auto order = a.episodeStandings();
    int place = int(std::find(order.begin(), order.end(), &s) - order.begin()) + 1;
    say([&] {
        std::string points = s.score == s.episodeBest
                                 ? counted(s.episodeBest, POINTS)
                                 : fmt(tr("%1 en este episodio", "%1 in this episode", "%1 neste episódio"), {counted(s.episodeBest, POINTS)});
        return fmt(tr("%1 · puesto %2 de %3 · %4 · %5 hasta ahora", "%1 · number %2 of %3 · %4 · %5 so far",
                      "%1 · posição %2 de %3 · %4 · %5 até agora"),
                   {ctx_.playerName(i), num(place), num(int(a.snakes.size())), points, counted(s.foodsEaten, FOODS)});
    }, colorOf(i), now, Voice::GAME, true, REPORT_MS);
}

void Watch::food(int64_t now) {
    const int n = ctx_.arena->foodCount();
    say([n] {
        return n == 1 ? std::string(tr("1 punto de comida disponible", "1 food point available", "1 ponto de comida disponível"))
                      : fmt(tr("%1 puntos de comida disponibles", "%1 food points available", "%1 pontos de comida disponíveis"), {num(n)});
    }, WHITE, now, Voice::GAME, true, REPORT_MS);
}

void Watch::models(int64_t now) {
    const sbr::Snake *lead = nullptr, *ever = nullptr;
    for (auto& s : ctx_.arena->snakes) {
        if (s->kind != sbr::Kind::TACTIC) continue;
        if (!lead || s->score > lead->score) lead = s.get();
        if (!ever || s->bestScore() > ever->bestScore()) ever = s.get();
    }
    if (!lead) return;
    say([&] {
        return fmt(tr("Modelos de IA · va primero %1 (%2) · históricamente el mejor: %3 (%4)",
                      "AI models · %1 leads (%2) · historically the best: %3 (%4)",
                      "Modelos de IA · %1 vai na frente (%2) · historicamente o melhor: %3 (%4)"),
                   {words(*lead), counted(lead->score, POINTS), words(*ever), counted(ever->bestScore(), POINTS)});
    }, colorOf(lead->id), now, Voice::INFO, true, REPORT_MS);
}

void Watch::dqn(int64_t now) {
    const sbr::Snake* top = nullptr;
    double eps = 0;
    int n = 0;
    for (auto& s : ctx_.arena->snakes) {
        if (s->kind != sbr::Kind::DQN) continue;
        eps += s->epsilon;
        n++;
        if (!top || s->bestScore() > top->bestScore()) top = s.get();
    }
    if (!top) return;
    int random = int(eps / n * 100);
    int memory = ctx_.brain ? ctx_.brain->size : 0;
    say([&] {
        return fmt(tr("Serpientes DQN (aprenden jugando) · históricamente la mejor: %1 (%2) · aún prueban al azar el %3 · recuerdan %4",
                      "DQN snakes (they learn by playing) · historically the best: %1 (%2) · still try at random %3 · remember %4",
                      "Cobras DQN (aprendem jogando) · historicamente a melhor: %1 (%2) · ainda tentam ao acaso %3 · lembram %4"),
                   {words(*top), counted(top->bestScore(), POINTS), percent(random), counted(memory, MOVES)});
    }, colorOf(top->id), now, Voice::INFO, true, REPORT_MS);
}

void Watch::best(int64_t now) {
    const Player* p = ctx_.players ? ctx_.players->best() : nullptr;
    if (!p) return;
    say([p] {
        return fmt(tr("Históricamente el mejor jugador humano: %1 · %2 (%3) · %4", "Historically the best human player: %1 · %2 (%3) · %4",
                      "Historicamente o melhor jogador humano: %1 · %2 (%3) · %4"),
                   {p->name, counted(p->best, POINTS), day(p->bestDay), counted(p->games, GAMES)});
    }, GOLD, now, Voice::INFO, true, REPORT_MS);
}

void Watch::hint(int64_t now) {
    say(tr("Para ver todas las posiciones en detalle: Start. LB muestra u oculta tus puntos y la ayuda; RB, los turnos",
           "To see every snake's standings in detail: Start. LB shows or hides your points and the help; RB, the turns",
           "Para ver todas as posições em detalhe: Start. LB mostra ou oculta seus pontos e a ajuda; RB, os turnos"),
        WHITE, now, Voice::INFO, true, REPORT_MS);
}

void Watch::rules(int64_t now) {
    const sbr::ArenaConfig cfg = ctx_.arena ? ctx_.arena->cfg : sbr::ArenaConfig{};
    int at = cfg.rivalsKillAt;
    std::string line =
        cfg.selfAt >= sbr::Rules::NEVER
            ? tr("Reglas: chocar con el propio cuerpo nunca mata", "Rules: hitting the own body never kills",
                 "Regras: bater no próprio corpo nunca mata")
            : fmt(tr("Reglas: desde %1 puntos una serpiente muere al chocar con su cuerpo",
                     "Rules: from %1 points a snake dies on its own body",
                     "Regras: a partir de %1 pontos uma cobra morre no próprio corpo"), {std::to_string(cfg.selfAt)});
    line += cfg.wallsAt >= sbr::Rules::NEVER
                ? tr("; las paredes nunca matan: el tablero siempre da la vuelta", "; the walls never kill: the board always wraps",
                     "; as paredes nunca matam: o tabuleiro sempre dá a volta")
                : fmt(tr("; desde %1, con las paredes", "; from %1, on the walls", "; a partir de %1, nas paredes"),
                      {std::to_string(cfg.wallsAt)});
    line += at >= sbr::Rules::NEVER
                ? tr("; tocar a otra serpiente no mata en esta partida", "; touching another snake never kills in this match",
                     "; tocar outra cobra não mata nesta partida")
                : fmt(tr("; desde %1, tocar a otra serpiente también mata", "; from %1, touching another snake kills too",
                         "; a partir de %1, tocar outra cobra também mata"), {std::to_string(at)});
    line += cfg.warningTurns <= 0
                ? tr("; cada regla aplica en cuanto se llega a sus puntos", "; each rule applies as soon as its score is reached",
                     "; cada regra vale assim que se chega aos seus pontos")
                : fmt(tr("; cada regla, %1 después de llegar a sus puntos", "; each rule %1 after reaching its score",
                         "; cada regra, %1 depois de chegar aos seus pontos"), {counted(cfg.warningTurns, TURNS)});
    int back = ctx_.arena ? ctx_.arena->cfg.comeback : sbr::COMEBACK_ALWAYS;
    line += back == sbr::COMEBACK_NEVER
                ? tr(". Quien muere queda fuera hasta la próxima ronda; la ronda acaba cuando queda una serpiente",
                     ". Whoever dies is out until the next round; the round ends when one snake is left",
                     ". Quem morre fica fora até a próxima rodada; a rodada acaba quando resta uma cobra")
          : back == sbr::COMEBACK_AUTO
                ? tr(". Quien muere vuelve a jugar hasta que cae la mitad; después queda fuera hasta la próxima ronda",
                     ". Whoever dies plays on until half have fallen; after that they are out until the next round",
                     ". Quem morre volta a jogar até cair a metade; depois fica fora até a próxima rodada")
                : tr(". Quien muere vuelve a jugar; la ronda acaba cuando todas han muerto una vez",
                     ". Whoever dies plays on; the round ends when every snake has died once",
                     ". Quem morre volta a jogar; a rodada acaba quando todas morreram uma vez");
    say(line, WHITE, now, Voice::INFO, true, REPORT_MS);
}

void Watch::fact(int64_t now) {
    int k = fact_++;
    const Fact& f = ctx_.dqnOnly && k % 3 == 0 ? DQN_ONLY : FACTS[k % FACT_COUNT];
    say(tr(f.es, f.en, f.pt), WHITE, now, Voice::INFO, true, LONG_MS);
}

}  // namespace game
