#pragma once

#include <cstdint>
#include <spdlog/spdlog.h>
#include <stdexcept>
#include <boost/filesystem.hpp>

struct BitReader {
  const uint8_t *data;
  uint64_t size;
  uint64_t bit_pos = 0;

  BitReader(const uint8_t *d, uint64_t s) : data(d), size(s) {}

  uint64_t ReadBits(uint64_t n) {
    uint64_t byteOffset = bit_pos / 8;
    uint64_t bitInByte = bit_pos % 8;

    uint64_t totalBits = bitInByte + n;
    uint64_t byteCount = (totalBits + 7) / 8;

    if (byteOffset + byteCount > size) {
      throw std::out_of_range("ReadBits: bit range exceeds data size");
    }

    uint64_t value = 0;
    for (uint64_t i = 0; i < byteCount; ++i) {
      value <<= 8;
      value |= static_cast<uint8_t>(data[byteOffset + i]);
    }

    uint64_t unusedBits = (byteCount * 8) - totalBits;
    value >>= unusedBits;

    uint64_t mask = (n == 64) ? 0xFFFFFFFFFFFFFFFFull : ((1ull << n) - 1);
    bit_pos += n;

    return value & mask;
  }

  uint32_t ReadExpGolomb() {
    uint64_t bitsForRead = 0;
    while (ReadBits(1) == 0 && bit_pos < size * 8)
      bitsForRead++;
    uint32_t result = (1 << bitsForRead) - 1 + ReadBits(bitsForRead);
    return result;
  }

  int32_t ReadSignedExpGolomb() {
    uint32_t codeNum = ReadExpGolomb();
    if (codeNum % 2 == 0)
      return -(int32_t)(codeNum / 2);
    else
      return (int32_t)((codeNum + 1) / 2);
  }
};
