#include "picker_web_console_server.hpp"

#include <filesystem>
#include <fstream>

namespace picker_studio::web_detail
{
namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
namespace websocket = beast::websocket;
using tcp = asio::ip::tcp;

namespace
{
class WebSocketSession : public std::enable_shared_from_this<WebSocketSession>
{
public:
  using CommandHandler = std::function<Json(const std::string &, const Json &)>;
  using DisconnectHandler = std::function<void(const std::string &)>;
  using SnapshotProvider = std::function<WebSnapshot()>;
  using LogBatchProvider = std::function<RosLogBatch(uint64_t)>;

  WebSocketSession(tcp::socket socket, std::string token,
                   CommandHandler command_handler, DisconnectHandler disconnect_handler,
                   SnapshotProvider snapshot_provider, LogBatchProvider log_batch_provider)
  : ws_(std::move(socket)), token_(std::move(token)),
    command_handler_(std::move(command_handler)),
    disconnect_handler_(std::move(disconnect_handler)),
    snapshot_provider_(std::move(snapshot_provider)),
    log_batch_provider_(std::move(log_batch_provider))
  {
    static std::atomic<uint64_t> next_id{1};
    id_ = "web-" + std::to_string(next_id.fetch_add(1));
  }

  void run(http::request<http::string_body> request)
  {
    beast::error_code error;
    ws_.set_option(websocket::stream_base::timeout::suggested(beast::role_type::server));
    ws_.read_message_max(32 * 1024 * 1024);
    ws_.accept(request, error);
    if (error) return;
    while (true) {
      beast::flat_buffer buffer;
      beast::error_code read_error;
      ws_.read(buffer, read_error);
      if (read_error) break;
      if (!ws_.got_text()) continue;
      Json request_id;
      try {
        const auto message = Json::parse(beast::buffers_to_string(buffer.data()));
        if (!authenticated_) {
          if (message.value("t", "") != "auth" || message.value("token", "") != token_) {
            sendText(Json{{"t", "auth"}, {"ok", false}, {"message", "Token 无效"}}.dump());
            break;
          }
          sendText(Json{{"t", "auth"}, {"ok", true}, {"client", id_}}.dump());
          authenticated_ = true;
          sendSnapshot(true, true, true);
          sendInitialRosLogs();
          continue;
        }
        if (message.value("t", "") == "ping") continue;
        if (message.contains("request_id") && message["request_id"].is_string()) {
          request_id = message["request_id"];
        }
        auto result = command_handler_(id_, message);
        if (!result.is_null()) {
          if (!request_id.is_null()) result["request_id"] = request_id;
          sendText(result.dump());
        }
      } catch (const std::exception & ex) {
        Json result{{"t", "error"}, {"ok", false}, {"message", ex.what()}};
        if (!request_id.is_null()) result["request_id"] = request_id;
        sendText(result.dump());
      }
    }
    if (authenticated_) disconnect_handler_(id_);
    beast::error_code ignored;
    ws_.next_layer().shutdown(tcp::socket::shutdown_both, ignored);
    ws_.next_layer().close(ignored);
  }

  bool authenticated() const { return authenticated_; }
  bool logSyncComplete() const { return log_sync_complete_; }
  uint64_t lastMapRevision() const { return last_map_revision_; }
  uint64_t lastRouteMapRevision() const { return last_route_map_revision_; }
  uint64_t lastExtraRevision() const { return last_extra_revision_; }

  void sendSnapshot(bool include_map, bool include_extra = false, bool include_route_map = false)
  {
    const auto snapshot = snapshot_provider_();
    sendSnapshot(snapshot, include_map, include_extra, include_route_map);
  }

  void sendSnapshot(const WebSnapshot & snapshot, bool include_map,
                    bool include_extra = false, bool include_route_map = false)
  {
    sendText(snapshot.state.dump());
    sendBinary(snapshot.scan_frame);
    if (include_extra) {
      for (const auto & frame : snapshot.extra_frames) sendBinary(frame);
      last_extra_revision_ = snapshot.extra_revision;
    }
    if (include_map && !snapshot.map_frame.empty()) {
      if (sendBinary(snapshot.map_frame)) last_map_revision_ = snapshot.map_revision;
    }
    if (include_route_map && !snapshot.route_map_frame.empty()) {
      if (sendBinary(snapshot.route_map_frame)) last_route_map_revision_ = snapshot.route_map_revision;
    }
  }

  void sendInitialRosLogs()
  {
    std::lock_guard<std::mutex> lock(log_send_mutex_);
    // Each entry fits in a batch, so at most one batch per retained entry is
    // needed for initial synchronization. New entries are handled by logLoop.
    for (size_t batch_index = 0; batch_index < RosLogBuffer::kMaxEntries; ++batch_index) {
      const auto batch = log_batch_provider_(last_log_sequence_);
      if (!batch.should_send) break;
      sendText(batch.message.dump());
      last_log_sequence_ = batch.next_sequence;
    }
    log_sync_complete_ = true;
  }

  void sendPendingRosLogs()
  {
    std::lock_guard<std::mutex> lock(log_send_mutex_);
    const auto batch = log_batch_provider_(last_log_sequence_);
    if (!batch.should_send) return;
    sendText(batch.message.dump());
    last_log_sequence_ = batch.next_sequence;
  }

  void close()
  {
    beast::error_code ignored;
    ws_.next_layer().cancel(ignored);
    ws_.next_layer().close(ignored);
  }

private:
  void sendText(const std::string & data)
  {
    std::lock_guard<std::mutex> lock(write_mutex_);
    if (!ws_.is_open()) return;
    ws_.text(true);
    beast::error_code error;
    ws_.write(asio::buffer(data), error);
    if (error) close();
  }

  bool sendBinary(const std::vector<uint8_t> & data)
  {
    if (data.empty()) return false;
    std::lock_guard<std::mutex> lock(write_mutex_);
    if (!ws_.is_open()) return false;
    ws_.binary(true);
    beast::error_code error;
    ws_.write(asio::buffer(data), error);
    if (error) {
      close();
      return false;
    }
    return true;
  }

  websocket::stream<tcp::socket> ws_;
  std::string token_;
  std::string id_;
  CommandHandler command_handler_;
  DisconnectHandler disconnect_handler_;
  SnapshotProvider snapshot_provider_;
  LogBatchProvider log_batch_provider_;
  std::mutex write_mutex_;
  std::mutex log_send_mutex_;
  std::atomic_bool authenticated_{false};
  std::atomic_bool log_sync_complete_{false};
  std::atomic<uint64_t> last_map_revision_{0};
  std::atomic<uint64_t> last_route_map_revision_{0};
  std::atomic<uint64_t> last_extra_revision_{0};
  uint64_t last_log_sequence_{0};
};

class WebConsoleServerImpl : public WebConsoleServer
{
public:
  using CommandHandler = WebSocketSession::CommandHandler;
  using SnapshotProvider = WebSocketSession::SnapshotProvider;
  using LogBatchProvider = WebSocketSession::LogBatchProvider;
  using DisconnectHandler = WebSocketSession::DisconnectHandler;

  WebConsoleServerImpl(const std::string & address, uint16_t port, std::string token,
                   std::string index_path, SnapshotProvider snapshot_provider,
                   LogBatchProvider log_batch_provider, CommandHandler command_handler,
                   DisconnectHandler disconnect_handler)
  : acceptor_(ioc_), token_(std::move(token)), index_path_(std::move(index_path)),
    snapshot_provider_(std::move(snapshot_provider)),
    log_batch_provider_(std::move(log_batch_provider)),
    command_handler_(std::move(command_handler)),
    disconnect_handler_(std::move(disconnect_handler))
  {
    const auto ip = asio::ip::make_address(address);
    if (!ip.is_loopback()) {
      throw std::invalid_argument(
        "Web 控制台仅允许回环监听，请使用带 TLS 的反向代理提供 HTTPS/WSS");
    }
    tcp::endpoint endpoint(ip, port);
    acceptor_.open(endpoint.protocol());
    acceptor_.set_option(asio::socket_base::reuse_address(true));
    acceptor_.bind(endpoint);
    acceptor_.listen(asio::socket_base::max_listen_connections);
    acceptor_.non_blocking(true);
  }

  void start() override
  {
    running_.store(true);
    accept_thread_ = std::thread([this]() { acceptLoop(); });
    broadcast_thread_ = std::thread([this]() { broadcastLoop(); });
    log_thread_ = std::thread([this]() { logLoop(); });
  }

  void stop() override
  {
    if (!running_.exchange(false)) return;
    beast::error_code ignored;
    acceptor_.close(ignored);
    {
      std::lock_guard<std::mutex> lock(sessions_mutex_);
      for (const auto & weak : sessions_) {
        if (auto session = weak.lock()) session->close();
      }
      sessions_.clear();
    }
    if (accept_thread_.joinable()) accept_thread_.join();
    if (broadcast_thread_.joinable()) broadcast_thread_.join();
    if (log_thread_.joinable()) log_thread_.join();
  }

  ~WebConsoleServerImpl() { stop(); }

private:
  void acceptLoop()
  {
    while (running_.load()) {
      beast::error_code error;
      tcp::socket socket(ioc_);
      acceptor_.accept(socket, error);
      if (error) {
        if (running_.load()) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        continue;
      }
      std::thread([this, socket = std::move(socket)]() mutable {
        handleConnection(std::move(socket));
      }).detach();
    }
  }

  void handleConnection(tcp::socket socket)
  {
    beast::error_code error;
    beast::flat_buffer buffer;
    http::request<http::string_body> request;
    http::read(socket, buffer, request, error);
    if (error) return;
    if (websocket::is_upgrade(request) && request.target() == "/ws") {
      auto session = std::make_shared<WebSocketSession>(
        std::move(socket), token_, command_handler_, disconnect_handler_, snapshot_provider_,
        log_batch_provider_);
      {
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
          [](const auto & item) { return item.expired(); }), sessions_.end());
        sessions_.push_back(session);
      }
      session->run(std::move(request));
      return;
    }
    handleHttp(std::move(socket), request);
  }

  void handleHttp(tcp::socket socket, const http::request<http::string_body> & request)
  {
    http::response<http::string_body> response;
    response.version(request.version());
    response.keep_alive(false);
    response.set(http::field::server, "picker_web_console");
    const std::string request_target(request.target());
    const auto query_start = request_target.find('?');
    const std::string request_path = request_target.substr(0, query_start);
    if (request.method() == http::verb::get &&
      (request_path == "/" || request_path == "/index.html"))
    {
      std::ifstream file(index_path_, std::ios::binary);
      if (file) {
        response.result(http::status::ok);
        response.set(http::field::content_type, "text/html; charset=utf-8");
        response.set(http::field::cache_control, "no-store, no-cache, must-revalidate, max-age=0");
        response.body().assign(std::istreambuf_iterator<char>(file), {});
      } else {
        response.result(http::status::not_found);
        response.body() = "Web console page not found";
      }
    } else if (request.method() == http::verb::get &&
      (request_path == "/ros_logs.js" || request_path == "/robot_monitor.js" ||
      request_path == "/studio_access.js")) {
      const auto script_path = std::filesystem::path(index_path_).parent_path() / request_path.substr(1);
      std::ifstream file(script_path, std::ios::binary);
      if (file) {
        response.result(http::status::ok);
        response.set(http::field::content_type, "application/javascript; charset=utf-8");
        response.set(http::field::cache_control, "no-store, no-cache, must-revalidate, max-age=0");
        response.body().assign(std::istreambuf_iterator<char>(file), {});
      } else {
        response.result(http::status::not_found);
        response.body() = "Web console script not found";
      }
    } else {
      response.result(http::status::not_found);
      response.body() = "404";
    }
    response.prepare_payload();
    beast::error_code ignored;
    http::write(socket, response, ignored);
    socket.shutdown(tcp::socket::shutdown_send, ignored);
  }

  void broadcastLoop()
  {
    uint64_t last_extra_revision = 0;
    while (running_.load()) {
      const auto snapshot = snapshot_provider_();
      std::lock_guard<std::mutex> lock(sessions_mutex_);
      sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
        [](const auto & item) { return item.expired(); }), sessions_.end());
      for (const auto & weak : sessions_) {
        if (auto session = weak.lock(); session && session->authenticated()) {
          // The snapshot is shared by all clients in this broadcast cycle. Building it
          // once avoids repeating TF lookups, JSON serialization inputs and scan packing.
          session->sendSnapshot(snapshot, false, false);
          if (session->lastMapRevision() != snapshot.map_revision && !snapshot.map_frame.empty())
          {
            // A newly connected page receives the current map even if no later map update occurs.
            session->sendSnapshot(snapshot, true);
          }
          if (session->lastRouteMapRevision() != snapshot.route_map_revision &&
            !snapshot.route_map_frame.empty())
          {
            session->sendSnapshot(snapshot, false, false, true);
          }
          if (snapshot.extra_revision != last_extra_revision &&
            session->lastExtraRevision() != snapshot.extra_revision && !snapshot.extra_frames.empty())
          {
            session->sendSnapshot(snapshot, false, true);
          }
        }
      }
      last_extra_revision = snapshot.extra_revision;
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
  }

  void logLoop()
  {
    while (running_.load()) {
      {
        std::lock_guard<std::mutex> lock(sessions_mutex_);
        sessions_.erase(std::remove_if(sessions_.begin(), sessions_.end(),
          [](const auto & item) { return item.expired(); }), sessions_.end());
        for (const auto & weak : sessions_) {
          if (auto session = weak.lock(); session && session->authenticated() &&
            session->logSyncComplete())
          {
            session->sendPendingRosLogs();
          }
        }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
  }

  asio::io_context ioc_{1};
  tcp::acceptor acceptor_;
  std::string token_;
  std::string index_path_;
  SnapshotProvider snapshot_provider_;
  LogBatchProvider log_batch_provider_;
  CommandHandler command_handler_;
  DisconnectHandler disconnect_handler_;
  std::atomic_bool running_{false};
  std::thread accept_thread_;
  std::thread broadcast_thread_;
  std::thread log_thread_;
  std::mutex sessions_mutex_;
  std::vector<std::weak_ptr<WebSocketSession>> sessions_;
};


}  // namespace

std::shared_ptr<WebConsoleServer> createWebConsoleServer(
  const std::string & address, uint16_t port, std::string token, std::string index_path,
  WebConsoleServer::SnapshotProvider snapshot_provider,
  WebConsoleServer::LogBatchProvider log_batch_provider,
  WebConsoleServer::CommandHandler command_handler,
  WebConsoleServer::DisconnectHandler disconnect_handler)
{
  return std::make_shared<WebConsoleServerImpl>(address, port, std::move(token),
    std::move(index_path), std::move(snapshot_provider), std::move(log_batch_provider),
    std::move(command_handler), std::move(disconnect_handler));
}
}  // namespace picker_studio::web_detail
