#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace emerald::formats {
struct ArcEntry {
  std::string filename;
  bool compressed = false;
  std::vector<std::uint8_t> data;
};

struct ArcFile {
  std::vector<ArcEntry> entries;
};

std::optional<ArcFile> parse_arc(const std::vector<std::uint8_t> &data);
std::vector<std::uint8_t> serialize_arc(const ArcFile &file);
}
