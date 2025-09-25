#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace config {
struct RtmpInfo {
  std::string name;
  std::string rtmp_url;
};

struct BroadcastConfig {
  std::string input_path;
  std::vector<RtmpInfo> rtmp_infos;
};

inline void from_json(const nlohmann::json &j, RtmpInfo &info) {
  j.at("name").get_to(info.name);
  j.at("rtmp_url").get_to(info.rtmp_url);
}

inline void from_json(const nlohmann::json &j, BroadcastConfig &config) {
  j.at("input_path").get_to(config.input_path);
  j.at("rtmp_infos").get_to(config.rtmp_infos);
}

}; // namespace config