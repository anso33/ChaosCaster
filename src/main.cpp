#include <iostream>
#include <fstream>

#include <libavformat/avformat.h>
#include <spdlog/spdlog.h>
#include "util/config.h"
#include "broadcast/broadcast.h"
#include "demux/demux.h"

int main(int argc, char** argv) {
	avformat_network_init();

  std::ifstream configFile("config.json");
  if (!configFile.is_open()) {
    spdlog::error("[main] fail to open config.json.");
    return 1;
  }

  nlohmann::json config;
  configFile >> config;
  config::BroadcastConfig conf = config.get<config::BroadcastConfig>();

  std::string inputPath = conf.input_path;
  spdlog::info("inputPath" + inputPath);

  Broadcast broadcast(inputPath);


  Demuxer demuxer;
  if (!demuxer.DemuxFile(broadcast)) {
    spdlog::error("[main] fail to demux.");
    return 1;
  }

  spdlog::info("[main] number of video packets: {}", broadcast.GetVideoPackets().size());
  spdlog::info("[main] number of audio packets: {}", broadcast.GetAudioPackets().size());

  const auto &audioPackets = broadcast.GetAudioPackets();
  const auto &videoPackets = broadcast.GetVideoPackets();


  return 0;
}
