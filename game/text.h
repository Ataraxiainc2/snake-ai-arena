// The game speaks the app's language: Spanish, English or Portuguese.
#pragma once

#include <initializer_list>
#include <string>

namespace game {

enum class Lang { ES, EN, PT };

void setLang(const std::string& code);
Lang lang();
const char* tr(const char* es, const char* en, const char* pt);
// `pattern` with %1, %2... replaced by the values, in order.
std::string fmt(const std::string& pattern, std::initializer_list<std::string> values);
std::string num(long long v);  // 12,345 / 12.345, as the language writes it
std::string fixed(double v, int decimals);

// A noun in the three languages, singular and plural.
struct Noun {
    const char *es1, *es, *en1, *en, *pt1, *pt;
};
inline constexpr Noun POINTS{"punto", "puntos", "point", "points", "ponto", "pontos"};
inline constexpr Noun FOODS{"comida", "comidas", "food", "foods", "comida", "comidas"};
inline constexpr Noun SNAKES{"serpiente", "serpientes", "snake", "snakes", "cobra", "cobras"};
inline constexpr Noun TURNS{"turno", "turnos", "turn", "turns", "turno", "turnos"};
inline constexpr Noun EPISODES{"episodio", "episodios", "episode", "episodes", "episódio", "episódios"};
inline constexpr Noun GAMES{"partida", "partidas", "game", "games", "partida", "partidas"};
inline constexpr Noun THREADS{"hilo", "hilos", "thread", "threads", "thread", "threads"};
inline constexpr Noun TACTICS{"táctica", "tácticas", "tactic", "tactics", "tática", "táticas"};
inline constexpr Noun MOVES{"jugada", "jugadas", "move", "moves", "jogada", "jogadas"};
// "1 punto", "2 puntos": n as the language writes it (num), then the noun, singular for exactly one.
std::string counted(long long n, const Noun& noun);

// A learning snake's philosopher in the app's language (Platón, Platão, Plato).
std::string philosopher(const std::string& name);
// A tactic's file name as words: without the lab, underscores as spaces ("Claude Opus 5.5 High IAN").
std::string speakable(const std::string& name);

}  // namespace game
