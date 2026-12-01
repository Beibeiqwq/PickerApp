#include <cstdlib>
#include <atomic>
#include <cstdio>
#include <cctype>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <stdexcept>
#include <sys/stat.h>

#include <boost/asio.hpp>
#include <boost/beast/core.hpp>
#include <boost/beast/http.hpp>
#include <boost/beast/version.hpp>

#include <rclcpp/rclcpp.hpp>

#include "picker_studio/service/warehouse_api.hpp"
#include "picker_studio/service/project_paths.hpp"

namespace picker_studio
{
namespace
{

namespace asio = boost::asio;
namespace beast = boost::beast;
namespace http = beast::http;
using tcp = asio::ip::tcp;

std::string loadSecret(const char * value_env, const char * file_env, const char * name)
{
  const char * file_path = std::getenv(file_env);
  if (file_path && *file_path) {
    struct stat file_stat{};
    if (stat(file_path, &file_stat) != 0 || !S_ISREG(file_stat.st_mode) ||
      (file_stat.st_mode & 0777) != 0600)
    {
      throw std::invalid_argument(std::string(name) + " 密钥文件必须是权限为 0600 的普通文件");
    }
    std::ifstream file(file_path);
    if (!file) throw std::invalid_argument(std::string(name) + " 密钥文件无法读取");
    std::string value((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    if (value.empty()) throw std::invalid_argument(std::string(name) + " 密钥不能为空");
    return value;
  }

  const char * value = std::getenv(value_env);
  if (!value || *value == '\0') {
    throw std::invalid_argument(
      std::string(name) + " 未配置，请设置 " + file_env + " 或受限环境变量 " + value_env);
  }
  std::string secret(value);
  while (!secret.empty() && std::isspace(static_cast<unsigned char>(secret.back()))) secret.pop_back();
  if (secret.empty()) throw std::invalid_argument(std::string(name) + " 密钥不能为空");
  return secret;
}

class WarehouseApiNode : public rclcpp::Node
{
public:
  WarehouseApiNode()
  : Node("picker_warehouse_api"), api_(declare_parameter<std::string>(
      "workspace_root", ProjectPaths::workspaceRoot().string()))
  {
    bind_address_ = declare_parameter<std::string>("api_bind_address", "127.0.0.1");
    port_ = declare_parameter<int>("api_port", 18080);
    api_token_ = loadSecret("PICKER_API_TOKEN", "PICKER_API_TOKEN_FILE", "api_token");
    api_allowed_origin_ = declare_parameter<std::string>(
      "api_allowed_origin", "http://127.0.0.1:8081");
    if (port_ < 1 || port_ > 65535) {
      throw std::invalid_argument("api_port 必须在 1~65535 之间");
    }
    const auto address = asio::ip::make_address(bind_address_);
    if (!address.is_loopback()) {
      throw std::invalid_argument(
        "仓库 API 仅允许回环监听，请使用带 TLS 的反向代理提供 HTTPS");
    }
    if (api_allowed_origin_.empty()) {
      throw std::invalid_argument("api_allowed_origin 不能为空");
    }
    server_thread_ = std::thread([this]() { serve(); });
    RCLCPP_INFO(
      get_logger(), "warehouse API listening on %s:%d, workspace=%s",
      bind_address_.c_str(), port_, api_.workspaceRoot().c_str());
  }

  ~WarehouseApiNode() override
  {
    stop_.store(true);
    if (acceptor_) {
      boost::system::error_code ignored;
      acceptor_->close(ignored);
    }
    if (server_thread_.joinable()) server_thread_.join();
  }

private:
  bool authorized(const http::request<http::string_body> & request) const
  {
    const auto authorization = request[http::field::authorization].to_string();
    return authorization == "Bearer " + api_token_;
  }

  void serve()
  {
    try {
      asio::io_context context(1);
      const auto address = asio::ip::make_address(bind_address_);
      acceptor_ = std::make_unique<tcp::acceptor>(context, tcp::endpoint(address, port_));
      while (!stop_.load()) {
        tcp::socket socket(context);
        boost::system::error_code error;
        acceptor_->accept(socket, error);
        if (error) {
          if (!stop_.load()) RCLCPP_WARN(get_logger(), "API accept failed: %s", error.message().c_str());
          continue;
        }
        handleConnection(std::move(socket));
      }
    } catch (const std::exception & ex) {
      RCLCPP_ERROR(get_logger(), "warehouse API stopped: %s", ex.what());
    }
  }

  void handleConnection(tcp::socket socket)
  {
    beast::flat_buffer buffer;
    http::request_parser<http::string_body> parser;
    parser.body_limit(2 * 1024 * 1024);
    boost::system::error_code error;
    http::read(socket, buffer, parser, error);
    if (error) return;
    const auto request = parser.release();

    http::response<http::string_body> response;
    const auto origin = request[http::field::origin].to_string();
    const bool origin_allowed = origin.empty() || origin == api_allowed_origin_;
    if (!origin_allowed) {
      response.result(http::status::forbidden);
      response.body() = R"({"success":false,"error":"Origin 不被允许"})";
    } else if (request.method() == http::verb::options) {
      response.result(http::status::no_content);
    } else if (!authorized(request)) {
      response.result(http::status::unauthorized);
      response.body() = R"({"success":false,"error":"未授权"})";
    } else {
      const auto result = api_.handle(
        request.method_string().to_string(), request.target().to_string(), request.body());
      response.result(static_cast<http::status>(result.status));
      response.body() = result.body.dump();
    }
    response.version(request.version());
    response.set(http::field::server, "picker_warehouse_api");
    response.set(http::field::content_type, "application/json; charset=utf-8");
    response.set(http::field::vary, "Origin");
    if (!origin.empty() && origin_allowed) {
      response.set(http::field::access_control_allow_origin, api_allowed_origin_);
    }
    response.set(http::field::access_control_allow_methods, "GET, PUT, POST, OPTIONS");
    response.set(http::field::access_control_allow_headers, "Content-Type, Authorization");
    response.keep_alive(false);
    response.prepare_payload();
    http::write(socket, response, error);
    socket.shutdown(tcp::socket::shutdown_send, error);
  }

  WarehouseApi api_;
  std::string bind_address_;
  std::string api_token_;
  std::string api_allowed_origin_;
  int port_{18080};
  std::atomic_bool stop_{false};
  std::unique_ptr<tcp::acceptor> acceptor_;
  std::thread server_thread_;
};

}  // namespace
}  // namespace picker_studio

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  try {
    rclcpp::spin(std::make_shared<picker_studio::WarehouseApiNode>());
  } catch (const std::exception & ex) {
    fprintf(stderr, "picker_warehouse_api_node: %s\n", ex.what());
  }
  rclcpp::shutdown();
  return 0;
}
