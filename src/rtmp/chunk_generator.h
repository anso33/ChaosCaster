#pragma once

#include <cstdint>
#include <spdlog/spdlog.h>
#include <unordered_map>
#include <vector>

enum class RtmpMessageType : uint8_t {
  SetChunkSize = 1,              // 0x01: Set Chunk Size
  AbortMessage = 2,              // 0x02: Abort Message
  Acknowledgement = 3,           // 0x03: Acknowledgement
  UserControlMessage = 4,        // 0x04: User Control Message
  WindowAcknowledgementSize = 5, // 0x05: Window Acknowledgement Size
  SetPeerBandwidth = 6,          // 0x06: Set Peer Bandwidth

  AudioMessage = 8, // 0x08: Audio Message
  VideoMessage = 9, // 0x09: Video Message

  DataMessageAmf3 = 15,         // 0x0F: Data Message (AMF3)
  SharedObjectMessageAmf3 = 16, // 0x10: Shared Object Message (AMF3)
  CommandMessageAmf3 = 17,      // 0x11: Command Message (AMF3)

  DataMessageAmf0 = 18,         // 0x12: Data Message (AMF0) - e.g., onMetaData
  SharedObjectMessageAmf0 = 19, // 0x13: Shared Object Message (AMF0)
  CommandMessageAmf0 = 20,      // 0x14: Command Message (AMF0) - e.g., connect, createStream

  AggregateMessage = 22 // 0x16: Aggregate Message (FLV only)

};

constexpr uint8_t ToByte(RtmpMessageType type) { return static_cast<uint8_t>(type); }

inline uint8_t GetChunkStreamId(uint8_t typeId) {
  static const std::unordered_map<uint8_t, uint8_t> kTypeIdToChunkStreamId = {
      {ToByte(RtmpMessageType::SetChunkSize), 2},
      {ToByte(RtmpMessageType::AbortMessage), 2},
      {ToByte(RtmpMessageType::Acknowledgement), 2},
      {ToByte(RtmpMessageType::UserControlMessage), 2},
      {ToByte(RtmpMessageType::WindowAcknowledgementSize), 2},
      {ToByte(RtmpMessageType::SetPeerBandwidth), 2},

      {ToByte(RtmpMessageType::AudioMessage), 6},
      {ToByte(RtmpMessageType::VideoMessage), 7},

      {ToByte(RtmpMessageType::DataMessageAmf3), 5},
      {ToByte(RtmpMessageType::DataMessageAmf0), 5},

      {ToByte(RtmpMessageType::CommandMessageAmf3), 3},
      {ToByte(RtmpMessageType::CommandMessageAmf0), 3},

      {ToByte(RtmpMessageType::SharedObjectMessageAmf3), 4},
      {ToByte(RtmpMessageType::SharedObjectMessageAmf0), 4},

      {ToByte(RtmpMessageType::AggregateMessage), 8},
  };

  auto it = kTypeIdToChunkStreamId.find(typeId);
  return (it != kTypeIdToChunkStreamId.end()) ? it->second : 0;
}

struct RtmpChunk {
  uint8_t fmt;
  uint8_t chunkStreamId;
  uint32_t timestamp;
  uint32_t messageLength;
  uint8_t messageTypeId;
  uint32_t messageStreamId;
  std::vector<uint8_t> payload;
};

typedef std::vector<uint8_t> RtmpChunkBytes;

class RtmpChunkGenerator {
public:
  RtmpChunkGenerator() = default;

  static std::vector<RtmpChunkBytes> MakeChunk(const std::vector<uint8_t> &flvTag, uint32_t timestamp, uint8_t typeId,
                                               uint32_t streamId);

private:
  static constexpr std::size_t chunkSize = 128;
  static constexpr uint32_t defaultMessageStreamId = 1;
};
