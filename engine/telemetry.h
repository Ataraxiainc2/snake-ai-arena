// telemetry.json: the Kotlin arena's telemetry_kotlin.json layout (one line per ranking row and per tactic). ms are
// per decide() call (wall clock, for information); "timeouts" counts calls cut off for lack of fuel.
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "arena.h"

namespace sbr {

class Brain;

namespace Telemetry {

// A JSON value written as is (the caller builds it with json()).
using Fields = std::vector<std::pair<std::string, std::string>>;

std::string json(const std::string& s);
std::string json(double v);

// updated: the local time as "yyyy-MM-dd HH:mm:ss" (the caller's clock); run: extra fields under arena.run.
bool write(const std::string& file, const Arena& a, const Brain* brain, const Fields& run,
           const std::vector<std::string>& events, const std::string& updated, const std::string& engine = "cpp");

}  // namespace Telemetry
}  // namespace sbr
