#include "connection.h"

RtmpConnection::RtmpConnection(IOContextManager &provider, const std::string &rtmp_url)
    : io_context_(provider.GetIOContext()), rtmp_info_(ParseRtmpUrl(rtmp_url)),
      logger_(fmt::format("[{}:{}]", rtmp_info_.host, rtmp_info_.port)) {

  socket_ = provider.CreateSocket(rtmp_info_.host, rtmp_info_.port);
  socket_->SetLogger(logger_.GetLogger());
  chunk_size_ = 4096;
  recv_buffer_.resize(4096);
  socket_connected_ = false;
  status_ = RtmpConnectionStatus::Disconnected;
  handshake_phase_ = HandshakePhase::ExpectingS0S1;

  // LOG_DEBUG_M(logger_.GetLogger(), "RtmpConnection", "initialize.");
  spdlog::info("[RtmpConnection::Initialize] host={}, port={}, app_name={}, stream_key={}", rtmp_info_.host,
               rtmp_info_.port, rtmp_info_.app_name, rtmp_info_.stream_key);
}

void RtmpConnection::Connect() {
  if (status_ != RtmpConnectionStatus::Disconnected)
    return;

  LOG_DEBUG_M(logger_.GetLogger(), "Connect", "Try connecting to rtmp server.");
  socket_->Connect(rtmp_info_.host, rtmp_info_.port);
  status_ = RtmpConnectionStatus::SocketConnecting;

  SendRaw(CreateC0C1()); // Handshake 초기 메시지 C0C1 보내기
  handshake_phase_ = HandshakePhase::ExpectingS0S1;
  Listen();
}

void RtmpConnection::Listen() {
  // spdlog::debug("[RtmpConnection::Listen] start to listen {}", logger_.GetName());

  socket_->AsyncReadSome(boost::asio::buffer(recv_buffer_), [this](boost::system::error_code ec,
                                                                   std::size_t bytes_transferred) {
    if (ec) {
      spdlog::error("Async read failed: {}", ec.message());
      // TODO: 연결 종료 처리
    }
    auto chunk = std::make_shared<std::vector<uint8_t>>(recv_buffer_.begin(), recv_buffer_.begin() + bytes_transferred);
    spdlog::debug("[RtmpConnection::Listen] Get msg from rtmp server : {}", bytes_transferred);
    PushRecvChunk(chunk);
    Listen();
  });
}

void RtmpConnection::PushRecvChunk(std::shared_ptr<std::vector<uint8_t>> packet) {
  recv_queue_.push(packet);
  PrintAsciiPreview(*packet, 100, "From RTMP");

  boost::asio::post(io_context_, [this]() { ProcessChunks(); });
}

void RtmpConnection::ProcessChunks() {
  while (true) {
    auto recv_packet = recv_queue_.pop();
    if (!recv_packet)
      break;

    auto &packet = *recv_packet;

    if (status_ == RtmpConnectionStatus::SocketConnecting) {
      HandleHandshake(*packet); // raw binary 전달
      continue;
    }

    // RTMP packet header 파싱
    RtmpChunkHeader header;
    if (!ParseChunkHeader(*packet, header)) {
      continue;
    }

    size_t data_offset = header.header_length;
    size_t payload_size = packet->size() - data_offset;
    const uint8_t *data_ptr = packet->data() + data_offset;

    // 조립 중인 메시지를 찾음 (csid 기준)
    IncompleteMessage &msg = incomplete_messages_[header.csid];

    // 새로운 메시지 시작이면 초기화
    if (msg.received == 0) {
      msg.expected_length = header.message_length;
      msg.message_type_id = header.message_type_id;
      spdlog::warn("new message, id is {}", msg.message_type_id);
      msg.message_stream_id = header.message_stream_id;
      msg.buffer.clear();
      msg.buffer.reserve(header.message_length);
    }

    // chunk payload 추가
    msg.buffer.insert(msg.buffer.end(), data_ptr, data_ptr + payload_size);
    msg.received += payload_size;

    // 메시지 완성 시 처리
    if (msg.received >= msg.expected_length) {
      spdlog::debug("[RtmpConnection::ProcessChunks] csid={}, fmt={}, timestamp={}, message_length={}, type_id={}, "
                    "stream_id={}, header_len={}",
                    header.csid, header.fmt, header.timestamp, header.message_length, header.message_type_id,
                    header.message_stream_id, header.header_length);
      HandleRtmpMessage(msg); // 완전한 메시지 전달
      incomplete_messages_.erase(header.csid);
    }
  }
}

bool RtmpConnection::ParseChunkHeader(const std::vector<uint8_t> &chunk, RtmpChunkHeader &out) {
  if (chunk.empty()) {
    spdlog::error("ParseChunkHeader: Chunk is empty.");
    return false;
  }

  uint8_t fmt_csid = chunk[0];
  out.fmt = (fmt_csid >> 6) & 0x03;    // fmt 값 추출
  uint8_t csid_base = fmt_csid & 0x3F; // 기본 csid 값 추출

  size_t index = 1; // Basic Header 다음부터 시작

  // 1. CSID 확장 처리 (Basic Header 완료)
  if (csid_base == 0) { // 2바이트 CSID
    if (chunk.size() < 2) {
      spdlog::error("ParseChunkHeader: Insufficient data for 2-byte CSID.");
      return false;
    }
    out.csid = 64 + chunk[1];
    index += 1;
  } else if (csid_base == 1) { // 3바이트 CSID
    if (chunk.size() < 3) {
      spdlog::error("ParseChunkHeader: Insufficient data for 3-byte CSID.");
      return false;
    }
    out.csid = 64 + chunk[1] + (chunk[2] * 256); // Little Endian
    index += 2;
  } else { // 1바이트 CSID
    out.csid = csid_base;
  }

  // // DEBUG: Basic Header 파싱 후 상태
  // spdlog::debug("ParseChunkHeader: Basic Header - fmt={}, csid={}, index={}", out.fmt, out.csid, index);
  // if (chunk.size() > index) {
  //   spdlog::debug("ParseChunkHeader: Data at current index (next {} bytes): {:x}",
  //                 std::min(chunk.size() - index, (size_t)10),
  //                 spdlog::to_hex(chunk.begin() + index, chunk.begin() + std::min(chunk.size(), index + 10)));
  // }

  // 2. fmt 값에 따른 Message Header 파싱
  switch (out.fmt) {
  case 0: { // Type 0: Timestamp, Message Length, Type ID, Stream ID (11 bytes total)
    if (chunk.size() < index + 11) {
      spdlog::error(
          "ParseChunkHeader: Insufficient data for FMT 0 header (expected 11 bytes). current_size={}, needed={}",
          chunk.size() - index, 11);
      return false;
    }
    // 3-byte timestamp (BE)
    out.timestamp = (chunk[index] << 16) | (chunk[index + 1] << 8) | chunk[index + 2];
    spdlog::debug("  FMT 0: Timestamp bytes: {:02x}{:02x}{:02x}, parsed: {}", chunk[index], chunk[index + 1],
                  chunk[index + 2], out.timestamp);
    index += 3;

    // 3-byte message length (BE)
    out.message_length = (chunk[index] << 16) | (chunk[index + 1] << 8) | chunk[index + 2];
    spdlog::debug("  FMT 0: Message Length bytes: {:02x}{:02x}{:02x}, parsed: {}", chunk[index], chunk[index + 1],
                  chunk[index + 2], out.message_length);
    index += 3;

    // 1-byte message type ID
    out.message_type_id = chunk[index];
    spdlog::debug("  FMT 0: Message Type ID byte: {:02x}, parsed: {}", chunk[index], out.message_type_id);
    index += 1;

    // 4-byte message stream ID (LE)
    out.message_stream_id =
        chunk[index] | (chunk[index + 1] << 8) | (chunk[index + 2] << 16) | (chunk[index + 3] << 24);
    spdlog::debug("  FMT 0: Message Stream ID bytes: {:02x}{:02x}{:02x}{:02x}, parsed: {}", chunk[index],
                  chunk[index + 1], chunk[index + 2], chunk[index + 3], out.message_stream_id);
    index += 4;
    break;
  }
  case 1: { // Type 1: Timestamp, Message Length, Type ID (7 bytes total)
    if (chunk.size() < index + 7) {
      spdlog::error(
          "ParseChunkHeader: Insufficient data for FMT 1 header (expected 7 bytes). current_size={}, needed={}",
          chunk.size() - index, 7);
      return false;
    }
    // 3-byte timestamp (BE)
    out.timestamp = (chunk[index] << 16) | (chunk[index + 1] << 8) | chunk[index + 2];
    spdlog::debug("  FMT 1: Timestamp bytes: {:02x}{:02x}{:02x}, parsed: {}", chunk[index], chunk[index + 1],
                  chunk[index + 2], out.timestamp);
    index += 3;

    // 3-byte message length (BE)
    out.message_length = (chunk[index] << 16) | (chunk[index + 1] << 8) | chunk[index + 2];
    spdlog::debug("  FMT 1: Message Length bytes: {:02x}{:02x}{:02x}, parsed: {}", chunk[index], chunk[index + 1],
                  chunk[index + 2], out.message_length);
    index += 3;

    // 1-byte message type ID
    out.message_type_id = chunk[index];
    spdlog::debug("  FMT 1: Message Type ID byte: {:02x}, parsed: {}", chunk[index], out.message_type_id);
    index += 1;
    // Stream ID는 이전 청크에서 가져와야 함 (이 로직은 ProcessChunks에서 담당)
    break;
  }
  case 2: { // Type 2: Timestamp (3 bytes total)
    if (chunk.size() < index + 3) {
      spdlog::error(
          "ParseChunkHeader: Insufficient data for FMT 2 header (expected 3 bytes). current_size={}, needed={}",
          chunk.size() - index, 3);
      return false;
    }
    // 3-byte timestamp (BE)
    out.timestamp = (chunk[index] << 16) | (chunk[index + 1] << 8) | chunk[index + 2];
    spdlog::debug("  FMT 2: Timestamp bytes: {:02x}{:02x}{:02x}, parsed: {}", chunk[index], chunk[index + 1],
                  chunk[index + 2], out.timestamp);
    index += 3;
    // Message Length, Type ID, Stream ID는 이전 청크에서 가져와야 함 (이 로직은 ProcessChunks에서 담당)
    break;
  }
  case 3: { // Type 3: No Message Header (0 bytes total)
    // 모든 필드는 이전 청크에서 가져와야 함 (이 로직은 ProcessChunks에서 담당)
    spdlog::debug("  FMT 3: No Message Header. All fields inherited.");
    break;
  }
  default: {
    spdlog::error("ParseChunkHeader: Unknown FMT type: {}", out.fmt);
    return false;
  }
  }

  out.header_length = index;
  spdlog::debug("ParseChunkHeader: Final header_length={}", out.header_length);
  return true;
}
// bool RtmpConnection::ParseChunkHeader(const std::vector<uint8_t> &chunk, RtmpChunkHeader &out) {
//   if (chunk.size() < 1)
//     return false;

//   uint8_t fmt_csid = chunk[0];
//   out.fmt = (fmt_csid >> 6) & 0x03;
//   uint8_t csid = fmt_csid & 0x3F;
//   spdlog::error("out.fmt {}, csid {}", out.fmt, csid);

//   size_t index = 1;

//   // CSID 확장
//   if (csid == 0) {
//     if (chunk.size() < 2)
//       return false;
//     out.csid = 64 + chunk[1];
//     index += 1;
//   } else if (csid == 1) {
//     if (chunk.size() < 3)
//       return false;
//     out.csid = 64 + chunk[1] + (chunk[2] * 256);
//     index += 2;
//   } else {
//     out.csid = csid;
//   }
//   spdlog::error("out.fmt {}, out.csid {}", out.fmt, out.csid);

//   // 기본 chunk header 길이
//   size_t base_header_len = index;

//   // 메시지 헤더 (FMT에 따라 다름)
//   if (out.fmt <= 2) {
//     if (chunk.size() < index + 7)
//       return false;

//     // 3-byte timestamp (BE)
//     out.timestamp = (chunk[index] << 16) | (chunk[index + 1] << 8) | chunk[index + 2];
//     out.message_length = (chunk[index + 3] << 16) | (chunk[index + 4] << 8) | chunk[index + 5];
//     out.message_type_id = chunk[index + 6];
//     index += 7;

//     if (out.fmt == 0) {
//       // FMT 0만 message stream ID 포함 (LE)
//       if (chunk.size() < index + 4)
//         return false;
//       out.message_stream_id =
//           chunk[index] | (chunk[index + 1] << 8) | (chunk[index + 2] << 16) | (chunk[index + 3] << 24);
//       index += 4;
//     }
//   }

//   out.header_length = index;
//   return true;
// }

void RtmpConnection::HandleHandshake(const std::vector<uint8_t> &msg) {
  handshake_buffer_.insert(handshake_buffer_.end(), msg.begin(), msg.end());

  if (handshake_phase_ == HandshakePhase::ExpectingS0S1) {
    if (handshake_buffer_.size() < 1537) {
      return; // 아직 S0 + S1 도착 전
    }

    // S0 + S1 처리
    uint8_t server_version = handshake_buffer_[0];
    std::vector<uint8_t> s1(handshake_buffer_.begin() + 1, handshake_buffer_.begin() + 1537);

    spdlog::info("Received S0+S1, server version = {}", server_version);

    // C2 생성 후 전송
    SendRaw(CreateC2(s1)); // ↓ raw 바이너리 전송 함수

    // 다음 단계로
    handshake_buffer_.erase(handshake_buffer_.begin(), handshake_buffer_.begin() + 1537);
    handshake_phase_ = HandshakePhase::ExpectingS2;
  }

  if (handshake_phase_ == HandshakePhase::ExpectingS2) {
    if (handshake_buffer_.size() < 1536) {
      return; // 아직 S2 부족
    }

    std::vector<uint8_t> s2(handshake_buffer_.begin(), handshake_buffer_.begin() + 1536);
    spdlog::info("Received S2 ({} bytes)", s2.size());

    handshake_buffer_.clear();
    handshake_phase_ = HandshakePhase::Done;

    // RTMP 핸드셰이크 완료
    status_ = RtmpConnectionStatus::HandshakeDone;
    spdlog::info("RTMP handshake complete");

    SendConnectMsg();
    status_ = RtmpConnectionStatus::ConnectSent;
  }
}

void RtmpConnection::HandleRtmpMessage(const IncompleteMessage &chunk) {
  spdlog::debug("[RtmpConnection::HandleRtmpMessage] message type id {}", chunk.message_type_id);
  switch (chunk.message_type_id) {
  case 1:
    HandleSetChunkSize(chunk.buffer);
    break;
  case 3:
    HandleAcknowledgement(chunk.buffer);
    break;
  case 4:
    HandleUserControl(chunk.buffer);
    break;
  case 5:
    HandleWindowAcknowLedgementSize(chunk.buffer);
    break;
  case 6:
    HandlePeerBandwidth(chunk.buffer);
    break;
  case 8:
    HandleAudio(chunk.buffer);
    break;
  case 9:
    HandleVideo(chunk.buffer);
    break;
  case 18:
    HandleDataMessage(chunk.buffer);
    break;
  case 20:
    HandleCommandMessage(chunk.buffer);
    break;
  default:
    spdlog::warn("Unknown messageTypeId: {}", chunk.message_type_id);
  }
}

void RtmpConnection::HandleSetChunkSize(const std::vector<uint8_t> &payload) {
  if (payload.size() < 4) {
    spdlog::warn("SetChunkSize: payload too short");
    return;
  }

  uint32_t new_chunk_size = (payload[0] << 24) | (payload[1] << 16) | (payload[2] << 8) | payload[3];
  spdlog::info("Received SetChunkSize: {}", new_chunk_size);

  chunk_size_ = new_chunk_size; // 수신 chunk size 업데이트
}

void RtmpConnection::HandleAcknowledgement(const std::vector<uint8_t> &payload) {
  if (payload.size() < 4) {
    spdlog::warn("Acknowledgement: payload too short");
    return;
  }

  uint32_t ack = (payload[0] << 24) | (payload[1] << 16) | (payload[2] << 8) | payload[3];
  spdlog::info("Received Acknowledgement: {}", ack);
  // 필요 시 처리 로직 추가
}

void RtmpConnection::HandleWindowAcknowLedgementSize(const std::vector<uint8_t> &payload) {
  if (payload.size() < 4) {
    spdlog::warn("Invalid Window Acknowledgement Size message (too short)");
    return;
  }
  uint32_t windowSize = (payload[0] << 24) | (payload[1] << 16) | (payload[2] << 8) | payload[3];
  spdlog::info("Received Window Acknowledgement Size: {}", windowSize);
  // 필요하면 저장하거나 ACK 응답 로직 작성 가능
  // SendAcknowledgement(windowSize);
}

void RtmpConnection::HandlePeerBandwidth(const std::vector<uint8_t> &payload) {
  if (payload.size() < 5) {
    spdlog::warn("Invalid Set Peer Bandwidth message (too short)");
    return;
  }
  uint32_t windowSize = (payload[0] << 24) | (payload[1] << 16) | (payload[2] << 8) | payload[3];
  uint8_t limitType = payload[4]; // 0: Hard, 1: Soft, 2: Dynamic
  std::string limitStr;
  switch (limitType) {
  case 0:
    limitStr = "Hard";
    break;
  case 1:
    limitStr = "Soft";
    break;
  case 2:
    limitStr = "Dynamic";
    break;
  default:
    limitStr = "Unknown";
    break;
  }
  spdlog::info("Received Set Peer Bandwidth: {}, Limit Type: {}", windowSize, limitStr);
  // 필요하면 상태 저장 가능
}

void RtmpConnection::HandleUserControl(const std::vector<uint8_t> &payload) {
  if (payload.size() < 2)
    return;

  uint16_t event_type = (payload[0] << 8) | payload[1];
  spdlog::info("UserControl: event_type = {}", event_type);

  switch (event_type) {
  case 0: // Stream Begin
    spdlog::info("→ Stream Begin");
    break;
  case 1: // Stream EOF
    spdlog::info("→ Stream EOF");
    break;
  case 6: // Ping Request
    spdlog::info("→ Ping Request");
    break;
  case 7: // Ping Response
    spdlog::info("→ Ping Response");
    break;
  default:
    spdlog::warn("Unknown UserControl type: {}", event_type);
  }
}

void RtmpConnection::HandleAudio(const std::vector<uint8_t> &payload) {
  if (payload.empty())
    return;
  uint8_t sound_format = (payload[0] >> 4) & 0x0F;
  spdlog::info("Audio packet, format = {}", sound_format);
  // 필요한 경우 디코딩 or relay
}

void RtmpConnection::HandleVideo(const std::vector<uint8_t> &payload) {
  if (payload.empty())
    return;
  uint8_t frame_type = (payload[0] >> 4) & 0x0F;
  uint8_t codec_id = payload[0] & 0x0F;
  spdlog::info("Video packet, frame_type = {}, codec_id = {}", frame_type, codec_id);
  // 필요한 경우 디코딩 or relay
}

void RtmpConnection::HandleDataMessage(const std::vector<uint8_t> &payload) {
  spdlog::info("DataMessage (type 18), size = {}", payload.size());
  // 추후 AMF0 파서 구현 후 처리
}

void RtmpConnection::HandleCommandMessage(const std::vector<uint8_t> &payload) {
  size_t offset = 0;

  std::string command = Amf::ReadString(payload, offset);
  double transaction_id = Amf::ReadNumber(payload, offset);

  spdlog::info("Received Command: {}, txid: {}", command, transaction_id);

  if (command == "_result") {
    HandleResult(payload, offset, static_cast<int>(transaction_id));
  } else if (command == "onStatus") {
    HandleOnStatus(payload, offset);
  } else if (command == "onBWDone") {
    HandleOnBWDone();
  } else {
    spdlog::warn("Unhandled command: {}", command);
  }
}

void RtmpConnection::HandleResult(const std::vector<uint8_t> &payload, size_t offset, int txid) {
  switch (txid) {
  case 1: // connect response
    spdlog::info("RTMP Connect OK. Sending createStream...");
    SendCreateStream(); // transactionId = 2
    break;
  case 2: { // createStream response
    double stream_id = Amf::ReadNumber(payload, offset);
    stream_id_ = static_cast<uint32_t>(stream_id);
    spdlog::info("Stream ID = {}", stream_id_);
    SendPublish(); // transactionId = 3
    break;
  }
  case 3:
    spdlog::info("Publish result acknowledged");
    break;
  default:
    spdlog::warn("Unhandled _result txid: {}", txid);
  }
}

void RtmpConnection::HandleOnStatus(const std::vector<uint8_t> &payload, size_t offset) {
  std::string level = Amf::ReadString(payload, offset); // ex: "status"
  std::string code = Amf::ReadString(payload, offset);  // ex: "NetStream.Publish.Start"
  spdlog::info("onStatus: level={}, code={}", level, code);

  if (code == "NetStream.Publish.Start") {
    spdlog::info("📡 Publish started!");
    status_ = RtmpConnectionStatus::Publishing;
  } else if (code == "NetStream.Play.Start") {
    spdlog::info("▶️ Play started!");
  } else {
    spdlog::warn("Unhandled onStatus code: {}", code);
  }
}

void RtmpConnection::HandleOnBWDone() {
  spdlog::info("onBWDone received");
  // 보통 무시 가능
}

void RtmpConnection::DisConnect() {
  socket_->Close();
  spdlog::info("[RTMP] Connection closed.");
}

void RtmpConnection::SendRaw(const std::vector<uint8_t> &data) {
  spdlog::debug("[RtmpConnection::SendRaw] send raw data to {}", logger_.GetName());

  socket_->AsyncWrite(data, [](boost::system::error_code ec, std::size_t) {
    if (ec) {
      spdlog::error("Async write failed: {}", ec.message());
    }
  });
}

// handshaking

// c0/s0: RTMP version 정보
// c1/s1: 동기화 할 시간, peer를 구분할 random data
// c2/s2: 각자 peer의 c1/s1에 대한 echo
std::vector<uint8_t> RtmpConnection::CreateC0C1() {
  std::vector<uint8_t> data(1537);
  data[0] = 0x03; // RTMP version

  auto now = static_cast<uint32_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
          .count() /
      1000);
  data[1] = (now >> 24) & 0xff;
  data[2] = (now >> 16) & 0xff;
  data[3] = (now >> 8) & 0xff;
  data[4] = now & 0xff;

  data[5] = data[6] = data[7] = data[8] = 0x00; // 0

  std::mt19937 rng(std::random_device{}());
  for (size_t i = 9; i < 1537; ++i)
    data[i] = static_cast<uint8_t>(rng());

  return data;
}

std::vector<uint8_t> RtmpConnection::CreateC2(const std::vector<uint8_t> &s1) {
  std::vector<uint8_t> c2(1536);

  // time
  c2[0] = s1[0];
  c2[1] = s1[1];
  c2[2] = s1[2];
  c2[3] = s1[3];

  // time2 (ack time)
  auto now = static_cast<uint32_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
          .count() /
      1000);
  c2[4] = (now >> 24) & 0xff;
  c2[5] = (now >> 16) & 0xff;
  c2[6] = (now >> 8) & 0xff;
  c2[7] = now & 0xff;

  std::copy(s1.begin() + 8, s1.end(), c2.begin() + 8); // echo random

  return c2;
}

void RtmpConnection::SendConnectMsg() {
  spdlog::debug("[RtmpConnection::SendConnectMsg]");
  if (status_ != RtmpConnectionStatus::HandshakeDone)
    return;
  std::vector<uint8_t> payload;

  // AMF0 String: "connect"
  Amf::WriteString(payload, "connect");

  // AMF0 Number: transaction ID
  double txn = NextTransactionId();
  Amf::WriteNumber(payload, txn);

  // AMF0 Object
  Amf::WriteObjectStart(payload);
  Amf::WriteKeyValue(payload, "app", rtmp_info_.app_name);
  Amf::WriteKeyValue(payload, "tcUrl", "rtmp://localhost:1935/stream");
  Amf::WriteKeyValue(payload, "flashVer", "LNX 9,0,124,2");
  Amf::WriteKeyValue(payload, "swfUrl", "");
  Amf::WriteKeyValue(payload, "pageUrl", "");
  Amf::WriteKeyValue(payload, "fpad", false);
  Amf::WriteKeyValue(payload, "capabilities", 15.0);
  Amf::WriteKeyValue(payload, "audioCodecs", 3575.0);
  Amf::WriteKeyValue(payload, "videoCodecs", 252.0);
  Amf::WriteKeyValue(payload, "videoFunction", 1.0);
  Amf::WriteKeyValue(payload, "objectEncoding", 0.0);
  Amf::WriteObjectEnd(payload);

  spdlog::debug("[SendConnectMsg] payload is (length {})", payload.size());

  SendChunksDirectly(RtmpChunkGenerator::MakeChunk(payload, 0, 20, 0));
  // type 20 = AMF0 command, streamId = 0
  status_ = RtmpConnectionStatus::ConnectSent;
}

void RtmpConnection::SendSetChunkSize(uint32_t chunk_size) {
  std::vector<uint8_t> payload(4);
  payload[0] = (chunk_size >> 24) & 0xFF;
  payload[1] = (chunk_size >> 16) & 0xFF;
  payload[2] = (chunk_size >> 8) & 0xFF;
  payload[3] = (chunk_size) & 0xFF;

  // fmt=0, csid=2 이상 사용, type_id=1, stream_id=0
  auto chunks = RtmpChunkGenerator::MakeChunk(payload, 0, /*type_id=*/1, /*stream_id=*/0);

  SendChunksDirectly(chunks); // 실제 전송
  spdlog::debug("[RtmpConnection::SendSetChunkSize] Sent chunk size = {}", chunk_size);
}

void RtmpConnection::SendAcknowledgement(uint32_t totalReceived) { // TODO 누적 received byte 보내기?!?!
  spdlog::debug("[RtmpConnection::SendAcknowledgement] sending ACK for {} bytes", totalReceived);

  // 1. Payload: 4-byte big-endian integer
  std::vector<uint8_t> payload(4);
  payload[0] = (totalReceived >> 24) & 0xFF;
  payload[1] = (totalReceived >> 16) & 0xFF;
  payload[2] = (totalReceived >> 8) & 0xFF;
  payload[3] = totalReceived & 0xFF;

  // 2. 메시지 전송: type_id 3 (Acknowledgement), stream_id 0
  SendChunksDirectly(RtmpChunkGenerator::MakeChunk(payload, 0, 3, 0));

  spdlog::debug("[RtmpConnection::SendAcknowledgement] ACK chunk sent, size={}", payload.size());
}

// void RtmpConnection::SendCreateStreamMsg() { // 요거 응답으로 stream_id_ 받기
//   std::vector<uint8_t> payload;

//   Amf::WriteString(payload, "createStream");

//   // AMF0 Number: transaction ID
//   Amf::WriteNumber(payload, 2.0);

//   spdlog::debug("[SendConnectMsg] payload is (length {})\n{}", payload.size(), payload);

//   SendChunksDirectly(RtmpChunkGenerator::MakeChunk(payload, 0, 20, stream_id_));
//   // type 20 = AMF0 command, streamId = 0
// }

void RtmpConnection::SendCreateStream() {
  spdlog::debug("[RtmpConnection::SendCreateStream]");

  double txn = NextTransactionId();

  // 1. 응답 핸들러 등록
  pending_requests_[txn] = [this](const Amf::Object &result) {
    this->stream_id_ = Amf::GetNumber(result, "streamId");
    spdlog::info("[RtmpConnection::SendCreateStream] RtmpServer assigned Stream ID : {}", stream_id_);
    SendPublish();
  };

  // 2. 메시지 구성
  std::vector<uint8_t> payload;
  Amf::WriteString(payload, "createStream"); // command name
  Amf::WriteNumber(payload, txn);            // transactionId
  Amf::WriteNull(payload);                   // command object (always null)

  // 3. 전송
  spdlog::debug("[RtmpConnection::SendCreateStream] payload is (length {}) | txn {}", payload.size(), txn);
  SendChunksDirectly(RtmpChunkGenerator::MakeChunk(payload, 0, 20, stream_id_));
}

void RtmpConnection::SendPublish() {
  spdlog::debug("[RtmpConnection::SendPublish]");

  std::vector<uint8_t> payload;

  Amf::WriteString(payload, "publish");

  // AMF0 Number: transaction ID
  double txn = NextTransactionId();
  Amf::WriteNumber(payload, txn);

  // AMF0 null
  Amf::WriteNull(payload);

  // AMF0 String: stream name
  Amf::WriteString(payload, rtmp_info_.stream_key);

  // AMF0 String: publish type ("live" | "record" | "append")
  Amf::WriteString(payload, "live");

  spdlog::debug("[RtmpConnection::SendPublish] payload is (length {}) | txn {}", payload.size(), txn);

  // stream_id must be the one you got from createStream _result (e.g., 1)
  SendChunksDirectly(RtmpChunkGenerator::MakeChunk(payload, 0, 20, stream_id_));
}

void RtmpConnection::SendChunks() {
  std::shared_ptr<std::vector<uint8_t>> chunk;
  while (send_queue_.pop(chunk)) {
    socket_->Send(*chunk); // shared_ptr 내부 vector 참조
  }
}

void RtmpConnection::SendChunksDirectly(const std::vector<RtmpChunkBytes> &chunks) {
  std::vector<uint8_t> combined;

  // 1. 전체 청크 크기 계산 & buffer reserve
  size_t total_size = 0;
  for (const auto &chunk : chunks) {
    total_size += chunk.size();
  }
  combined.reserve(total_size);

  // 2. 모든 chunk를 하나로 병합
  for (const auto &chunk : chunks) {
    combined.insert(combined.end(), chunk.begin(), chunk.end());
  }

  // 3. async_write 로 전송 (shared_ptr로 lifetime 보장)
  auto buffer_ptr = std::make_shared<std::vector<uint8_t>>(std::move(combined));
  boost::asio::async_write(*socket_, boost::asio::buffer(*buffer_ptr),
                           [buffer_ptr](boost::system::error_code ec, std::size_t) {
                             if (ec) {
                               spdlog::error("Failed to send combined RTMP chunks: {}", ec.message());
                             }
                             // buffer_ptr 자동 해제
                           });
}

// bool RtmpConnection::ReadNextChunk(RtmpChunk &outChunk) {
// uint8_t basicHeader[1];
// if (!socket_->Receive(basicHeader, 1))
//   return false;

// uint8_t fmt = (basicHeader[0] >> 6) & 0x03;
// uint8_t csid = basicHeader[0] & 0x3F;

// uint8_t msgHeader[11] = {};
// size_t headerLen = (fmt == 0) ? 11 : (fmt == 1 ? 7 : (fmt == 2 ? 3 : 0));
// if (headerLen > 0 && !socket_->Receive(msgHeader, headerLen))
//   return false;

// uint32_t timestamp = (msgHeader[0] << 16) | (msgHeader[1] << 8) | msgHeader[2];
// uint32_t length = (msgHeader[3] << 16) | (msgHeader[4] << 8) | msgHeader[5];
// uint8_t typeId = msgHeader[6];
// uint32_t streamId = msgHeader[7] | (msgHeader[8] << 8) | (msgHeader[9] << 16) | (msgHeader[10] << 24);

// std::vector<uint8_t> payload(length);
// if (!socket_->Receive(payload, length))
//   return false;

// outChunk = {fmt, csid, timestamp, typeId, streamId, std::move(payload)};
// return true;
// }

void RtmpConnection::PushSendChunks(std::vector<RtmpChunkBytes> chunks) {
  for (auto &chunk : chunks) {
    auto chunkPtr = std::make_shared<RtmpChunkBytes>(std::move(chunk));
    if (!send_queue_.push(chunkPtr)) {
      spdlog::error("[RTMP] Chunk queue full! Dropping chunk.");
    }
  }
}

RtmpInfo RtmpConnection::ParseRtmpUrl(const std::string &url) {
  static const std::regex rtmpRegex(R"(rtmp://([^:/]+)(?::(\d+))?/([^/]+)/([^/]+))");

  std::smatch match;
  if (!std::regex_match(url, match, rtmpRegex)) {
    throw std::invalid_argument("[RtmpConnection:ParseRtmpUrl] Invalid RTMP URL: " + url);
  }

  RtmpInfo info;
  info.host = match[1];
  if (match[2].matched) {
    info.port = match[2];
  }
  info.app_name = match[3];
  info.stream_key = match[4];
  return info;
}