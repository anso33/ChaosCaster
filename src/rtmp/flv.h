#pragma once

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "broadcast/broadcast.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

// struct FlvTag {
//   std::vector<uint8_t> flvtag;
//   uint32_t length;
// };

class FLVMux {
public:
  void WriteTimestamp(uint8_t *buf, uint32_t ts);
  void write_u32_be(uint8_t *buf, uint32_t val);
  std::vector<uint8_t> CreateAACflvTag(const AVPacket *pkt, uint32_t timestamp);
  std::vector<uint8_t> CreateH264flvTag(const AVPacket *pkt, uint32_t timestamp, uint32_t cts_offset,
                                           bool is_keyframe);

  std::vector<uint8_t> CreateFlvAudioTag(const AVPacket *pkt, const Broadcast &broadcast);
  std::vector<uint8_t> CreateFlvVideoTag(const AVPacket *pkt, const Broadcast &broadcast);
};
