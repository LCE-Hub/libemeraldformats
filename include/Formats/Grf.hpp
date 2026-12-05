#pragma once
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
namespace emerald::formats {
enum class GrfCompressionLevel : std::uint8_t {
  None = 0,
  Compressed = 1,
  CompressedRle = 2,
  CompressedRleCrc = 3
};

enum class GrfCompressionType : std::int8_t {
  Unknown = -1,
  Zlib = 0,
  Deflate = 1,
  XMem = 2
};

struct GrfHeader {
  GrfCompressionLevel compression_level = GrfCompressionLevel::None;
  std::uint32_t crc = 0xFFFFFFFFU;
  GrfCompressionType compression_type = GrfCompressionType::Unknown;
  std::array<std::uint8_t, 4> unknown_data{0, 0, 0, 0};
};

struct GrfFileEntry {
  std::string filename;
  std::vector<std::uint8_t> data;
};

struct GrfParameter {
  std::string name;
  std::string value;
};

struct GrfNode {
  std::string name;
  std::vector<GrfParameter> parameters;
  std::vector<GrfNode> children;
};

struct GrfFile {
  GrfHeader header;
  std::vector<GrfFileEntry> files;
  GrfNode root;
};

std::optional<GrfFile> parse_grf(const std::vector<std::uint8_t> &data);
std::vector<std::uint8_t> serialize_grf(const GrfFile &file);
GrfFile create_default_grf();
} // namespace emerald::formats
