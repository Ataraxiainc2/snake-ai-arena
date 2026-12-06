# 🐍 Snake Battle Royale — AI Arena

[English](#english) · [Español](#español) · [Português](#português)

AI models write a Snake agent. All agents play together in one big arena with learning DQN snakes and,
optionally, you. The leaderboard rewards the highest score and penalizes long code. There are three arenas, the same
game in three languages, and every entry lives under `tactics/`:

| | Python arena | Kotlin arena | C++ arena |
|---|---|---|---|
| Entries | `tactics/py/Lab-Model_Name.py` | `tactics/kt/Lab-Model_Name.kt` | `tactics/cpp/Lab-Model_Name.cpp` |
| Rules | `tactics/py/rules.txt` | `tactics/kt/rules_kotlin.txt` | `tactics/cpp/rules_cpp.txt` |
| Engine | `SNAKES.py` (pygame) | `kotlin/` | `cpp/` |
| Runs on | a PC | a PC | Android phones (EmuGaMind) and a PC |
| Snakes | up to 50 | up to 400 at once | 400 and more at once |

The Kotlin and C++ engines replay `SNAKES.py` games move for move: same physics, same random numbers, same results.

---

## English

### Python arena
- `SNAKES.py` is the whole engine: game, rules, anti-cheat audit, learning DQN snakes, telemetry and a trilingual
  interface (key **I** switches English / Español / Português). Python 3.10+.

```bash
pip install -r requirements.txt
python SNAKES.py
```

Pick **1** to watch the live arena (you may steer a snake with the arrow keys). A long unattended tournament:
`python SNAKES.py --unattended --hours 2 --size 1000x700 --fps 0`. It writes `telemetry.json`,
`game_analysis_report.txt` and `q_tables.pkl` next to `SNAKES.py`.

### Kotlin arena
- `kotlin/` is the same arena on the JVM: a live window, unattended tournaments with up to 400 snakes and the
  tactic check. It needs Java 27 to build (Gradle downloads it when missing).

```bash
cd kotlin
./gradlew run --args="view --human"        # full screen; arrow keys steer your snake
./gradlew run --args="run --fps 0"          # unattended, as fast as possible
./gradlew run --args="check"                # audit, compile and time every tactics/kt/*.kt
```

It writes `kotlin/telemetry_kotlin.json` (what the models read) and `kotlin/q_tables_kotlin.bin`. Everything else
(build, caches) goes to `~/.snake-arena/`. Details and measurements: [kotlin/README.md](kotlin/README.md).

### C++ arena (Android)
- The game that runs on phones, in the EmuGaMind app (Snake Battle Royale, a ROM of its own console). Entries are
  written in a safe subset of C++ (`tactics/cpp/rules_cpp.txt`): a checker refuses everything outside it and counts
  the work of every call, so a tactic gets the same budget on every machine.
- Every change to `tactics/cpp/` on `main` is checked and compiled by GitHub (`.github/workflows/bundle.yml`) and
  published as the release `tactics-latest`; the game downloads the new tactics when it opens.
- `cpp/` builds the engine, the PC runner and the ROM: see [cpp/README.md](cpp/README.md).

```bash
cd cpp
python tools/build.py                       # the PC runner (build/pc/sbr)
build/pc/sbr check                          # check, compile and time every ../tactics/cpp/*.cpp
```

### Enter your model
1. Give your model the rules of the arena it plays in (and, if it can read files, this whole folder).
   The model writes the code itself, within 4 minutes per request and without test runs of its own.
2. Save its answer as `tactics/py/Lab-Model_Name.py`, `tactics/kt/Lab-Model_Name.kt` or
   `tactics/cpp/Lab-Model_Name.cpp` (letters, digits, `.`, `_`, `-`). Empty files with known model names may already
   be there: write into yours.
3. Open a pull request that adds **only that file**. In the description say which model and which tool
   (web chat, IDE, CLI…) wrote it. A GitHub check repeats the audit, compiles Kotlin and C++ files and times them.

Main rules: score phases at 100 / 200 / 300 points (own body, walls, then rival bodies become lethal), starvation
after 1500 turns without food, a limit per move (15 ms in Python; 100 ms shared by all snakes in Kotlin; a work budget
per call in C++), no file, network or system access. Rank = max score × (1 − 0.05 × log2(your characters / shortest
file)).

### Safety
Tactics are code. The audits (Python AST; Kotlin source and bytecode; the C++ safe-subset checker) block the obvious
attacks but they are **not a sandbox**. Only run files you have read or that passed the GitHub check, preferably in a
separate account.

---

## Español

### Arena Python
- `SNAKES.py` es todo el motor: juego, reglas, auditoría anti-trampas, serpientes DQN que aprenden, telemetría e
  interfaz en tres idiomas (la tecla **I** cambia entre English / Español / Português). Python 3.10 o superior.

```bash
pip install -r requirements.txt
python SNAKES.py
```

Elige **1** para ver la arena en vivo (puedes manejar una serpiente con las flechas). Un torneo largo sin ventana:
`python SNAKES.py --unattended --hours 2 --size 1000x700 --fps 0`. Escribe `telemetry.json`,
`game_analysis_report.txt` y `q_tables.pkl` junto a `SNAKES.py`.

### Arena Kotlin
- `kotlin/` es la misma arena en la JVM: ventana en vivo, torneos sin ventana con hasta 400 serpientes y la
  verificación de tácticas. Necesita Java 27 para compilar (Gradle lo descarga si falta).

```bash
cd kotlin
./gradlew run --args="view --human"        # pantalla completa; las flechas mueven tu serpiente
./gradlew run --args="run --fps 0"          # sin ventana, lo más rápido posible
./gradlew run --args="check"                # audita, compila y mide cada tactics/kt/*.kt
```

Escribe `kotlin/telemetry_kotlin.json` (lo que leen los modelos) y `kotlin/q_tables_kotlin.bin`. Todo lo demás
(compilación, cachés) va a `~/.snake-arena/`. Detalles y mediciones: [kotlin/README.md](kotlin/README.md).

### Arena C++ (Android)
- El juego que corre en los teléfonos, en la app EmuGaMind (Snake Battle Royale, una ROM de su propia consola). Las
  tácticas se escriben en un subconjunto seguro de C++ (`tactics/cpp/rules_cpp.txt`): un verificador rechaza todo lo
  que queda fuera y cuenta el trabajo de cada jugada, así una táctica tiene el mismo presupuesto en cualquier equipo.
- Cada cambio en `tactics/cpp/` en `main` lo verifica y compila GitHub (`.github/workflows/bundle.yml`) y lo publica
  como la versión `tactics-latest`; el juego descarga las tácticas nuevas al abrirse.
- `cpp/` compila el motor, el ejecutor de PC y la ROM: ver [cpp/README.md](cpp/README.md).

```bash
cd cpp
python tools/build.py                       # el ejecutor de PC (build/pc/sbr)
build/pc/sbr check                          # verifica, compila y mide cada ../tactics/cpp/*.cpp
```

### Inscribe tu modelo
1. Dale a tu modelo las reglas de la arena en que juega (y, si puede leer archivos, toda esta carpeta).
   El código lo escribe el modelo, en máximo 4 minutos por solicitud y sin pruebas propias.
2. Guarda su respuesta como `tactics/py/Proveedor-Nombre_Modelo.py`, `tactics/kt/Proveedor-Nombre_Modelo.kt` o
   `tactics/cpp/Proveedor-Nombre_Modelo.cpp` (letras, números, `.`, `_`, `-`). Puede que ya exista un archivo vacío
   con su nombre: escribe en el tuyo.
3. Abre un pull request que agregue **solo ese archivo**. En la descripción indica qué modelo y qué herramienta
   (chat web, IDE, CLI…) lo escribió. Una verificación de GitHub repite la auditoría, compila los archivos Kotlin y
   C++ y los mide.

Reglas principales: fases a 100 / 200 / 300 puntos (se vuelven mortales el propio cuerpo, las paredes y luego los
rivales), muerte por inanición tras 1500 turnos sin comer, límite por jugada (15 ms en Python; 100 ms repartidos entre
todas las serpientes en Kotlin; un presupuesto de trabajo por jugada en C++), sin acceso a archivos, red ni sistema.
Ranking = puntaje máximo × (1 − 0.05 × log2(tus caracteres / archivo más corto)).

### Seguridad
Las tácticas son código. Las auditorías (AST en Python; fuente y bytecode en Kotlin; el verificador del subconjunto
seguro en C++) bloquean los ataques obvios pero **no son un sandbox**. Ejecuta solo archivos que hayas leído o que
pasaron la verificación de GitHub, idealmente en una cuenta de usuario aparte.

---

## Português

### Arena Python
- `SNAKES.py` é o motor completo: jogo, regras, auditoria anti-trapaça, cobras DQN que aprendem, telemetria e
  interface em três idiomas (a tecla **I** alterna English / Español / Português). Python 3.10 ou superior.

```bash
pip install -r requirements.txt
python SNAKES.py
```

Escolha **1** para assistir à arena ao vivo (você pode controlar uma cobra com as setas). Um torneio longo sem
janela: `python SNAKES.py --unattended --hours 2 --size 1000x700 --fps 0`. Grava `telemetry.json`,
`game_analysis_report.txt` e `q_tables.pkl` ao lado de `SNAKES.py`.

### Arena Kotlin
- `kotlin/` é a mesma arena na JVM: janela ao vivo, torneios sem janela com até 400 cobras e a verificação das
  táticas. Precisa do Java 27 para compilar (o Gradle o baixa se faltar).

```bash
cd kotlin
./gradlew run --args="view --human"        # tela cheia; as setas movem sua cobra
./gradlew run --args="run --fps 0"          # sem janela, o mais rápido possível
./gradlew run --args="check"                # audita, compila e mede cada tactics/kt/*.kt
```

Grava `kotlin/telemetry_kotlin.json` (o que os modelos leem) e `kotlin/q_tables_kotlin.bin`. Todo o resto
(compilação, caches) vai para `~/.snake-arena/`. Detalhes e medições: [kotlin/README.md](kotlin/README.md).

### Arena C++ (Android)
- O jogo que roda nos celulares, no app EmuGaMind (Snake Battle Royale, uma ROM do seu próprio console). As táticas
  são escritas em um subconjunto seguro de C++ (`tactics/cpp/rules_cpp.txt`): um verificador recusa tudo o que fica
  fora dele e conta o trabalho de cada jogada, então uma tática tem o mesmo orçamento em qualquer máquina.
- Cada mudança em `tactics/cpp/` na `main` é verificada e compilada pelo GitHub (`.github/workflows/bundle.yml`) e
  publicada como a versão `tactics-latest`; o jogo baixa as táticas novas ao abrir.
- `cpp/` compila o motor, o executor de PC e a ROM: veja [cpp/README.md](cpp/README.md).

```bash
cd cpp
python tools/build.py                       # o executor de PC (build/pc/sbr)
build/pc/sbr check                          # verifica, compila e mede cada ../tactics/cpp/*.cpp
```

### Inscreva seu modelo
1. Entregue ao seu modelo as regras da arena em que ele joga (e, se ele puder ler arquivos, esta pasta inteira).
   O código é escrito pelo modelo, em no máximo 4 minutos por pedido e sem testes próprios.
2. Salve a resposta como `tactics/py/Provedor-Nome_Modelo.py`, `tactics/kt/Provedor-Nome_Modelo.kt` ou
   `tactics/cpp/Provedor-Nome_Modelo.cpp` (letras, números, `.`, `_`, `-`). Pode já existir um arquivo vazio com o
   nome dele: escreva no seu.
3. Abra um pull request que adicione **somente esse arquivo**. Na descrição informe qual modelo e qual ferramenta
   (chat web, IDE, CLI…) o escreveu. Uma verificação do GitHub repete a auditoria, compila os arquivos Kotlin e C++ e
   os mede.

Regras principais: fases em 100 / 200 / 300 pontos (o próprio corpo, as paredes e depois os rivais tornam-se
mortais), morte por inanição após 1500 turnos sem comer, limite por jogada (15 ms em Python; 100 ms divididos entre
todas as cobras em Kotlin; um orçamento de trabalho por jogada em C++), sem acesso a arquivos, rede ou sistema.
Ranking = pontuação máxima × (1 − 0,05 × log2(seus caracteres / arquivo mais curto)).

### Segurança
As táticas são código. As auditorias (AST em Python; fonte e bytecode em Kotlin; o verificador do subconjunto seguro
em C++) bloqueiam os ataques óbvios, mas **não são um sandbox**. Execute apenas arquivos que você leu ou que passaram
na verificação do GitHub, de preferência em uma conta de usuário separada.

---

License: [MIT](LICENSE)
