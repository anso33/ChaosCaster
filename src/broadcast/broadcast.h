#pragma once

#include <memory>
#include <spdlog/spdlog.h>
#include <string>
#include <vector>
#include <__atomic/aliases.h>

extern "C" {
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
}

using PacketPtr = std::shared_ptr<AVPacket>;

class Broadcast {
public:
  explicit Broadcast(const std::string &inputPath);

  void Initialize();

  const std::string &GetInputPath() const;

  void SetStreamIndices(int videoIdx, int audioIdx);
  void SetAudioStream(AVStream *audioStream);
  void SetVideoStream(AVStream *videoStream);
  void SetAudioCodecParameters(AVCodecParameters *codecpars);
  void SetVideoCodecParameters(AVCodecParameters *codecpars);
  void SetTimeBases(AVRational videoTB, AVRational audioTB);
  void AddVideoPacket(PacketPtr pkt);
  void AddAudioPacket(PacketPtr pkt);

  int GetVideoStreamIdx() const;
  int GetAudioStreamIdx() const;

  const std::vector<PacketPtr> &GetVideoPackets() const;
  const std::vector<PacketPtr> &GetAudioPackets() const;

  const AVRational GetAudioTimebase() const;
  const AVRational GetVideoTimebase() const;
  const AVCodecParameters *GetAudioCodecParameters() const;
  const AVCodecParameters *GetVideoCodecParameters() const;

  void AddAudioTag(std::vector<uint8_t> tag) { flv_audio_tags_.push_back(std::move(tag)); }
  void AddVideoTag(std::vector<uint8_t> tag) { flv_video_tags_.push_back(std::move(tag)); }

  const std::vector<std::vector<uint8_t>> &GetAudioTags() const { return flv_audio_tags_; }
  const std::vector<std::vector<uint8_t>> &GetVideoTags() const { return flv_video_tags_; }



  ~Broadcast() {
    if (video_codec_param_) {
      avcodec_parameters_free(&video_codec_param_);
      video_codec_param_ = nullptr;
    }
    if (audio_codec_param_) {
      avcodec_parameters_free(&audio_codec_param_);
      audio_codec_param_ = nullptr;
    }
  }

private:
  std::string input_path_;

  AVStream *video_stream_ = nullptr;
  AVStream *audio_stream_ = nullptr;

  AVCodecParameters *video_codec_param_ = nullptr;
  AVCodecParameters *audio_codec_param_ = nullptr;

  int video_stream_idx_ = -1;
  int audio_stream_idx_ = -1;

  AVRational video_timebase_;
  AVRational audio_timebase_;

  std::vector<PacketPtr> video_packets_;
  std::vector<PacketPtr> audio_packets_;

  std::vector<std::vector<uint8_t>> flv_audio_tags_;
  std::vector<std::vector<uint8_t>> flv_video_tags_;

};
