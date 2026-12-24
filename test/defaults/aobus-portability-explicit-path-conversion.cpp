// SPDX-License-Identifier: MIT

#include <filesystem>

// warn: make the source encoding explicit
std::filesystem::path name{"caf\xc3\xa9"};
std::filesystem::path ascii{"test"};
std::filesystem::path utf8{u8"test"};
// warn: use u8string() or generic_u8string()
auto text = name.string();
