#include <Formats/Arc.hpp>
#include <cstddef>
#include <cstdint>
#include <utility>
namespace emerald::formats {
namespace {
std::uint16_t read_u16_be(const std::vector<std::uint8_t> &bytes,
                          std::size_t offset) {
  return static_cast<std::uint16_t>(
      (static_cast<std::uint16_t>(bytes[offset]) << 8U) |
      static_cast<std::uint16_t>(bytes[offset + 1]));
}

std::int32_t read_i32_be(const std::vector<std::uint8_t> &bytes,
                         std::size_t offset) {
  const std::uint32_t value =
      (static_cast<std::uint32_t>(bytes[offset]) << 24U) |
      (static_cast<std::uint32_t>(bytes[offset + 1]) << 16U) |
      (static_cast<std::uint32_t>(bytes[offset + 2]) << 8U) |
      static_cast<std::uint32_t>(bytes[offset + 3]);
  return static_cast<std::int32_t>(value);
}

void append_u16_be(std::vector<std::uint8_t> &bytes, std::uint16_t value) {
  bytes.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_i32_be(std::vector<std::uint8_t> &bytes, std::int32_t value) {
  const std::uint32_t raw = static_cast<std::uint32_t>(value);
  bytes.push_back(static_cast<std::uint8_t>((raw >> 24U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>((raw >> 16U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>((raw >> 8U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>(raw & 0xFFU));
}
}

std::optional<ArcFile> parse_arc(const std::vector<std::uint8_t> &bytes) {
  if (bytes.size() < 4) {
    return std::nullopt;
  }
  const std::int32_t count = read_i32_be(bytes, 0);
  if (count < 0 || count > 200000) {
    return std::nullopt;
  }
  ArcFile file;
  file.entries.reserve(static_cast<std::size_t>(count));
  std::size_t offset = 4;
  for (std::int32_t index = 0; index < count; ++index) {
    if (bytes.size() - offset < 2) {
      return std::nullopt;
    }
    const std::uint16_t name_length = read_u16_be(bytes, offset);
    offset += 2;
    if (name_length > bytes.size() - offset) {
      return std::nullopt;
    }
    std::string name(reinterpret_cast<const char *>(bytes.data() + offset),
                     name_length);
    offset += name_length;
    if (bytes.size() - offset < 8) {
      return std::nullopt;
    }
    const std::int32_t pointer = read_i32_be(bytes, offset);
    offset += 4;
    const std::int32_t size = read_i32_be(bytes, offset);
    offset += 4;
    ArcEntry entry;
    if (!name.empty() && name.front() == '*') {
      entry.compressed = true;
      name.erase(0, 1);
    }
    entry.filename = std::move(name);
    if (pointer >= 0 && size >= 0) {
      const std::uint64_t begin = static_cast<std::uint64_t>(pointer);
      const std::uint64_t end = begin + static_cast<std::uint64_t>(size);
      if (end <= bytes.size()) {
        const auto first = bytes.begin() + static_cast<std::ptrdiff_t>(begin);
        const auto last = bytes.begin() + static_cast<std::ptrdiff_t>(end);
        entry.data.assign(first, last);
      }
    }
    file.entries.push_back(std::move(entry));
  }
  return file;
}

std::vector<std::uint8_t> serialize_arc(const ArcFile &file) {
  std::vector<std::string> names;
  names.reserve(file.entries.size());
  std::uint64_t header_size = 4;
  for (const ArcEntry &entry : file.entries) {
    std::string name = entry.compressed ? "*" : "";
    name += entry.filename;
    if (name.size() > 0xFFFFU) {
      name.resize(0xFFFFU);
    }
    header_size += 2 + name.size() + 8;
    names.push_back(std::move(name));
  }
  std::vector<std::uint32_t> offsets;
  offsets.reserve(file.entries.size());
  std::uint64_t cursor = header_size;
  for (const ArcEntry &entry : file.entries) {
    if (cursor > 0xFFFFFFFFULL) {
      return {};
    }
    offsets.push_back(static_cast<std::uint32_t>(cursor));
    cursor += entry.data.size();
  }
  if (cursor > 0xFFFFFFFFULL) {
    return {};
  }
  std::vector<std::uint8_t> bytes;
  bytes.reserve(static_cast<std::size_t>(cursor));
  append_i32_be(bytes, static_cast<std::int32_t>(file.entries.size()));
  for (std::size_t index = 0; index < file.entries.size(); ++index) {
    const std::string &name = names[index];
    append_u16_be(bytes, static_cast<std::uint16_t>(name.size()));
    for (const char character : name) {
      bytes.push_back(static_cast<std::uint8_t>(character));
    }
    append_i32_be(bytes, static_cast<std::int32_t>(offsets[index]));
    append_i32_be(bytes, static_cast<std::int32_t>(file.entries[index].data.size()));
  }
  for (const ArcEntry &entry : file.entries) {
    bytes.insert(bytes.end(), entry.data.begin(), entry.data.end());
  }
  return bytes;
}
}
