#include <cstdio>
#include "LzxXmem.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
namespace emerald::formats {
namespace {
constexpr int LZX_MIN_MATCH = 2;
constexpr int LZX_MAX_MATCH = 257;
constexpr int LZX_NUM_CHARS = 256;
constexpr int LZX_PRETREE_NUM_ELEMENTS = 20;
constexpr int LZX_ALIGNED_NUM_ELEMENTS = 8;
constexpr int LZX_NUM_PRIMARY_LENGTHS = 7;
constexpr int LZX_NUM_SECONDARY_LENGTHS = 249;
constexpr int LZX_PRETREE_MAXSYMBOLS = 20;
constexpr int LZX_PRETREE_TABLEBITS = 6;
constexpr int LZX_MAINTREE_MAXSYMBOLS = 656;
constexpr int LZX_MAINTREE_TABLEBITS = 12;
constexpr int LZX_LENGTH_MAXSYMBOLS = 250;
constexpr int LZX_LENGTH_TABLEBITS = 12;
constexpr int LZX_ALIGNED_MAXSYMBOLS = 8;
constexpr int LZX_ALIGNED_TABLEBITS = 7;
constexpr int LZX_LENTABLE_SAFETY = 64;
enum BlockType : std::uint32_t {
  BLOCKTYPE_INVALID = 0,
  BLOCKTYPE_VERBATIM = 1,
  BLOCKTYPE_ALIGNED = 2,
  BLOCKTYPE_UNCOMPRESSED = 3
};

struct BitBuffer {
  const std::uint8_t *data = nullptr;
  std::size_t size = 0;
  std::size_t pos = 0;
  std::uint32_t buffer = 0;
  std::uint8_t bitsleft = 0;
  void init() {
    buffer = 0;
    bitsleft = 0;
  }

  void ensure_bits(std::uint8_t bits) {
    while (bitsleft < bits) {
      if (pos + 1 >= size) {
        if (pos < size) {
          std::uint32_t lo = data[pos++];
          std::uint32_t hi = 0;
          buffer |= ((hi << 8) | lo) << (32 - 16 - bitsleft);
          bitsleft = static_cast<std::uint8_t>(bitsleft + 16);
        }
        return;
      }
      std::uint32_t lo = data[pos++];
      std::uint32_t hi = data[pos++];
      buffer |= ((hi << 8) | lo) << (32 - 16 - bitsleft);
      bitsleft = static_cast<std::uint8_t>(bitsleft + 16);
    }
  }

  std::uint32_t peek_bits(std::uint8_t bits) {
    if (bits == 0) {
      return 0;
    }
    ensure_bits(bits);
    return buffer >> (32 - bits);
  }

  void remove_bits(std::uint8_t bits) {
    buffer <<= bits;
    bitsleft = static_cast<std::uint8_t>(bitsleft - bits);
  }

  std::uint32_t read_bits(std::uint8_t bits) {
    std::uint32_t ret = 0;
    if (bits > 0) {
      ensure_bits(bits);
      ret = peek_bits(bits);
      remove_bits(bits);
    }
    return ret;
  }

  std::uint32_t get_buffer() const { return buffer; }
  std::uint8_t get_bits_left() const { return bitsleft; }
};

struct LzxState {
  std::uint32_t R0 = 1;
  std::uint32_t R1 = 1;
  std::uint32_t R2 = 1;
  std::uint16_t main_elements = 0;
  int header_read = 0;
  std::uint32_t block_type = BLOCKTYPE_INVALID;
  std::uint32_t block_length = 0;
  std::uint32_t block_remaining = 0;
  std::uint32_t frames_read = 0;
  std::int32_t intel_filesize = 0;
  std::int32_t intel_curpos = 0;
  std::int32_t intel_started = 0;
  std::vector<std::uint16_t> PRETREE_table;
  std::vector<std::uint8_t> PRETREE_len;
  std::vector<std::uint16_t> MAINTREE_table;
  std::vector<std::uint8_t> MAINTREE_len;
  std::vector<std::uint16_t> LENGTH_table;
  std::vector<std::uint8_t> LENGTH_len;
  std::vector<std::uint16_t> ALIGNED_table;
  std::vector<std::uint8_t> ALIGNED_len;
  std::uint32_t actual_size = 0;
  std::vector<std::uint8_t> window;
  std::uint32_t window_size = 0;
  std::uint32_t window_posn = 0;
};
std::uint32_t position_base[51];
std::uint8_t extra_bits[52];
bool tables_ready = false;
void init_tables() {
  if (tables_ready) {
    return;
  }
  for (int i = 0, j = 0; i <= 50; i += 2) {
    extra_bits[i] = extra_bits[i + 1] = static_cast<std::uint8_t>(j);
    if ((i != 0) && (j < 17)) {
      j++;
    }
  }
  for (int i = 0, j = 0; i <= 50; ++i) {
    position_base[i] = static_cast<std::uint32_t>(j);
    j += 1 << extra_bits[i];
  }
  tables_ready = true;
}

int make_decode_table(std::uint32_t nsyms, std::uint32_t nbits,
                      std::uint8_t *length, std::uint16_t *table) {
  std::uint16_t sym;
  std::uint32_t leaf;
  std::uint8_t bit_num = 1;
  std::uint32_t fill;
  std::uint32_t pos = 0;
  std::uint32_t table_mask = 1U << nbits;
  std::uint32_t bit_mask = table_mask >> 1;
  std::uint32_t next_symbol = bit_mask;
  while (bit_num <= nbits) {
    for (sym = 0; sym < nsyms; ++sym) {
      if (length[sym] == bit_num) {
        leaf = pos;
        if ((pos += bit_mask) > table_mask) {
          return 1;
        }
        fill = bit_mask;
        while (fill-- > 0) {
          table[leaf++] = sym;
        }
      }
    }
    bit_mask >>= 1;
    ++bit_num;
  }

  if (pos != table_mask) {
    for (sym = static_cast<std::uint16_t>(pos); sym < table_mask; ++sym) {
      table[sym] = 0;
    }

    pos <<= 16;
    table_mask <<= 16;
    bit_mask = 1 << 15;
    while (bit_num <= 16) {
      for (sym = 0; sym < nsyms; ++sym) {
        if (length[sym] != bit_num) {
          continue;
        }
        leaf = pos >> 16;
        for (fill = 0; fill < bit_num - nbits; ++fill) {
          if (table[leaf] == 0) {
            table[static_cast<std::size_t>(next_symbol << 1)] = 0;
            table[static_cast<std::size_t>((next_symbol << 1) + 1)] = 0;
            table[leaf] = static_cast<std::uint16_t>(next_symbol++);
          }
          leaf = static_cast<std::uint32_t>(table[leaf] << 1);
          if (((pos >> static_cast<int>(15 - fill)) & 1U) == 1U) {
            leaf++;
          }
        }
        table[leaf] = sym;
        if ((pos += bit_mask) > table_mask) {
          return 1;
        }
      }
      bit_mask >>= 1;
      ++bit_num;
    }
  }

  if (pos == table_mask) {
    return 0;
  }

  for (sym = 0; sym < nsyms; ++sym) {
    if (length[sym] != 0) {
      return 1;
    }
  }
  return 0;
}

void read_lengths(std::uint8_t *lens, std::uint32_t first, std::uint32_t last,
                  BitBuffer &bitbuf, LzxState &state) {
  std::uint32_t x;
  std::uint32_t y;
  int z;
  x = bitbuf.read_bits(4);
  if (x == 0) {
    for (y = 0; y < 20; ++y) {
      z = static_cast<int>(bitbuf.read_bits(1));
      state.PRETREE_len[y] = static_cast<std::uint8_t>(z);
    }
    make_decode_table(LZX_PRETREE_MAXSYMBOLS, LZX_PRETREE_TABLEBITS,
                      state.PRETREE_len.data(), state.PRETREE_table.data());
  } else {
    for (y = 0; y < x; ++y) {
      z = static_cast<int>(bitbuf.read_bits(4));
      state.PRETREE_len[y] = static_cast<std::uint8_t>(z);
    }
    for (y = x; y < 20; ++y) {
      state.PRETREE_len[y] = 0;
    }
    make_decode_table(LZX_PRETREE_MAXSYMBOLS, LZX_PRETREE_TABLEBITS,
                      state.PRETREE_len.data(), state.PRETREE_table.data());
  }

  x = first;
  while (x < last) {
    z = static_cast<int>(bitbuf.peek_bits(LZX_PRETREE_TABLEBITS));
    z = state.PRETREE_table[z];
    if (z >= 17) {
      std::uint32_t bitno = 1;
      do {
        bitno = bitno + 1;
        if (bitno > 17) {
          bitno = 17;
        }
        std::uint32_t j = bitbuf.peek_bits(static_cast<std::uint8_t>(bitno));
        j = static_cast<std::uint32_t>(state.PRETREE_table[j]);
        z = static_cast<int>(j);
      } while (z >= 17);
    }
    bitbuf.remove_bits(state.PRETREE_len[z]);
    if (z <= 16) {
      lens[x] = static_cast<std::uint8_t>((lens[x] - z + 17) % 17);
      ++x;
    } else if (z == 17) {
      y = bitbuf.read_bits(4) + 4;
      while (y-- != 0) {
        lens[x++] = 0;
      }
    } else if (z == 18) {
      y = bitbuf.read_bits(5) + 20;
      while (y-- != 0) {
        lens[x++] = 0;
      }
    } else {
      y = bitbuf.read_bits(1) + 4;
      z = static_cast<int>(bitbuf.peek_bits(LZX_PRETREE_TABLEBITS));
      z = state.PRETREE_table[z];
      if (z >= 17) {
        std::uint32_t bitno = 1;
        do {
          bitno = bitno + 1;
          if (bitno > 17) {
            bitno = 17;
          }
          std::uint32_t j = bitbuf.peek_bits(static_cast<std::uint8_t>(bitno));
          j = static_cast<std::uint32_t>(state.PRETREE_table[j]);
          z = static_cast<int>(j);
        } while (z >= 17);
      }
      bitbuf.remove_bits(state.PRETREE_len[z]);
      z = static_cast<int>((lens[x] - z + 17) % 17);
      while (y-- != 0) {
        lens[x++] = static_cast<std::uint8_t>(z);
      }
    }
  }
}

std::uint32_t read_huff_sym(std::uint16_t *table, std::uint8_t *length,
                            std::uint32_t nsyms, std::uint32_t nbits,
                            BitBuffer &bitbuf) {
  std::uint32_t i;
  std::uint32_t j;
  bitbuf.ensure_bits(16);
  if ((i = table[bitbuf.peek_bits(static_cast<std::uint8_t>(nbits))]) >= nsyms) {
    j = 1U << (32 - nbits);
    do {
      j >>= 1;
      i <<= 1;
      i |= (bitbuf.get_buffer() & j) != 0 ? 1U : 0U;
      if (j == 0) {
        return 0;
      }
    } while ((i = table[i]) >= nsyms);
  }
  j = length[i];
  bitbuf.remove_bits(static_cast<std::uint8_t>(j));
  return i;
}
bool lzx_decompress(LzxState &state, const std::uint8_t *in_data,
                    std::size_t in_len, std::vector<std::uint8_t> &out_data,
                    std::size_t out_len) {
  init_tables();
  BitBuffer bitbuf;
  bitbuf.data = in_data;
  bitbuf.size = in_len;
  bitbuf.pos = 0;
  std::uint8_t *window = state.window.data();
  std::uint32_t window_posn = state.window_posn;
  std::uint32_t window_size = state.window_size;
  std::uint32_t R0 = state.R0;
  std::uint32_t R1 = state.R1;
  std::uint32_t R2 = state.R2;
  std::size_t out_pos = 0;
  std::size_t togo = out_len;
  bitbuf.init();
  if (state.header_read == 0) {
    std::uint32_t intel = bitbuf.read_bits(1);
    if (intel != 0) {
      std::uint32_t i = bitbuf.read_bits(16);
      std::uint32_t j = bitbuf.read_bits(16);
      state.intel_filesize = static_cast<std::int32_t>((i << 16) | j);
    }
    state.header_read = 1;
  }

  while (togo > 0) {
    if (state.block_remaining == 0) {
      if (state.block_type == BLOCKTYPE_UNCOMPRESSED) {
        if ((state.block_length & 1) == 1) {
          if (bitbuf.pos < bitbuf.size) {
            bitbuf.pos++;
          }
        }
        bitbuf.init();
      }

      state.block_type = bitbuf.read_bits(3);
      std::uint32_t i = bitbuf.read_bits(16);
      std::uint32_t j = bitbuf.read_bits(8);
      state.block_remaining = state.block_length = (i << 8) | j;
      switch (state.block_type) {
      case BLOCKTYPE_ALIGNED:
        for (std::uint32_t k = 0; k < 8; ++k) {
          state.ALIGNED_len[k] = static_cast<std::uint8_t>(bitbuf.read_bits(3));
        }
        make_decode_table(LZX_ALIGNED_MAXSYMBOLS, LZX_ALIGNED_TABLEBITS,
                          state.ALIGNED_len.data(), state.ALIGNED_table.data());
        [[fallthrough]];
      case BLOCKTYPE_VERBATIM:
        read_lengths(state.MAINTREE_len.data(), 0, 256, bitbuf, state);
        read_lengths(state.MAINTREE_len.data(), 256, state.main_elements, bitbuf, state);
        make_decode_table(LZX_MAINTREE_MAXSYMBOLS, LZX_MAINTREE_TABLEBITS,
                          state.MAINTREE_len.data(), state.MAINTREE_table.data());
        if (state.MAINTREE_len[0xE8] != 0) {
          state.intel_started = 1;
        }
        read_lengths(state.LENGTH_len.data(), 0, LZX_NUM_SECONDARY_LENGTHS, bitbuf, state);
        make_decode_table(LZX_LENGTH_MAXSYMBOLS, LZX_LENGTH_TABLEBITS,
                          state.LENGTH_len.data(), state.LENGTH_table.data());
        break;
      case BLOCKTYPE_UNCOMPRESSED:
        state.intel_started = 1;
        bitbuf.ensure_bits(16);
        if (bitbuf.get_bits_left() > 16) {
          if (bitbuf.pos >= 2) {
            bitbuf.pos -= 2;
          }
        }
        if (bitbuf.pos + 12 > bitbuf.size) {
          return false;
        }
        {
          auto read_u32_le = [&](std::size_t p) -> std::uint32_t {
            return static_cast<std::uint32_t>(in_data[p]) |
                   (static_cast<std::uint32_t>(in_data[p + 1]) << 8) |
                   (static_cast<std::uint32_t>(in_data[p + 2]) << 16) |
                   (static_cast<std::uint32_t>(in_data[p + 3]) << 24);
          };
          R0 = read_u32_le(bitbuf.pos); bitbuf.pos += 4;
          R1 = read_u32_le(bitbuf.pos); bitbuf.pos += 4;
          R2 = read_u32_le(bitbuf.pos); bitbuf.pos += 4;
        }
        break;
      default:
        return false;
      }
    }

    if (bitbuf.pos > in_len + 2) {
      return false;
    }

    while (state.block_remaining > 0 && togo > 0) {
      std::size_t this_run = state.block_remaining;
      if (this_run > togo) {
        this_run = togo;
      }
      togo -= this_run;
      state.block_remaining -= static_cast<std::uint32_t>(this_run);
      window_posn &= window_size - 1;
      if ((window_posn + this_run) > window_size) {
        return false;
      }

      if (state.block_type == BLOCKTYPE_VERBATIM) {
        while (this_run > 0) {
          int main_element = static_cast<int>(read_huff_sym(
              state.MAINTREE_table.data(), state.MAINTREE_len.data(),
              LZX_MAINTREE_MAXSYMBOLS, LZX_MAINTREE_TABLEBITS, bitbuf));
          if (main_element < LZX_NUM_CHARS) {
            window[window_posn++] = static_cast<std::uint8_t>(main_element);
            out_data[out_pos++] = static_cast<std::uint8_t>(main_element);
            this_run--;
          } else {
            main_element -= LZX_NUM_CHARS;
            int match_length = main_element & LZX_NUM_PRIMARY_LENGTHS;
            if (match_length == LZX_NUM_PRIMARY_LENGTHS) {
              int length_footer = static_cast<int>(read_huff_sym(
                  state.LENGTH_table.data(), state.LENGTH_len.data(),
                  LZX_LENGTH_MAXSYMBOLS, LZX_LENGTH_TABLEBITS, bitbuf));
              match_length += length_footer;
            }
            match_length += LZX_MIN_MATCH;
            int match_offset = main_element >> 3;
            switch (match_offset) {
            case 0:
              match_offset = static_cast<int>(R0);
              break;
            case 1:
              match_offset = static_cast<int>(R1);
              R1 = R0;
              R0 = static_cast<std::uint32_t>(match_offset);
              break;
            case 2:
              match_offset = static_cast<int>(R2);
              R2 = R0;
              R0 = static_cast<std::uint32_t>(match_offset);
              break;
            case 3:
              match_offset = 1;
              R2 = R0;
              R0 = static_cast<std::uint32_t>(match_offset);
              break;
            default:
              match_offset -= 3;
              int extra = extra_bits[match_offset];
              std::uint32_t verbatim_bits = bitbuf.read_bits(static_cast<std::uint8_t>(extra));
              match_offset = static_cast<int>(position_base[match_offset] - 2 + verbatim_bits);
              R2 = R1;
              R1 = R0;
              R0 = static_cast<std::uint32_t>(match_offset);
              break;
            }

            if (static_cast<std::size_t>(match_length) > this_run) {
              return false;
            }

            std::uint32_t rundest = window_posn;
            std::int32_t runsrc = static_cast<std::int32_t>(rundest) - match_offset;
            if (runsrc < 0) {
              runsrc += static_cast<std::int32_t>(window_size);
            }
            window_posn += static_cast<std::uint32_t>(match_length);
            this_run -= static_cast<std::size_t>(match_length);

            while (match_length-- > 0) {
              std::uint8_t value = window[runsrc];
              window[rundest++] = value;
              out_data[out_pos++] = value;
              runsrc = (runsrc + 1) & static_cast<std::int32_t>(window_size - 1);
            }
          }
        }
      } else if (state.block_type == BLOCKTYPE_ALIGNED) {
        while (this_run > 0) {
          int main_element = static_cast<int>(read_huff_sym(
              state.MAINTREE_table.data(), state.MAINTREE_len.data(),
              LZX_MAINTREE_MAXSYMBOLS, LZX_MAINTREE_TABLEBITS, bitbuf));
          if (main_element < LZX_NUM_CHARS) {
            window[window_posn++] = static_cast<std::uint8_t>(main_element);
            out_data[out_pos++] = static_cast<std::uint8_t>(main_element);
            this_run--;
          } else {
            main_element -= LZX_NUM_CHARS;
            int match_length = main_element & LZX_NUM_PRIMARY_LENGTHS;
            if (match_length == LZX_NUM_PRIMARY_LENGTHS) {
              int length_footer = static_cast<int>(read_huff_sym(
                  state.LENGTH_table.data(), state.LENGTH_len.data(),
                  LZX_LENGTH_MAXSYMBOLS, LZX_LENGTH_TABLEBITS, bitbuf));
              match_length += length_footer;
            }
            match_length += LZX_MIN_MATCH;

            int match_offset = main_element >> 3;
            switch (match_offset) {
            case 0:
              match_offset = static_cast<int>(R0);
              break;
            case 1:
              match_offset = static_cast<int>(R1);
              R1 = R0;
              R0 = static_cast<std::uint32_t>(match_offset);
              break;
            case 2:
              match_offset = static_cast<int>(R2);
              R2 = R0;
              R0 = static_cast<std::uint32_t>(match_offset);
              break;
            default:
              int extra = extra_bits[match_offset];
              match_offset = static_cast<int>(position_base[match_offset] - 2);
              if (extra > 3) {
                extra -= 3;
                std::uint32_t verbatim_bits = bitbuf.read_bits(static_cast<std::uint8_t>(extra));
                match_offset += static_cast<int>(verbatim_bits << 3);
                int aligned_bits = static_cast<int>(read_huff_sym(
                    state.ALIGNED_table.data(), state.ALIGNED_len.data(),
                    LZX_ALIGNED_MAXSYMBOLS, LZX_ALIGNED_TABLEBITS, bitbuf));
                match_offset += aligned_bits;
              } else if (extra == 3) {
                int aligned_bits = static_cast<int>(read_huff_sym(
                    state.ALIGNED_table.data(), state.ALIGNED_len.data(),
                    LZX_ALIGNED_MAXSYMBOLS, LZX_ALIGNED_TABLEBITS, bitbuf));
                match_offset += aligned_bits;
              } else if (extra > 0) {
                std::uint32_t verbatim_bits = bitbuf.read_bits(static_cast<std::uint8_t>(extra));
                match_offset += static_cast<int>(verbatim_bits);
              } else {
                match_offset = 1;
              }
              R2 = R1;
              R1 = R0;
              R0 = static_cast<std::uint32_t>(match_offset);
              break;
            }

            if (static_cast<std::size_t>(match_length) > this_run) {
              return false;
            }
            std::uint32_t rundest = window_posn;
            std::int32_t runsrc = static_cast<std::int32_t>(rundest) - match_offset;
            if (runsrc < 0) {
              runsrc += static_cast<std::int32_t>(window_size);
            }
            window_posn += static_cast<std::uint32_t>(match_length);
            this_run -= static_cast<std::size_t>(match_length);
            while (match_length-- > 0) {
              std::uint8_t value = window[runsrc];
              window[rundest++] = value;
              out_data[out_pos++] = value;
              runsrc = (runsrc + 1) & static_cast<std::int32_t>(window_size - 1);
            }
          }
        }
      } else if (state.block_type == BLOCKTYPE_UNCOMPRESSED) {
        if (bitbuf.pos + this_run > in_len) {
          return false;
        }
        std::memcpy(&window[window_posn], in_data + bitbuf.pos, this_run);
        std::memcpy(out_data.data() + out_pos, in_data + bitbuf.pos, this_run);
        bitbuf.pos += this_run;
        window_posn += static_cast<std::uint32_t>(this_run);
        out_pos += this_run;
        this_run = 0;
      } else {
        return false;
      }
    }
  }

  if (togo != 0) {
    return false;
  }
  state.window_posn = window_posn;
  state.R0 = R0;
  state.R1 = R1;
  state.R2 = R2;
  if ((state.frames_read++ < 32768) && bitbuf.pos < in_len) {
  }
  return true;
}
} // namespace

static bool lzx_decompress_raw(const std::vector<std::uint8_t> &input,
                               std::size_t decompressed_size,
                               std::vector<std::uint8_t> &output) {
  init_tables();
  LzxState state;
  state.window_size = 1U << 17;
  state.actual_size = state.window_size;
  state.window.assign(state.window_size, 0xDC);
  state.window_posn = 0;
  state.R0 = state.R1 = state.R2 = 1;
  state.main_elements = static_cast<std::uint16_t>(LZX_NUM_CHARS + (50 << 3));
  state.header_read = 0;
  state.frames_read = 0;
  state.block_remaining = 0;
  state.block_type = BLOCKTYPE_INVALID;
  state.intel_curpos = 0;
  state.intel_started = 0;
  state.PRETREE_table.assign((1U << LZX_PRETREE_TABLEBITS) + (LZX_PRETREE_MAXSYMBOLS << 1), 0);
  state.PRETREE_len.assign(LZX_PRETREE_MAXSYMBOLS + LZX_LENTABLE_SAFETY, 0);
  state.MAINTREE_table.assign((1U << LZX_MAINTREE_TABLEBITS) + (LZX_MAINTREE_MAXSYMBOLS << 1), 0);
  state.MAINTREE_len.assign(LZX_MAINTREE_MAXSYMBOLS + LZX_LENTABLE_SAFETY, 0);
  state.LENGTH_table.assign((1U << LZX_LENGTH_TABLEBITS) + (LZX_LENGTH_MAXSYMBOLS << 1), 0);
  state.LENGTH_len.assign(LZX_LENGTH_MAXSYMBOLS + LZX_LENTABLE_SAFETY, 0);
  state.ALIGNED_table.assign((1U << LZX_ALIGNED_TABLEBITS) + (LZX_ALIGNED_MAXSYMBOLS << 1), 0);
  state.ALIGNED_len.assign(LZX_ALIGNED_MAXSYMBOLS + LZX_LENTABLE_SAFETY, 0);
  output.assign(decompressed_size, 0);
  return lzx_decompress(state, input.data(), input.size(), output, decompressed_size);
}

bool xmem_decompress(const std::vector<std::uint8_t> &input,
                     std::size_t decompressed_size,
                     std::vector<std::uint8_t> &output) {
  if (input.empty()) {
    output.clear();
    return decompressed_size == 0;
  }
  init_tables();
  LzxState state;
  state.window_size = 1U << 17;
  state.actual_size = state.window_size;
  state.window.assign(state.window_size, 0xDC);
  state.window_posn = 0;
  state.R0 = state.R1 = state.R2 = 1;
  state.main_elements = static_cast<std::uint16_t>(LZX_NUM_CHARS + (50 << 3));
  state.header_read = 0;
  state.frames_read = 0;
  state.block_remaining = 0;
  state.block_type = BLOCKTYPE_INVALID;
  state.intel_curpos = 0;
  state.intel_started = 0;
  state.PRETREE_table.assign((1U << LZX_PRETREE_TABLEBITS) + (LZX_PRETREE_MAXSYMBOLS << 1), 0);
  state.PRETREE_len.assign(LZX_PRETREE_MAXSYMBOLS + LZX_LENTABLE_SAFETY, 0);
  state.MAINTREE_table.assign((1U << LZX_MAINTREE_TABLEBITS) + (LZX_MAINTREE_MAXSYMBOLS << 1), 0);
  state.MAINTREE_len.assign(LZX_MAINTREE_MAXSYMBOLS + LZX_LENTABLE_SAFETY, 0);
  state.LENGTH_table.assign((1U << LZX_LENGTH_TABLEBITS) + (LZX_LENGTH_MAXSYMBOLS << 1), 0);
  state.LENGTH_len.assign(LZX_LENGTH_MAXSYMBOLS + LZX_LENTABLE_SAFETY, 0);
  state.ALIGNED_table.assign((1U << LZX_ALIGNED_TABLEBITS) + (LZX_ALIGNED_MAXSYMBOLS << 1), 0);
  state.ALIGNED_len.assign(LZX_ALIGNED_MAXSYMBOLS + LZX_LENTABLE_SAFETY, 0);
  output.assign(decompressed_size, 0);
  std::size_t out_pos = 0;
  std::size_t in_pos = 0;
  while (in_pos < input.size() && out_pos < decompressed_size) {
    if (in_pos + 2 > input.size()) {
      break;
    }
    std::uint8_t hi = input[in_pos++];
    std::uint8_t lo = input[in_pos++];
    std::size_t block_size = (static_cast<std::size_t>(hi) << 8) | lo;
    std::size_t frame_size = 0x8000;
    if (hi == 0xFF) {
      if (in_pos + 3 > input.size()) {
        return false;
      }
      hi = lo;
      lo = input[in_pos++];
      frame_size = (static_cast<std::size_t>(hi) << 8) | lo;
      hi = input[in_pos++];
      lo = input[in_pos++];
      block_size = (static_cast<std::size_t>(hi) << 8) | lo;
    }

    if (block_size == 0 || frame_size == 0) {
      break;
    }
    if (in_pos + block_size > input.size()) {
      break;
    }
    if (out_pos + frame_size > decompressed_size) {
      frame_size = decompressed_size - out_pos;
    }

    std::vector<std::uint8_t> frame_out(frame_size);
    if (!lzx_decompress(state, input.data() + in_pos, block_size, frame_out, frame_size)) {
      break;
    }
    std::memcpy(output.data() + out_pos, frame_out.data(), frame_size);
    out_pos += frame_size;
    in_pos += block_size;
  }

  if (out_pos == decompressed_size) {
    return true;
  }
  std::vector<std::uint8_t> raw;
  if (lzx_decompress_raw(input, decompressed_size, raw)) {
    output = std::move(raw);
    return true;
  }
  output.clear();
  return false;
}
} // namespace emerald::formats
