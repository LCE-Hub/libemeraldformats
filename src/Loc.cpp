#include <Formats/Loc.hpp>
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

void append_name(std::vector<std::uint8_t> &bytes, const std::string &name) {
  const std::size_t length = name.size() > 0xFFFFU ? 0xFFFFU : name.size();
  append_u16_be(bytes, static_cast<std::uint16_t>(length));
  bytes.insert(bytes.end(), name.begin(),
               name.begin() + static_cast<std::ptrdiff_t>(length));
}

bool read_name(const std::vector<std::uint8_t> &bytes, std::size_t &offset,
               std::size_t end, std::string &name) {
  if (end - offset < 2) {
    return false;
  }
  const std::uint16_t length = read_u16_be(bytes, offset);
  offset += 2;
  if (length > end - offset) {
    return false;
  }
  name.assign(reinterpret_cast<const char *>(bytes.data() + offset), length);
  offset += length;
  return true;
}
}

std::optional<LocFile> parse_loc(const std::vector<std::uint8_t> &bytes) {
  if (bytes.size() < 8) {
    return std::nullopt;
  }
  LocFile file;
  file.version = read_i32_be(bytes, 0);
  const std::int32_t language_count = read_i32_be(bytes, 4);
  if (language_count < 0 || language_count > 4096) {
    return std::nullopt;
  }
  struct Meta {
    std::string id;
    std::int32_t size = 0;
  };
  std::vector<Meta> metas;
  metas.reserve(static_cast<std::size_t>(language_count));
  std::size_t offset = 8;
  for (std::int32_t index = 0; index < language_count; ++index) {
    Meta meta;
    if (!read_name(bytes, offset, bytes.size(), meta.id)) {
      return std::nullopt;
    }
    if (bytes.size() - offset < 4) {
      return std::nullopt;
    }
    meta.size = read_i32_be(bytes, offset);
    offset += 4;
    if (meta.size < 0) {
      return std::nullopt;
    }
    metas.push_back(std::move(meta));
  }
  file.languages.reserve(metas.size());
  for (const Meta &meta : metas) {
    if (static_cast<std::size_t>(meta.size) > bytes.size() - offset) {
      return std::nullopt;
    }
    const std::size_t end = offset + static_cast<std::size_t>(meta.size);
    std::size_t cursor = offset;
    LocLanguage language;
    language.id = meta.id;
    if (end - cursor < 4) {
      return std::nullopt;
    }
    language.version = read_i32_be(bytes, cursor);
    cursor += 4;
    if (language.version > 0) {
      if (cursor >= end) {
        return std::nullopt;
      }
      language.is_static = bytes[cursor] != 0;
      cursor += 1;
    }
    if (!read_name(bytes, cursor, end, language.lang_id)) {
      return std::nullopt;
    }
    if (end - cursor < 4) {
      return std::nullopt;
    }
    const std::int32_t string_count = read_i32_be(bytes, cursor);
    cursor += 4;
    if (string_count < 0 || string_count > 1000000) {
      return std::nullopt;
    }
    language.strings.reserve(static_cast<std::size_t>(string_count));
    for (std::int32_t index = 0; index < string_count; ++index) {
      LocString entry;
      if (!language.is_static &&
          !read_name(bytes, cursor, end, entry.key)) {
        return std::nullopt;
      }
      if (!read_name(bytes, cursor, end, entry.value)) {
        return std::nullopt;
      }
      language.strings.push_back(std::move(entry));
    }
    offset = end;
    file.languages.push_back(std::move(language));
  }
  return file;
}

std::vector<std::uint8_t> serialize_loc(const LocFile &file) {
  std::vector<std::vector<std::uint8_t>> blobs;
  blobs.reserve(file.languages.size());
  for (const LocLanguage &language : file.languages) {
    std::vector<std::uint8_t> blob;
    append_i32_be(blob, language.version);
    if (language.version > 0) {
      blob.push_back(language.is_static ? 1 : 0);
    }
    append_name(blob, language.lang_id);
    append_i32_be(blob, static_cast<std::int32_t>(language.strings.size()));
    for (const LocString &entry : language.strings) {
      if (!language.is_static) {
        append_name(blob, entry.key);
      }
      append_name(blob, entry.value);
    }
    blobs.push_back(std::move(blob));
  }
  std::vector<std::uint8_t> bytes;
  append_i32_be(bytes, file.version);
  append_i32_be(bytes, static_cast<std::int32_t>(file.languages.size()));
  for (std::size_t index = 0; index < file.languages.size(); ++index) {
    append_name(bytes, file.languages[index].id);
    append_i32_be(bytes, static_cast<std::int32_t>(blobs[index].size()));
  }
  for (const std::vector<std::uint8_t> &blob : blobs) {
    bytes.insert(bytes.end(), blob.begin(), blob.end());
  }
  return bytes;
}
}
