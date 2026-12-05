#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
namespace emerald::formats {
bool xmem_decompress(const std::vector<std::uint8_t> &input,
                     std::size_t decompressed_size,
                     std::vector<std::uint8_t> &output);
}
