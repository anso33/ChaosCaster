#include "chunk_generator.h"

std::vector<RtmpChunkBytes> RtmpChunkGenerator::MakeChunk(const std::vector<uint8_t> &flvTag, uint32_t timestamp,
                                                          uint8_t typeId, uint32_t streamId) {
  std::vector<RtmpChunkBytes> chunks;

  uint32_t length = static_cast<uint32_t>(flvTag.size());
  uint8_t chunkStreamId = GetChunkStreamId(typeId);
  if (!chunkStreamId)
    spdlog::error("[RtmpChunkGenerator::MakeChunk] fail to set chunkStreamId.");

  // 기본 Message Header (type 0): 11 bytes
  std::vector<uint8_t> header;
  uint8_t fmt_type = 0 << 6 | chunkStreamId;
  header.push_back(fmt_type);

  // timestamp (3 bytes)
  header.push_back((timestamp >> 16) & 0xFF);
  header.push_back((timestamp >> 8) & 0xFF);
  header.push_back(timestamp & 0xFF);

  // message length (3 bytes)
  header.push_back((length >> 16) & 0xFF);
  header.push_back((length >> 8) & 0xFF);
  header.push_back(length & 0xFF);

  // message type ID
  header.push_back(typeId);

  // message stream ID (little endian 4 bytes)
  header.push_back(streamId & 0xFF);
  header.push_back((streamId >> 8) & 0xFF);
  header.push_back((streamId >> 16) & 0xFF);
  header.push_back((streamId >> 24) & 0xFF);

  // chunking
  size_t offset = 0;
  bool isFirst = true;
  while (offset < length) {
    size_t size = std::min(chunkSize, length - offset);
    std::vector<uint8_t> chunk;

    if (isFirst) {
      chunk.insert(chunk.end(), header.begin(), header.end());
      isFirst = false;
    } else {
      // type 3 (no msg header), reuse stream ID
      chunk.push_back(3 << 6 | chunkStreamId);
    }

    chunk.insert(chunk.end(), flvTag.begin() + offset, flvTag.begin() + offset + size);
    // PrintAsciiPreview(chunk, chunk.size());
    // PrintHexDump(chunk, chunk.size());
    chunks.push_back(std::move(chunk));
    offset += size;
  }

  return chunks;
}
