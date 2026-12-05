#include <Formats/Grf.hpp>
#include "LzxXmem.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <zlib.h>
namespace emerald::formats {
namespace {
std::uint16_t read_u16_be(const std::vector<std::uint8_t> &bytes,
                          std::size_t offset) {
  return static_cast<std::uint16_t>(
      (static_cast<std::uint16_t>(bytes[offset]) << 8U) |
      static_cast<std::uint16_t>(bytes[offset + 1]));
}

std::int16_t read_i16_be(const std::vector<std::uint8_t> &bytes,
                         std::size_t offset) {
  return static_cast<std::int16_t>(read_u16_be(bytes, offset));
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

void append_u8(std::vector<std::uint8_t> &bytes, std::uint8_t value) {
  bytes.push_back(value);
}

void append_u16_be(std::vector<std::uint8_t> &bytes, std::uint16_t value) {
  bytes.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_i16_be(std::vector<std::uint8_t> &bytes, std::int16_t value) {
  append_u16_be(bytes, static_cast<std::uint16_t>(value));
}

void append_u32_be(std::vector<std::uint8_t> &bytes, std::uint32_t value) {
  bytes.push_back(static_cast<std::uint8_t>((value >> 24U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>((value >> 16U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>((value >> 8U) & 0xFFU));
  bytes.push_back(static_cast<std::uint8_t>(value & 0xFFU));
}

void append_i32_be(std::vector<std::uint8_t> &bytes, std::int32_t value) {
  append_u32_be(bytes, static_cast<std::uint32_t>(value));
}

void append_bytes(std::vector<std::uint8_t> &out,
                  const std::vector<std::uint8_t> &data) {
  out.insert(out.end(), data.begin(), data.end());
}

std::vector<std::uint8_t> rle_decode(const std::vector<std::uint8_t> &data) {
  std::vector<std::uint8_t> output;
  output.reserve(data.size());
  constexpr std::uint8_t marker = 0xFFU;
  constexpr std::uint8_t max_length = 0xFEU;
  std::size_t i = 0;
  while (i < data.size()) {
    const std::uint8_t value = data[i++];
    if (value != marker) {
      output.push_back(value);
      continue;
    }
    if (i >= data.size()) {
      throw std::runtime_error("invalid rle");
    }
    const std::uint8_t next = data[i++];
    if (next == marker) {
      output.push_back(marker);
      continue;
    }
    const std::uint8_t length = next;
    if (length > 2 && length <= max_length) {
      if (i >= data.size()) {
        throw std::runtime_error("invalid rle");
      }
      const std::uint8_t run_value = data[i++];
      for (std::size_t j = 0; j < static_cast<std::size_t>(length) + 1; ++j) {
        output.push_back(run_value);
      }
    } else {
      output.push_back(length);
    }
  }
  return output;
}

std::vector<std::uint8_t> rle_encode(const std::vector<std::uint8_t> &data) {
  std::vector<std::uint8_t> output;
  if (data.empty()) {
    return output;
  }
  constexpr std::uint8_t marker = 0xFFU;
  constexpr std::size_t max_length = 0xFEU;
  auto make_run = [&](std::uint8_t value, std::size_t length) {
    if ((length <= 3 && value != marker) || length <= 1) {
      for (std::size_t i = 0; i < length; ++i) {
        if (value == marker) {
          output.push_back(marker);
          output.push_back(marker);
        } else {
          output.push_back(value);
        }
      }
    } else {
      output.push_back(marker);
      output.push_back(static_cast<std::uint8_t>(length - 1));
      output.push_back(value);
    }
  };

  std::uint8_t first_run_value = data[0];
  std::size_t run_length = 1;
  for (std::size_t i = 1; i < data.size(); ++i) {
    const std::uint8_t current_value = data[i];
    if (current_value == first_run_value) {
      ++run_length;
    } else {
      make_run(first_run_value, run_length);
      first_run_value = current_value;
      run_length = 1;
    }
    if (run_length > max_length) {
      make_run(first_run_value, max_length);
      run_length -= max_length;
    }
  }
  make_run(first_run_value, run_length);
  return output;
}

bool zlib_inflate(const std::vector<std::uint8_t> &input,
                  std::size_t expected_size,
                  std::vector<std::uint8_t> &output) {
  output.assign(expected_size, 0);
  z_stream stream{};
  stream.next_in = const_cast<Bytef *>(input.data());
  stream.avail_in = static_cast<uInt>(input.size());
  stream.next_out = output.data();
  stream.avail_out = static_cast<uInt>(output.size());
  int rc = inflateInit(&stream);
  if (rc != Z_OK) {
    return false;
  }
  rc = inflate(&stream, Z_FINISH);
  const std::size_t produced = output.size() - stream.avail_out;
  inflateEnd(&stream);
  if (rc != Z_STREAM_END) {
    return false;
  }
  output.resize(produced);
  return true;
}

bool zlib_inflate_raw(const std::vector<std::uint8_t> &input,
                      std::size_t expected_size,
                      std::vector<std::uint8_t> &output) {
  output.assign(expected_size, 0);
  z_stream stream{};
  stream.next_in = const_cast<Bytef *>(input.data());
  stream.avail_in = static_cast<uInt>(input.size());
  stream.next_out = output.data();
  stream.avail_out = static_cast<uInt>(output.size());
  int rc = inflateInit2(&stream, -15);
  if (rc != Z_OK) {
    return false;
  }
  rc = inflate(&stream, Z_FINISH);
  const std::size_t produced = output.size() - stream.avail_out;
  inflateEnd(&stream);
  if (rc != Z_STREAM_END) {
    return false;
  }
  output.resize(produced);
  return true;
}

std::vector<std::uint8_t> zlib_deflate(const std::vector<std::uint8_t> &input) {
  uLongf bound = compressBound(static_cast<uLong>(input.size()));
  std::vector<std::uint8_t> output(bound);
  z_stream stream{};
  stream.next_in = const_cast<Bytef *>(input.data());
  stream.avail_in = static_cast<uInt>(input.size());
  stream.next_out = output.data();
  stream.avail_out = static_cast<uInt>(output.size());
  if (deflateInit(&stream, Z_BEST_COMPRESSION) != Z_OK) {
    return {};
  }
  const int rc = deflate(&stream, Z_FINISH);
  const std::size_t produced = output.size() - stream.avail_out;
  deflateEnd(&stream);
  if (rc != Z_STREAM_END) {
    return {};
  }
  output.resize(produced);
  return output;
}

std::uint32_t grf_crc32(const std::vector<std::uint8_t> &data) {
  static constexpr std::uint32_t table[16] = {
      0x00000000U, 0x1DB71064U, 0x3B6E20C8U, 0x26D930ACU, 0x76DC4190U,
      0x6B6B51F4U, 0x4DB26158U, 0x5005713CU, 0xEDB88320U, 0xF00F9344U,
      0xD6D6A3E8U, 0xCB61B38CU, 0x9B64C2B0U, 0x86D3D2D4U, 0xA00AE278U,
      0xBDBDF21CU};
  if (data.empty()) {
    return 0;
  }
  std::uint32_t crc = 0xFFFFFFFFU;
  for (const std::uint8_t value : data) {
    crc ^= value;
    crc = table[crc & 0x0FU] ^ (crc >> 4U);
    crc = table[crc & 0x0FU] ^ (crc >> 4U);
  }
  return crc ^ 0xFFFFFFFFU;
}

struct Reader {
  const std::vector<std::uint8_t> &bytes;
  std::size_t pos = 0;
  bool can(std::size_t n) const { return pos + n <= bytes.size(); } //neo: i dunno.. CAN you?
  std::uint8_t u8() {
    if (!can(1)) {
      throw std::runtime_error("eof");
    }
    return bytes[pos++];
  }

  std::uint16_t u16_be() {
    if (!can(2)) {
      throw std::runtime_error("eof");
    }
    const std::uint16_t value = read_u16_be(bytes, pos);
    pos += 2;
    return value;
  }

  std::int16_t i16_be() { return static_cast<std::int16_t>(u16_be()); }
  std::uint32_t u32_be() {
    if (!can(4)) {
      throw std::runtime_error("eof");
    }
    const std::uint32_t value = read_u32_be(bytes, pos);
    pos += 4;
    return value;
  }

  std::int32_t i32_be() { return static_cast<std::int32_t>(u32_be()); }
  std::string string_u16() {
    const std::uint16_t length = u16_be();
    if (!can(length)) {
      throw std::runtime_error("eof");
    }
    std::string value(reinterpret_cast<const char *>(bytes.data() + pos), length);
    pos += length;
    return value;
  }

  std::vector<std::uint8_t> slice(std::size_t n) {
    if (!can(n)) {
      throw std::runtime_error("eof");
    }
    std::vector<std::uint8_t> out(bytes.begin() + static_cast<std::ptrdiff_t>(pos),
                                  bytes.begin() + static_cast<std::ptrdiff_t>(pos + n));
    pos += n;
    return out;
  }
};

std::vector<std::string> read_string_list(Reader &reader) {
  const std::int32_t count = reader.i32_be();
  if (count < 0) {
    throw std::runtime_error("invalid string list");
  }
  std::vector<std::string> list;
  list.reserve(static_cast<std::size_t>(count));
  for (std::int32_t i = 0; i < count; ++i) {
    list.push_back(reader.string_u16());
  }
  return list;
}

void read_game_rule_hierarchy(Reader &reader, GrfNode &parent,
                              const std::vector<std::string> &lut) {
  const std::int32_t count = reader.i32_be();
  if (count < 0) {
    return;
  }
  for (std::int32_t i = 0; i < count; ++i) {
    const std::int32_t name_index = reader.i32_be();
    const std::int32_t param_count = reader.i32_be();
    if (name_index < 0 || static_cast<std::size_t>(name_index) >= lut.size() ||
        param_count < 0) {
      throw std::runtime_error("invalid node");
    }
    GrfNode node;
    node.name = lut[static_cast<std::size_t>(name_index)];
    node.parameters.reserve(static_cast<std::size_t>(param_count));
    for (std::int32_t j = 0; j < param_count; ++j) {
      const std::int32_t key_index = reader.i32_be();
      const std::string value = reader.string_u16();
      if (key_index < 0 || static_cast<std::size_t>(key_index) >= lut.size()) {
        throw std::runtime_error("invalid parameter");
      }
      GrfParameter parameter;
      parameter.name = lut[static_cast<std::size_t>(key_index)];
      parameter.value = value;
      node.parameters.push_back(std::move(parameter));
    }
    parent.children.push_back(std::move(node));
    read_game_rule_hierarchy(reader, parent.children.back(), lut);
  }
}

void append_string_u16(std::vector<std::uint8_t> &out, const std::string &value) {
  const std::uint16_t length =
      value.size() > 0xFFFFU ? 0xFFFFU : static_cast<std::uint16_t>(value.size());
  append_u16_be(out, length);
  for (std::size_t i = 0; i < length; ++i) {
    out.push_back(static_cast<std::uint8_t>(value[i]));
  }
}

void build_lut(const GrfNode &node, std::vector<std::string> &lut) {
  if (node.name != "__ROOT__" && std::find(lut.begin(), lut.end(), node.name) == lut.end()) {
    lut.push_back(node.name);
  }
  for (const GrfParameter &parameter : node.parameters) {
    if (std::find(lut.begin(), lut.end(), parameter.name) == lut.end()) {
      lut.push_back(parameter.name);
    }
  }
  for (const GrfNode &child : node.children) {
    build_lut(child, lut);
  }
}

std::int32_t lut_index(const std::vector<std::string> &lut,
                       const std::string &name) {
  const auto it = std::find(lut.begin(), lut.end(), name);
  if (it == lut.end()) {
    return 0;
  }
  return static_cast<std::int32_t>(std::distance(lut.begin(), it));
}

void write_node(const GrfNode &node, const std::vector<std::string> &lut,
                std::vector<std::uint8_t> &out) {
  append_i32_be(out, static_cast<std::int32_t>(node.children.size()));
  for (const GrfNode &child : node.children) {
    append_i32_be(out, lut_index(lut, child.name));
    append_i32_be(out, static_cast<std::int32_t>(child.parameters.size()));
    for (const GrfParameter &parameter : child.parameters) {
      append_i32_be(out, lut_index(lut, parameter.name));
      append_string_u16(out, parameter.value);
    }
    write_node(child, lut, out);
  }
}
} // namespace

std::optional<GrfFile> parse_grf(const std::vector<std::uint8_t> &data) {
  if (data.size() < 2) {
    return std::nullopt;
  }
  try {
    Reader reader{data, 0};
    const std::uint16_t first_word = reader.u16_be();
    GrfHeader header;
    if (first_word == 0) {
      if (!reader.can(14)) {
        return std::nullopt;
      }
      reader.pos += 14;
      header.compression_level = GrfCompressionLevel::None;
      header.crc = 0xFFFFFFFFU;
      header.compression_type = GrfCompressionType::Unknown;
      header.unknown_data = {0, 0, 0, 0};
    } else {
      if (!reader.can(1 + 4 + 4)) {
        return std::nullopt;
      }
      header.compression_level = static_cast<GrfCompressionLevel>(reader.u8());
      header.crc = reader.u32_be();
      const std::vector<std::uint8_t> unknown = reader.slice(4);
      std::copy(unknown.begin(), unknown.end(), header.unknown_data.begin());
      if (header.unknown_data[3] > 0) {
        return std::nullopt;
      }
      header.compression_type = GrfCompressionType::Zlib;
    }

    std::vector<std::uint8_t> body_data;
    std::vector<std::uint8_t> no_rle_data;
    if (header.compression_level != GrfCompressionLevel::None) {
      const std::int32_t decompressed_size = reader.i32_be();
      const std::int32_t compressed_size = reader.i32_be();
      if (decompressed_size < 0 || compressed_size < 0) {
        return std::nullopt;
      }
      const std::vector<std::uint8_t> compressed =
          reader.slice(static_cast<std::size_t>(compressed_size));
      std::vector<std::uint8_t> decompressed;
      if (!zlib_inflate(compressed, static_cast<std::size_t>(decompressed_size),
                        decompressed)) {
        if (!zlib_inflate_raw(
                compressed, static_cast<std::size_t>(decompressed_size),
                decompressed)) {
          bool done = false;
          if (compressed.size() > 4) {
            const std::uint32_t inner_size = read_u32_be(compressed, 0);
            const std::vector<std::uint8_t> payload(
                compressed.begin() + 4, compressed.end());
            if (inner_size > 0 && inner_size <= 16 * 1024 * 1024) {
              if (zlib_inflate_raw(payload, inner_size, decompressed) ||
                  zlib_inflate(payload, inner_size, decompressed)) {
                done = true;
              }
            }
          }
          if (!done &&
              !xmem_decompress(compressed,
                               static_cast<std::size_t>(decompressed_size),
                               decompressed)) {
            return std::nullopt;
          }
        }
      }
      if (static_cast<int>(header.compression_level) >
          static_cast<int>(GrfCompressionLevel::Compressed)) {
        no_rle_data = decompressed;
        body_data = rle_decode(decompressed);
      } else {
        body_data = std::move(decompressed);
      }
    } else {
      body_data.assign(data.begin() + static_cast<std::ptrdiff_t>(reader.pos),
                       data.end());
    }

    auto parse_body = [&](const std::vector<std::uint8_t> &bytes) -> std::optional<GrfFile> {
      Reader body{bytes, 0};
      const std::vector<std::string> lut = read_string_list(body);
      const std::int32_t file_count = body.i32_be();
      if (file_count < 0) {
        return std::nullopt;
      }
      GrfFile file;
      file.header = header;
      file.files.reserve(static_cast<std::size_t>(file_count));
      for (std::int32_t i = 0; i < file_count; ++i) {
        GrfFileEntry entry;
        entry.filename = body.string_u16();
        const std::int32_t size = body.i32_be();
        if (size < 0) {
          return std::nullopt;
        }
        entry.data = body.slice(static_cast<std::size_t>(size));
        file.files.push_back(std::move(entry));
      }
      file.root.name = "__ROOT__";
      read_game_rule_hierarchy(body, file.root, lut);
      return file;
    };

    if (auto parsed = parse_body(body_data)) {
      return parsed;
    }
    if (!no_rle_data.empty()) {
      if (auto parsed = parse_body(no_rle_data)) {
        return parsed;
      }
    }
    return std::nullopt;
  } catch (const std::exception &) {
    return std::nullopt;
  }
}

std::vector<std::uint8_t> serialize_grf(const GrfFile &file) {
  std::vector<std::string> lut;
  build_lut(file.root, lut);
  std::vector<std::uint8_t> uncompressed;
  append_i32_be(uncompressed, static_cast<std::int32_t>(lut.size()));
  for (const std::string &name : lut) {
    append_string_u16(uncompressed, name);
  }
  append_i32_be(uncompressed, static_cast<std::int32_t>(file.files.size()));
  for (const GrfFileEntry &entry : file.files) {
    append_string_u16(uncompressed, entry.filename);
    append_i32_be(uncompressed, static_cast<std::int32_t>(entry.data.size()));
    append_bytes(uncompressed, entry.data);
  }
  write_node(file.root, lut, uncompressed);
  std::vector<std::uint8_t> body = uncompressed;
  if (static_cast<int>(file.header.compression_level) >=
      static_cast<int>(GrfCompressionLevel::CompressedRle)) {
    body = rle_encode(body);
  }
  std::vector<std::uint8_t> compressed;
  if (static_cast<int>(file.header.compression_level) >=
      static_cast<int>(GrfCompressionLevel::Compressed)) {
    compressed = zlib_deflate(body);
    if (compressed.empty() && !body.empty()) {
      return {};
    }
    body = std::move(compressed);
  }

  std::uint32_t crc = file.header.crc;
  if (file.header.compression_level == GrfCompressionLevel::CompressedRleCrc) {
    crc = grf_crc32(body);
  }

  std::vector<std::uint8_t> out;
  append_u16_be(out, 1);
  append_u8(out, static_cast<std::uint8_t>(file.header.compression_level));
  append_u32_be(out, crc);
  for (std::size_t i = 0; i < 4; ++i) {
    append_u8(out, file.header.unknown_data[i]);
  }
  if (static_cast<int>(file.header.compression_level) >=
      static_cast<int>(GrfCompressionLevel::Compressed)) {
    append_i32_be(out, static_cast<std::int32_t>(uncompressed.size()));
    append_i32_be(out, static_cast<std::int32_t>(body.size()));
  }
  append_bytes(out, body);
  return out;
}

GrfFile create_default_grf() {
  GrfFile file;
  file.header.compression_level = GrfCompressionLevel::CompressedRle;
  file.header.crc = 0;
  file.header.compression_type = GrfCompressionType::Zlib;
  file.header.unknown_data = {0, 0, 0, 0};
  file.root.name = "__ROOT__";
  return file;
}
} // namespace emerald::formats
