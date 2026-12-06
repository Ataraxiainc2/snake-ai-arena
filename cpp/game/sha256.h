// SHA-256 of a file, to check a downloaded tactics bundle against its manifest.
#pragma once

#include <string>

namespace game {

// Lower-case hex digest, or empty when the file cannot be read.
std::string sha256File(const std::string& path);
std::string sha256(const void* data, size_t n);

}  // namespace game
