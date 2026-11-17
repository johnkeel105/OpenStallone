#include "game/rom_image.h"

#include <cstdio>
#include <cstring>

namespace openstallone {

uint32_t ComputeCrc32(const uint8_t* data, size_t size) {
  static uint32_t table[256];
  static bool built = false;
  if (!built) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k)
        c = (c & 1) ? (0xedb88320u ^ (c >> 1)) : (c >> 1);
      table[i] = c;
    }
    built = true;
  }
  uint32_t crc = 0xffffffffu;
  for (size_t i = 0; i < size; ++i)
    crc = table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
  return crc ^ 0xffffffffu;
}

bool RomImage::Load(const std::string& path) {
  data_.clear();
  error_.clear();
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    error_ = "cannot open ROM file: " + path;
    return false;
  }
  std::fseek(f, 0, SEEK_END);
  const long size = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (size < 0x200 || size > 16 * 1024 * 1024) {
    error_ = "implausible ROM size";
    std::fclose(f);
    return false;
  }
  data_.resize(static_cast<size_t>(size));
  const size_t got = std::fread(data_.data(), 1, data_.size(), f);
  std::fclose(f);
  if (got != data_.size()) {
    error_ = "short read on ROM file";
    return false;
  }
  if (std::memcmp(data_.data() + 0x100, "SEGA", 4) != 0) {
    error_ = "no SEGA header at 0x100 - not a Genesis ROM image";
    return false;
  }
  crc32_ = ComputeCrc32(data_.data(), data_.size());
  return true;
}

std::string RomImage::HeaderTitle() const {
  if (data_.size() < 0x150) return {};
  std::string title;
  for (size_t i = 0x120; i < 0x150 && data_[i] != 0; ++i)
    title += static_cast<char>(data_[i]);
  while (!title.empty() && title.back() == ' ') title.pop_back();
  return title;
}

uint16_t RomImage::Read16(size_t offset) const {
  if (offset + 2 > data_.size()) return 0;
  return static_cast<uint16_t>((data_[offset] << 8) | data_[offset + 1]);
}

uint32_t RomImage::Read32(size_t offset) const {
  return (static_cast<uint32_t>(Read16(offset)) << 16) | Read16(offset + 2);
}

}  // namespace openstallone
