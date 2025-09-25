#include "broadcast.h"

Broadcast::Broadcast(const std::string &inputPath) : input_path_(inputPath) {}

void Broadcast::Initialize() {}
const std::string &Broadcast::GetInputPath() const { return input_path_; }

void Broadcast::SetAudioStream(AVStream *audioStream) { this->audio_stream_ = audioStream; }

void Broadcast::SetVideoStream(AVStream *videoStream) { this->video_stream_ = videoStream; }

void Broadcast::SetAudioCodecParameters(AVCodecParameters *codecpars) {
  if (this->audio_codec_param_) avcodec_parameters_free(&this->audio_codec_param_);
  this->audio_codec_param_ = avcodec_parameters_alloc();
  avcodec_parameters_copy(this->audio_codec_param_, codecpars);

  spdlog::debug("Audio Codec Copied:");
  //   spdlog::debug("  codec_id: {} ({})", audioCodecParam->codec_id, avcodec_get_name(audioCodecParam->codec_id));
  spdlog::debug("  sample_rate: {}", audio_codec_param_->sample_rate);
  spdlog::debug("  channels: {}", audio_codec_param_->ch_layout.nb_channels);
  spdlog::debug("  format: {}", audio_codec_param_->format);

  spdlog::debug("Original Codec:");
  //   spdlog::debug("  codec_id: {} ({})", codecpars->codec_id, avcodec_get_name(codecpars->codec_id));
  spdlog::debug("  sample_rate: {}", codecpars->sample_rate);
  spdlog::debug("  channels: {}", codecpars->ch_layout.nb_channels);
  spdlog::debug("  format: {}", codecpars->format);
}

void Broadcast::SetVideoCodecParameters(AVCodecParameters *codecpars) {
  if (this->video_codec_param_)
    avcodec_parameters_free(&this->video_codec_param_);

  this->video_codec_param_ = avcodec_parameters_alloc();
  avcodec_parameters_copy(this->video_codec_param_, codecpars);
}

void Broadcast::SetStreamIndices(int videoIdx, int audioIdx) {
  this->video_stream_idx_ = videoIdx;
  this->audio_stream_idx_ = audioIdx;
}

void Broadcast::SetTimeBases(AVRational videoTB, AVRational audioTB) {
  this->video_timebase_ = videoTB;
  this->audio_timebase_ = audioTB;
}

void Broadcast::AddVideoPacket(PacketPtr pkt) { video_packets_.push_back(std::move(pkt)); }

void Broadcast::AddAudioPacket(PacketPtr pkt) { audio_packets_.push_back(std::move(pkt)); }

int Broadcast::GetVideoStreamIdx() const { return video_stream_idx_; }

int Broadcast::GetAudioStreamIdx() const { return audio_stream_idx_; }

const std::vector<PacketPtr> &Broadcast::GetVideoPackets() const { return video_packets_; }

const std::vector<PacketPtr> &Broadcast::GetAudioPackets() const { return audio_packets_; }

const AVRational Broadcast::GetAudioTimebase() const { return this->audio_stream_->time_base; }

const AVRational Broadcast::GetVideoTimebase() const { return this->video_stream_->time_base; }

const AVCodecParameters *Broadcast::GetAudioCodecParameters() const { return this->audio_codec_param_; }

const AVCodecParameters *Broadcast::GetVideoCodecParameters() const { return this->video_codec_param_; }


