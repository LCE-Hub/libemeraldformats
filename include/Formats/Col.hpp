#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace emerald::formats {
struct ColorEntry {
  std::string name;
  std::uint32_t color = 0xFFFFFFFFU;
};

struct WorldColorEntry {
  std::string name;
  std::uint32_t water_color = 0xFFFFFFFFU;
  std::uint32_t underwater_color = 0xFFFFFFFFU;
  std::uint32_t fog_color = 0xFFFFFFFFU;
};

struct ColFile {
  std::int32_t version = 0;
  std::vector<ColorEntry> colors;
  std::vector<WorldColorEntry> world_colors;
};

std::optional<ColFile> parse_col(const std::vector<std::uint8_t> &data);
std::vector<std::uint8_t> serialize_col(const ColFile &file);
}
