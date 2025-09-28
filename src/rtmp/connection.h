#pragma once

#include <boost/asio.hpp>
#include <boost/lockfree/queue.hpp>
#include <chrono>
#include <cstdint>
#include <memory>
#include <queue>
#include <random>
#include <regex>
#include <spdlog/spdlog.h>
#include <sstream>
#include <string>
#include <vector>

#include "amf.h"
#include "chunk_generator.h"
#include "socket/socket.h"
#include "socket/socket_provider.h"
#include "util/concurrentqueue.h"
#include "util/logger.h"

using FlvTag = std::vector<uint8_t>;

enum class RtmpConnectionStatus : uint8_t {
  Disconnected,       // 아직 연결되지 않음
  SocketConnecting,   // TCP 연결 수립 중
  HandshakeDone,      // 핸드셰이크 완료
  ConnectSent,        // 'connect' 메시지 보냄
  ConnectAckReceived, // '_result' for connect 수신
  CreateStreamSent,   // 'createStream' 메시지 보냄
  StreamCreated,      // streamId 생성됨 (서버로부터 _result 수신)
  PublishSent,        // 'publish' 메시지 보냄
  Publishing,         // 방송 중
  Playing,            // play 메시지를 보낸 뒤 스트림 수신 중 (subscriber 입장)
  Closing             // 종료 절차 중
};

struct RtmpInfo {
  std::string host;
  std::string port = "1935"; // default RTMP port
  std::string app_name;
  std::string stream_key;
};

struct RtmpChunkHeader {
  uint8_t fmt = 0;   // FMT (2bit)
  uint32_t csid = 0; // Chunk Stream ID (6~8bit)
  uint32_t timestamp = 0;
  uint32_t message_length = 0;
  uint8_t message_type_id = 0;
  uint32_t message_stream_id = 0;
  size_t header_length = 0;
};

struct IncompleteMessage {
  uint32_t expected_length = 0;
  uint32_t received = 0;
  uint8_t message_type_id = 0;
  uint32_t message_stream_id = 0;
  std::vector<uint8_t> buffer;
};

enum class HandshakePhase { ExpectingS0S1, ExpectingS2, Done };

class RtmpConnection /*: public std::enable_shared_from_this<RtmpConnection> */ {
public:
  void Connect();
  void DisConnect();
  void Listen();

  void SendChunks();
  void SendChunksDirectly(const std::vector<RtmpChunkBytes> &chunk);

  void PushSendChunks(std::vector<RtmpChunkBytes> chunks);

  // bool ReadNextChunk(RtmpChunk &outChunk);
  void HandleAmfCommand(const RtmpChunk &chunk);

  RtmpConnection(IOContextManager &provider, const std::string &rtmp_url);

  ~RtmpConnection(){};

private:
  RtmpInfo ParseRtmpUrl(const std::string &url);

  void HandleHandshake(const std::vector<uint8_t> &msg);
  void SendSetChunkSize(uint32_t chunk_size);
  void SendConnectMsg();
  void SendAcknowledgement(uint32_t totalReceived);
  void SendCreateStream();
  void SendPublish();
  void SendCloseStream();
  std::vector<uint8_t> CreateC0C1();
  std::vector<uint8_t> CreateC2(const std::vector<uint8_t> &s1);

  void PushRecvChunk(std::shared_ptr<std::vector<uint8_t>> chunk);
  // raw_recv_buffer_에서 RTMP 청크를 추출하고 recv_queue_에 푸시
  void ExtractAndProcessRtmpChunks();
  // recv_queue_에 있는 개별 청크를 메시지로 조립하고 처리
  void ProcessChunks();

  bool ParseChunkHeader(const std::vector<uint8_t> &chunk, RtmpChunkHeader &out);
  void HandleRtmpMessage(const IncompleteMessage &chunk);
  void SendRaw(const std::vector<uint8_t> &data);
  double NextTransactionId() { return static_cast<double>(++transaction_id_); };

  void HandleSetChunkSize(const std::vector<uint8_t> &payload);
  void HandleAcknowledgement(const std::vector<uint8_t> &payload);
  void HandleWindowAcknowLedgementSize(const std::vector<uint8_t> &payload);
  void HandlePeerBandwidth(const std::vector<uint8_t> &payload);
  void HandleUserControl(const std::vector<uint8_t> &payload);
  void HandleAudio(const std::vector<uint8_t> &payload);
  void HandleVideo(const std::vector<uint8_t> &payload);
  void HandleDataMessage(const std::vector<uint8_t> &payload);
  void HandleCommandMessage(const std::vector<uint8_t> &payload);

  void HandleResult(const std::vector<uint8_t> &payload, size_t offset, int txid);
  void HandleOnStatus(const std::vector<uint8_t> &payload, size_t offset);
  void HandleOnBWDone();

  std::shared_ptr<TcpSocket> socket_;
  boost::asio::io_context &io_context_;

  uint32_t chunk_size_;
  ConcurrentQueue<std::shared_ptr<RtmpChunkBytes>> send_queue_;
  bool socket_connected_;
  RtmpConnectionStatus status_;

  std::vector<uint8_t> recv_buffer_;
  // --- 핵심 추가/변경 멤버 변수 ---
  std::vector<uint8_t> raw_recv_buffer_; // TCP로부터 수신된 raw 바이트 누적 버퍼
  uint32_t current_chunk_size_ = 128;    // RTMP_CHUNK_SIZE_DEFAULT; // 현재 연결의 RTMP 청크 사이즈

  std::unordered_map<uint32_t, IncompleteMessage> incomplete_messages_;
  ConcurrentQueue<std::shared_ptr<std::vector<uint8_t>>> recv_queue_;

  std::vector<uint8_t> handshake_buffer_;
  HandshakePhase handshake_phase_;

  RtmpInfo rtmp_info_;
  std::string host_;
  std::string port_;
  std::string app_name_;
  std::string stream_key_; // stream_name

  std::map<double, std::function<void(const Amf::Object &)>> pending_requests_;
  uint32_t transaction_id_ = 0;
  uint32_t stream_id_;

  Logger logger_;
};
