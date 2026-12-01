#pragma once

#include "picker_web_console_node_internal.hpp"

namespace picker_studio::web_detail
{
class WebConsoleServer
{
public:
  using CommandHandler = std::function<Json(const std::string &, const Json &)>;
  using SnapshotProvider = std::function<WebSnapshot()>;
  using LogBatchProvider = std::function<RosLogBatch(uint64_t)>;
  using DisconnectHandler = std::function<void(const std::string &)>;

  virtual ~WebConsoleServer() = default;
  virtual void start() = 0;
  virtual void stop() = 0;
};

std::shared_ptr<WebConsoleServer> createWebConsoleServer(
  const std::string & address, uint16_t port, std::string token, std::string index_path,
  WebConsoleServer::SnapshotProvider snapshot_provider,
  WebConsoleServer::LogBatchProvider log_batch_provider,
  WebConsoleServer::CommandHandler command_handler,
  WebConsoleServer::DisconnectHandler disconnect_handler);
}  // namespace picker_studio::web_detail
