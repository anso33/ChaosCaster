#pragma once

#include "broadcast/broadcast.h"
#include <iostream>
#include <spdlog/spdlog.h>

class Demuxer {
public:
  Demuxer() = default;
  bool DemuxFile(Broadcast &broadcast);
};
