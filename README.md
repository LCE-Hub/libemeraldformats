# libemeraldformats

C++ library for reading and writing 4J Studios Legacy Console Edition proprietary files.

The library depends on zlib and the C++ standard library, and can be used either as a subdir in another CMake project or installed as an `EmeraldFormats` package.

Supported formats:

- PCK (`.pck`)
- COL (`.col`)
- ARC (`.arc`)
- LOC (`.loc`)
- GRF (`.grf`)

## Requirements

- CMake 3.16 or newer
- A C++20 compiler
- zlib

## Build

From this directory:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

From Emerald Launcher repository root:

```bash
cmake -S src/Formats -B build-formats -DCMAKE_BUILD_TYPE=Release
cmake --build build-formats
```

## Install

```bash
cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/some/prefix

cmake --build build
cmake --install build
```

## Use As A Subdirectory

```cmake
add_subdirectory(path/to/Formats)
target_link_libraries(my_app PRIVATE EmeraldFormats::emerald_formats)
```

## Use As An Installed Package

```cmake
find_package(EmeraldFormats REQUIRED)
target_link_libraries(my_app PRIVATE EmeraldFormats::emerald_formats)
```

## PCK Example

```cpp
#include <Formats/Pck.hpp>
#include <fstream>
#include <iterator>
int main() {
  std::ifstream input("Skins1.pck", std::ios::binary);
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  const std::optional<emerald::formats::PckFile> pck =
      emerald::formats::parse_pck(bytes);
  if (!pck.has_value()) {
    return 1;
  }

  for (const emerald::formats::PckAsset &asset : pck->files) {
    //neo: this give you asset.path, asset.type, asset.properties and asset.data, do your work here :3
  }

  const std::vector<std::uint8_t> output = emerald::formats::serialize_pck(*pck);
  std::ofstream("Skins1-out.pck", std::ios::binary).write(reinterpret_cast<const char *>(output.data()), static_cast<std::streamsize>(output.size()));
  return 0;
}
```

## COL Example

```cpp
#include <Formats/Col.hpp>
#include <fstream>
#include <iterator>
int main() {
  std::ifstream input("colours.col", std::ios::binary);
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  const std::optional<emerald::formats::ColFile> col = emerald::formats::parse_col(bytes);
  if (!col.has_value()) {
    return 1;
  }

  for (const emerald::formats::ColorEntry &color : col->colors) {
    //neo: gives color.name and color.color
  }

  for (const emerald::formats::WorldColorEntry &color : col->world_colors) {
    //neo: gives color.name, color.water_color, color.underwater_color and color.fog_color
  }

  const std::vector<std::uint8_t> output = emerald::formats::serialize_col(*col);
  return output.empty() ? 1 : 0;
}
```

## ARC Example

```cpp
#include <Formats/Arc.hpp>
#include <fstream>
#include <iterator>
int main() {
  std::ifstream input("MediaWindows64.arc", std::ios::binary);
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  const std::optional<emerald::formats::ArcFile> arc = emerald::formats::parse_arc(bytes);
  if (!arc.has_value()) {
    return 1;
  }

  for (const emerald::formats::ArcEntry &entry : arc->entries) {
    //neo: this gives you entry.filename, entry.compressed and entry.data
  }

  const std::vector<std::uint8_t> output = emerald::formats::serialize_arc(*arc);
  return output.empty() ? 1 : 0;
}
```

## LOC Example

```cpp
#include <Formats/Loc.hpp>
#include <fstream>
#include <iterator>
int main() {
  std::ifstream input("languages.loc", std::ios::binary);
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  const std::optional<emerald::formats::LocFile> loc = emerald::formats::parse_loc(bytes);
  if (!loc.has_value()) {
    return 1;
  }

  for (const emerald::formats::LocLanguage &language : loc->languages) {
    //neo: this gives you language.id, language.is_static and language.strings
    for (const emerald::formats::LocString &entry : language.strings) {
      //neo: this gives entry.key and entry.value
    }
  }

  const std::vector<std::uint8_t> output = emerald::formats::serialize_loc(*loc);
  return output.empty() ? 1 : 0;
}
```


## GRF Example

```cpp
#include <Formats/Grf.hpp>
#include <fstream>
#include <iterator>
int main() {
  std::ifstream input("game_rules.grf", std::ios::binary);
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  const std::optional<emerald::formats::GrfFile> grf = emerald::formats::parse_grf(bytes);
  if (!grf.has_value()) {
    return 1;
  }

  for (const emerald::formats::GrfFileEntry &entry : grf->files) {
    //neo: this gives you entry.filename and entry.data
  }

  for (const emerald::formats::GrfNode &node : grf->root.children) {
    //neo: this gives you node.name, node.parameters and node.children
    for (const emerald::formats::GrfParameter &param : node.parameters) {
      //neo: this gives param.name and param.value
    }
  }

  const std::vector<std::uint8_t> output = emerald::formats::serialize_grf(*grf);
  return output.empty() ? 1 : 0;
}
```
## License

libemeraldformats is licensed under the [GNU Lesser General Public License v2.1 (LGPL-2.1)](LICENSE).
