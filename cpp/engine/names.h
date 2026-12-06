// Tactic names (the file name is the snake's name), v2 since 2026-10-24: Lab-Model[_Effort][_TAG]. Lab: who made the
// model, in one word as the lab writes it; Model: the lab's own name for it, spaces as "_"; Effort: _Minimal, _Low,
// _Medium, _High, _XHigh or _Max; TAG: capitals, to tell two entries of the same model apart.
#pragma once

#include <cstring>
#include <string>

namespace sbr::Names {

// Old name -> v2 name of every entry that had played before the rename: its records follow it.
constexpr const char* RENAMED[][2] = {
    {"Cursor_Grok_4.6_Medium", "xAI-Grok_4.6_Medium"},
    {"Devin_SWE-1.6_Slow", "Cognition-SWE-1.6_Slow"},
    {"Github_Copilot_mai-code-1.1-flash", "Microsoft-MAI-Code-1.1-Flash"},
    {"KIRO_UNKNOWN", "Unknown-Kiro"},
    {"TRAE_Seed_2.1_Turbo", "ByteDance-Seed_2.1_Turbo"},
    {"OpenAI-GPT-5.6_terra_high", "OpenAI-GPT-5.6_Terra_High"},
    {"Moonshot_AI-Kimi_K2.8 Preview", "MoonshotAI-Kimi_K2.8_Preview"},
    {"Moonshot_AI-Kimi_K3_High", "MoonshotAI-Kimi_K3_High"},
};

// The name an entry had before the rename, for records saved under it; null when it was not renamed.
inline const char* before(const std::string& name) {
    for (auto& r : RENAMED)
        if (name == r[1]) return r[0];
    return nullptr;
}

}  // namespace sbr::Names
