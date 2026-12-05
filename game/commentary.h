// The comment of the player's own AI model on an episode, through the console (gamdroid.h ai_*): only when
// EmuGaMind says the player has set one up in their profile; otherwise nothing about AI is shown or said. One
// request at an episode's end (if the setup wants it) or when the player asks from the game menu, never per turn.
// The prompt is short and carries the episode's facts; the answer is plain text to show and read aloud.
#pragma once

#include <string>

#include "gamdroid.h"
#include "match.h"

namespace game {

class Commentary {
public:
    explicit Commentary(const gd_host* host) : host_(host) {}

    // The player has a model ready (asked of the console each time: it can change while the game runs).
    bool available() const;
    bool waiting() const { return ticket_ > 0; }
    // Sends the prompt for this snapshot; false when there is no model or a request is still waiting. `ended`: the
    // episode is over (otherwise it is the episode so far).
    bool ask(const Snapshot& s, bool ended);
    // Once a frame: picks up the answer when it has come.
    void poll();
    // The latest answer and the model that wrote it, once; false when there is none new. `failed` is set when the
    // last request came back without an answer.
    bool take(std::string& text, std::string& model, bool& failed);

    // What the model is asked, in English, answering in the game's language.
    static std::string prompt(const Snapshot& s, bool ended);

private:
    const gd_host* host_;
    int ticket_ = 0;
    bool ready_ = false, failed_ = false;
    std::string text_, model_;
};

}  // namespace game
