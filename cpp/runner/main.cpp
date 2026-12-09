// sbr: the PC runner of the C++ Snake Battle Royale arena.
#include <cstdio>
#include <string>
#include <vector>

#include "common.h"

static const char* USAGE = R"(Snake Battle Royale - C++ arena (same game as SNAKES.py and the Kotlin arena)

  check [FILE.cpp ...]        check, compile and test tactic files (all of ../tactics/cpp/ when none is given):
                              the safe-subset checker, then 216 random positions and a 400-snake crowd
  run   [--hours H | --ticks N] [--round-minutes M] [--snakes N] [--foods N] [--cells WxH] [--fps F (0 = max)]
        [--threads T] [--fuel F] [--seed S] [--refs] [--ref-copies K] [--no-dqn] [--save-minutes M]
        [--bundle FILE] [--out DIR] [--rivals-kill-at N|never]
        [--comeback always|never|auto]
                              unattended tournament of the tactics bundle with learning DQN snakes; writes
                              DIR/telemetry.json and DIR/q_tables.bin (default DIR: build/run)
  bench [--snakes 400] [--cells 390x180] [--threads T] [--dqn N] [--warmup W] [--ticks T] [--seed S]
        [--digest N] [--no-files] [--no-time-limit] [--fuel F] [--ref NAME] [--fill-loaded] [--rivals-kill-at N|never]
        [--comeback always|never|auto]
                              a real game at full speed, timed; --digest N prints a CRC of the game every N turns

  Bundles: --bundle (default build/bundles/tactics), --refs-bundle (default build/bundles/reference), built by
  tools/sbr_build.py (see README.md).
)";

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    std::string cmd = args.empty() ? "help" : args[0];
    sbr::Options o(std::vector<std::string>(args.begin() + (args.empty() ? 0 : 1), args.end()));
    int code;
    if (cmd == "bench") code = sbr::benchCommand(o);
    else if (cmd == "run") code = sbr::runCommand(o);
    else if (cmd == "check") code = sbr::checkCommand(o);
    else {
        std::fputs(USAGE, stdout);
        code = cmd == "help" || cmd == "--help" ? 0 : 2;
    }
    std::fflush(stdout);
    return code;
}
