// OpenStallone — ROM image handling.
//
// The user provides their own Cliffhanger (Genesis) ROM file;
// OpenStallone never ships game data. This loader reads the
// file, sanity-checks it against the Genesis header, and
// fingerprints it (CRC32) so the rest of the code can tell the
// known US retail dump apart from other revisions — data
// addresses in rom_tables.h are facts about that dump.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace openstallone {

// CRC32 (IEEE) of the known US retail dump,
// "Cliffhanger (USA).md", 1 MiB.
inline constexpr uint32_t kKnownRetailCrc32 = 0x9cbf44d3;
inline constexpr size_t kKnownRetailSize = 1048576;

class RomImage {
 public:
  // Loads the whole file. Returns false (and sets Error()) when
  // the file is unreadable or fails the Genesis header checks
  // ("SEGA" at 0x100, plausible size).
  bool Load(const std::string& path);
  const std::string& Error() const { return error_; }

  const std::vector<uint8_t>& Data() const { return data_; }
  // The domestic title from the ROM header (0x120..0x14F).
  std::string HeaderTitle() const;
  uint32_t Crc32() const { return crc32_; }
  // True when the image is the verified US retail dump the
  // address tables were built from.
  bool IsKnownRetail() const {
    return data_.size() == kKnownRetailSize && crc32_ == kKnownRetailCrc32;
  }

  // Bounds-checked big-endian reads (ROM data is big-endian).
  uint16_t Read16(size_t offset) const;
  uint32_t Read32(size_t offset) const;

 private:
  std::vector<uint8_t> data_;
  uint32_t crc32_ = 0;
  std::string error_;
};

uint32_t ComputeCrc32(const uint8_t* data, size_t size);

}  // namespace openstallone
