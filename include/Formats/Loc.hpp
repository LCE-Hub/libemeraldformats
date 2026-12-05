#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace emerald::formats {
struct LocString {
  std::string key;
  std::string value;
};

struct LocLanguage {
  std::string id;
  std::int32_t version = 0;
  bool is_static = false;
  std::string lang_id;
  std::vector<LocString> strings;
};

struct LocFile {
  std::int32_t version = 0;
  std::vector<LocLanguage> languages;
};

std::optional<LocFile> parse_loc(const std::vector<std::uint8_t> &data);
std::vector<std::uint8_t> serialize_loc(const LocFile &file);
}
