#include "demux.h"

bool Demuxer::DemuxFile(Broadcast &broadcast) {
  const std::string &filename = broadcast.GetInputPath();
  AVFormatContext *fmtCtx = nullptr;

  if (avformat_open_input(&fmtCtx, filename.c_str(), nullptr, nullptr) < 0) {
    spdlog::error("[DemuxFile] fail to open inputfile: " + filename);
    return false;
  }

  if (avformat_find_stream_info(fmtCtx, nullptr) < 0) {
    spdlog::error("[DemuxFile] fail to read stream-info.");
    return false;
  }

  // #ifndef NDEBUG
  //   av_dump_format(fmtCtx, 0, filename.c_str(), 0);
  // #endif

  int videoIdx = -1;
  int audioIdx = -1;
  for (unsigned i = 0; i < fmtCtx->nb_streams; ++i) {
    AVStream *stream = fmtCtx->streams[i];
    if (stream->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && videoIdx == -1) {
      videoIdx = i;
      broadcast.SetVideoStream(stream);
      broadcast.SetVideoCodecParameters(stream->codecpar);
      broadcast.SetTimeBases(stream->time_base, broadcast.GetAudioPackets().empty()
                                                    ? AVRational{1, 1}
                                                    : broadcast.GetAudioPackets().front()->time_base);
    } else if (stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO && audioIdx == -1) {
      audioIdx = i;
      broadcast.SetAudioStream(stream);
      broadcast.SetAudioCodecParameters(stream->codecpar);
      broadcast.SetTimeBases(broadcast.GetVideoPackets().empty() ? AVRational{1, 1}
                                                                 : broadcast.GetVideoPackets().front()->time_base,
                             stream->time_base);
    }
  }
  broadcast.SetStreamIndices(videoIdx, audioIdx);

  AVPacket pkt;
  while (av_read_frame(fmtCtx, &pkt) >= 0) {
    PacketPtr pktCopy(av_packet_alloc(), [](AVPacket *p) {
      av_packet_unref(p);
      av_packet_free(&p);
    });

    if (!pktCopy || av_packet_ref(pktCopy.get(), &pkt) < 0) {
      spdlog::error("[DemuxFile] fail to copy packet.");
      av_packet_unref(&pkt);
      continue;
    }

    if (pkt.stream_index == videoIdx)
      broadcast.AddVideoPacket(pktCopy);
    else if (pkt.stream_index == audioIdx)
      broadcast.AddAudioPacket(pktCopy);

    av_packet_unref(&pkt);
  }

  avformat_close_input(&fmtCtx);
  return true;
}
