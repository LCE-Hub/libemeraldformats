#include <Formats/Col.hpp>
#include <algorithm>
#include <cstddef>
namespace emerald::formats {
namespace {
std::uint16_t read_u16_be(const std::vector<std::uint8_t> &bytes,
                          std::size_t offset) {
  return static_cast<std::uint16_t>(
      (static_cast<std::uint16_t>(bytes[offset]) << 8U) |
      static_cast<std::uint16_t>(bytes[offset + 1]));
}

std::uint32_t read_u32_be(const std::vector<std::uint8_t> &bytes,
                          std::size_t offset) {
  return (static_cast<std::uint32_t>(bytes[offset]) << 24U) |
         (static_cast<std::uint32_t>(bytes[offset + 1]) << 16U) |
         (static_cast<std::uint32_t>(bytes[offset + 2]) << 8U) |
         static_cast<std::uint32_t>(bytes[offset + 3]);
}

std::int32_t read_i32_be(const std::vector<std::uint8_t> &bytes,
                         std::size_t offset) {
  return static_cast<std::int32_t>(read_u32_be(bytes, offset));
}

void append_u16_be(std::vector<std::uint8_t> &bytes, std::uint16_t value) {
  bytes.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_u32_be(std::vector<std::uint8_t> &bytes, std::uint32_t value) {
  bytes.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_name(std::vector<std::uint8_t> &bytes, const std::string &name) {
  const std::size_t length = std::min<std::size_t>(name.size(), 0xFFFFU);
  append_u16_be(bytes, static_cast<std::uint16_t>(length));
  bytes.insert(bytes.end(), name.begin(),
               name.begin() + static_cast<std::ptrdiff_t>(length));
}
}

std::optional<ColFile> parse_col(const std::vector<std::uint8_t> &bytes) {
  if (bytes.size() < 8) {
    return std::nullopt;
  }
  std::size_t offset = 0;
  ColFile file;
  file.version = read_i32_be(bytes, offset);
  offset += 4;
  const std::int32_t color_count = read_i32_be(bytes, offset);
  offset += 4;
  if (color_count < 0) {
    return std::nullopt;
  }
  file.colors.reserve(static_cast<std::size_t>(color_count));
  for (std::int32_t index = 0; index < color_count; ++index) {
    if (offset + 2 > bytes.size()) {
      return std::nullopt;
    }
    const std::uint16_t name_length = read_u16_be(bytes, offset);
    offset += 2;
    if (name_length > bytes.size() - offset ||
        bytes.size() - offset - name_length < 4) {
      return std::nullopt;
    }
    std::string name(reinterpret_cast<const char *>(bytes.data() + offset),
                     name_length);
    offset += name_length;
    const std::uint32_t color = read_u32_be(bytes, offset);
    offset += 4;
    file.colors.push_back(ColorEntry{std::move(name), color});
  }
  if (file.version > 0 && offset < bytes.size()) {
    if (offset + 4 > bytes.size()) {
      return std::nullopt;
    }
    const std::int32_t world_count = read_i32_be(bytes, offset);
    offset += 4;
    if (world_count < 0) {
      return std::nullopt;
    }
    file.world_colors.reserve(static_cast<std::size_t>(world_count));
    for (std::int32_t index = 0; index < world_count; ++index) {
      if (offset + 2 > bytes.size()) {
        return std::nullopt;
      }
      const std::uint16_t name_length = read_u16_be(bytes, offset);
      offset += 2;
      if (name_length > bytes.size() - offset ||
          bytes.size() - offset - name_length < 12) {
        return std::nullopt;
      }
      std::string name(reinterpret_cast<const char *>(bytes.data() + offset),
                       name_length);
      offset += name_length;
      const std::uint32_t water = read_u32_be(bytes, offset);
      offset += 4;
      const std::uint32_t underwater = read_u32_be(bytes, offset);
      offset += 4;
      const std::uint32_t fog = read_u32_be(bytes, offset);
      offset += 4;
      file.world_colors.push_back(
          WorldColorEntry{std::move(name), water, underwater, fog});
    }
  }
  return file;
}

std::vector<std::uint8_t> serialize_col(const ColFile &file) {
  std::vector<std::uint8_t> bytes;
  append_u32_be(bytes, static_cast<std::uint32_t>(file.version));
  append_u32_be(bytes, static_cast<std::uint32_t>(file.colors.size()));
  for (const ColorEntry &color : file.colors) {
    append_name(bytes, color.name);
    append_u32_be(bytes, color.color);
  }
  if (file.version > 0) {
    append_u32_be(bytes, static_cast<std::uint32_t>(file.world_colors.size()));
    for (const WorldColorEntry &color : file.world_colors) {
      append_name(bytes, color.name);
      append_u32_be(bytes, color.water_color);
      append_u32_be(bytes, color.underwater_color);
      append_u32_be(bytes, color.fog_color);
    }
  }
  return bytes;
}
}
