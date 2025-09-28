#include "flv.h"

// 유틸: 3바이트로 Timestamp 작성
void FLVMux::WriteTimestamp(uint8_t *buf, uint32_t ts) {
  buf[0] = (ts >> 16) & 0xFF;
  buf[1] = (ts >> 8) & 0xFF;
  buf[2] = ts & 0xFF;
}

// 유틸: 4바이트 big-endian
void FLVMux::write_u32_be(uint8_t *buf, uint32_t val) {
  buf[0] = (val >> 24) & 0xFF;
  buf[1] = (val >> 16) & 0xFF;
  buf[2] = (val >> 8) & 0xFF;
  buf[3] = val & 0xFF;
}

// AAC용 FLV Tag 생성
std::vector<uint8_t> FLVMux::CreateAACflvTag(const AVPacket *pkt, uint32_t timestamp) {
  std::vector<uint8_t> tag;

  uint32_t data_size = 2 + pkt->size;
  tag.resize(11 + data_size + 4);

  tag[0] = 0x08; // Audio Tag
  tag[1] = (data_size >> 16) & 0xFF;
  tag[2] = (data_size >> 8) & 0xFF;
  tag[3] = data_size & 0xFF;

  WriteTimestamp(&tag[4], timestamp);
  tag[7] = (timestamp >> 24) & 0xFF;
  tag[8] = tag[9] = tag[10] = 0x00; // streamID = 0

  // Audio Header
  tag[11] = 0xAF; // AAC, 44KHz, 16-bit, mono (가정)
  tag[12] = 0x01; // AAC raw

  std::memcpy(&tag[13], pkt->data, pkt->size);

  uint32_t total_size = 11 + data_size;
  write_u32_be(&tag[11 + data_size], total_size);

  return tag;
}

std::vector<uint8_t> FLVMux::CreateFlvAudioTag(const AVPacket *pkt, const Broadcast &broadcast) {
  std::vector<uint8_t> tag;
  const AVCodecParameters *av_codec_pram = broadcast.GetAudioCodecParameters();

  // --- [1] FLV Tag Header (11 bytes) ---
  tag.push_back(0x08); // TagType: Audio
  // DataSize (3 bytes) - Set later
  tag.push_back(0);
  tag.push_back(0);
  tag.push_back(0);
  // Timestamp (3 bytes) + Extended Timestamp
  AVRational timebase = broadcast.GetAudioTimebase();
  uint32_t ts = pkt->pts * 1000 * timebase.num / timebase.den;
  tag.push_back((ts >> 16) & 0xFF);
  tag.push_back((ts >> 8) & 0xFF);
  tag.push_back(ts & 0xFF);
  tag.push_back((ts >> 24) & 0xFF); // Extended timestamp
  // StreamID (always 0)
  tag.push_back(0x00);
  tag.push_back(0x00);
  tag.push_back(0x00);

  // --- [2] Sound Format Byte (1 byte) ---
  uint8_t sound_format = 0;

  // SoundFormat (4 bits) = 10 (AAC)
  sound_format |= (10 << 4);

  // SoundRate (2 bits) → 44kHz: 3, 22kHz: 2, 11kHz: 1, 5.5kHz: 0
  if (av_codec_pram->sample_rate >= 44000)
    sound_format |= (3 << 2);
  else if (av_codec_pram->sample_rate >= 22000)
    sound_format |= (2 << 2);
  else if (av_codec_pram->sample_rate >= 11000)
    sound_format |= (1 << 2);

  // SoundSize (1 bit): 1 = 16-bit
  sound_format |= (1 << 1);

  // SoundType (1 bit): 0 = mono, 1 = stereo
  sound_format |= (av_codec_pram->ch_layout.nb_channels > 1) ? 1 : 0;

  tag.push_back(sound_format);

  // AACPacketType (1 byte): 1 = raw AAC frame (0은 AudioSpecificConfig)
  tag.push_back(1);

  // --- [3] Payload: AAC Raw Data ---
  tag.insert(tag.end(), pkt->data, pkt->data + pkt->size);

  // --- [4] Patch DataSize (bytes 1~3) ---
  uint32_t data_size = tag.size() - 11;
  tag[1] = (data_size >> 16) & 0xFF;
  tag[2] = (data_size >> 8) & 0xFF;
  tag[3] = data_size & 0xFF;

  // --- [5] PreviousTagSize (4 bytes) ---
  uint32_t total_size = tag.size();
  tag.push_back((total_size >> 24) & 0xFF);
  tag.push_back((total_size >> 16) & 0xFF);
  tag.push_back((total_size >> 8) & 0xFF);
  tag.push_back(total_size & 0xFF);

  return tag;
}

// H.264용 FLV Tag 생성 (NALUs는 length-prefixed AVCC 포맷이어야 함)
std::vector<uint8_t> FLVMux::CreateH264flvTag(const AVPacket *pkt, uint32_t timestamp, uint32_t cts_offset,
                                                 bool is_keyframe) {
  std::vector<uint8_t> tag;

  uint32_t data_size = 5 + pkt->size;
  tag.resize(11 + data_size + 4);

  tag[0] = 0x09; // Video Tag
  tag[1] = (data_size >> 16) & 0xFF;
  tag[2] = (data_size >> 8) & 0xFF;
  tag[3] = data_size & 0xFF;

  WriteTimestamp(&tag[4], timestamp);
  tag[7] = (timestamp >> 24) & 0xFF;
  tag[8] = tag[9] = tag[10] = 0x00;

  tag[11] = is_keyframe ? 0x17 : 0x27; // 1:keyframe, 2:inter + codec 7(H.264)
  tag[12] = 0x01;                      // AVC NALU
  tag[13] = (cts_offset >> 16) & 0xFF;
  tag[14] = (cts_offset >> 8) & 0xFF;
  tag[15] = cts_offset & 0xFF;

  std::memcpy(&tag[16], pkt->data, pkt->size);

  uint32_t total_size = 11 + data_size;
  write_u32_be(&tag[11 + data_size], total_size);

  return tag;
}

// CompositionTime을 계산할 수 없으면 0으로 넣어도 재생은 됨
std::vector<uint8_t> FLVMux::CreateFlvVideoTag(const AVPacket *pkt, const Broadcast &broadcast) {
  std::vector<uint8_t> tag;

  // --- [1] FLV Tag Header (11 bytes) ---
  tag.push_back(0x09); // TagType: Video
  // DataSize (3 bytes) - 나중에 패치
  tag.push_back(0);
  tag.push_back(0);
  tag.push_back(0);
  // Timestamp (3 bytes) + Extended
  AVRational timebase = broadcast.GetVideoTimebase();
  uint32_t ts = pkt->pts * 1000 * timebase.num / timebase.den;
  tag.push_back((ts >> 16) & 0xFF);
  tag.push_back((ts >> 8) & 0xFF);
  tag.push_back(ts & 0xFF);
  tag.push_back((ts >> 24) & 0xFF);
  // StreamID (always 0)
  tag.push_back(0x00);
  tag.push_back(0x00);
  tag.push_back(0x00);

  // --- [2] Video Header (1 byte) ---
  uint8_t video_header = 0;
  video_header |= (7 << 4); // CodecID = 7 (AVC/H.264)
  bool is_keyframe = (pkt->flags & AV_PKT_FLAG_KEY);
  video_header |= is_keyframe ? 0x10 : 0x20; // FrameType: 1 (keyframe), 2 (inter)
  tag.push_back(video_header);

  // --- [3] AVCPacketType (1 byte) ---
  tag.push_back(1); // 1 = NALU (0이면 AVCDecoderConfigurationRecord)

  // --- [4] CompositionTime (3 bytes) ---
  int32_t cts = pkt->pts - pkt->dts; // keyframe이면 0
  if (cts < 0)
    cts = 0; // underflow 방지
  tag.push_back((cts >> 16) & 0xFF);
  tag.push_back((cts >> 8) & 0xFF);
  tag.push_back(cts & 0xFF);

  // --- [5] Payload: Annex-B NALs (pkt->data ~ pkt->data + pkt->size) ---
  tag.insert(tag.end(), pkt->data, pkt->data + pkt->size);

  // --- [6] Patch DataSize (bytes 1~3) ---
  uint32_t data_size = tag.size() - 11;
  tag[1] = (data_size >> 16) & 0xFF;
  tag[2] = (data_size >> 8) & 0xFF;
  tag[3] = data_size & 0xFF;

  // --- [7] PreviousTagSize ---
  uint32_t total_size = tag.size();
  tag.push_back((total_size >> 24) & 0xFF);
  tag.push_back((total_size >> 16) & 0xFF);
  tag.push_back((total_size >> 8) & 0xFF);
  tag.push_back(total_size & 0xFF);

  return tag;
}
