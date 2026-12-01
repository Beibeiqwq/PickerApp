#include "picker_studio/service/managed_process_service.hpp"

#include <signal.h>
#include <sys/types.h>

#include <cctype>
#include <filesystem>

#include <QProcess>
#include <QStandardPaths>
#include <QTimer>

namespace picker_studio
{

namespace
{
bool groupsConflict(const std::string & lhs, const std::string & rhs)
{
  if (lhs.empty() || rhs.empty()) return false;
  std::size_t begin = 0;
  while (begin <= lhs.size()) {
    const auto end = lhs.find(',', begin);
    const auto token = lhs.substr(begin, end == std::string::npos ? end : end - begin);
    std::size_t other_begin = 0;
    while (other_begin <= rhs.size()) {
      const auto other_end = rhs.find(',', other_begin);
      if (token == rhs.substr(
          other_begin, other_end == std::string::npos ? other_end : other_end - other_begin)) return true;
      if (other_end == std::string::npos) break;
      other_begin = other_end + 1U;
    }
    if (end == std::string::npos) break;
    begin = end + 1U;
  }
  return false;
}

bool safeToken(const std::string & value, const bool allow_dot)
{
  if (value.empty() || value.size() > 128U) return false;
  for (const auto character : value) {
    if (std::isalnum(static_cast<unsigned char>(character)) || character == '_' ||
      (allow_dot && (character == '.' || character == '-'))) continue;
    return false;
  }
  return true;
}

bool safeWorkspaceScript(
  const std::string & workspace_root, const ControlEntryKind kind, const std::string & script)
{
  const std::filesystem::path relative(script);
  if (!isApprovedControlScript(kind, script)) return false;
  std::error_code error;
  const auto root = std::filesystem::weakly_canonical(workspace_root, error);
  const auto path = std::filesystem::weakly_canonical(root / relative, error);
  if (error || !std::filesystem::is_regular_file(path, error)) return false;
  const auto root_text = root.generic_string() + "/";
  return path.generic_string().compare(0, root_text.size(), root_text) == 0;
}
}  // namespace

ManagedProcessService::ManagedProcessService(std::string workspace_root, QObject * parent)
: QObject(parent), workspace_root_(std::move(workspace_root))
{
}

ManagedProcessService::~ManagedProcessService()
{
  stopAll();
  for (auto & pair : records_) {
    if (pair.second.process && pair.second.process->state() != QProcess::NotRunning) {
      pair.second.process->kill();
      pair.second.process->waitForFinished(1000);
    }
  }
}

bool ManagedProcessService::start(
  const ControlEntry & entry, std::string & error, const bool separate_terminal)
{
  if (!entry.enabled || entry.risk == ControlRisk::Disabled) {
    error = "该入口已禁用，仅供查看";
    return false;
  }
  if (entry.kind == ControlEntryKind::RosLaunch &&
    (!safeToken(entry.package, false) || !safeToken(entry.executable, true)))
  {
    error = "ROS launch 包名或入口名无效";
    return false;
  }
  if ((entry.kind == ControlEntryKind::Script || entry.kind == ControlEntryKind::BuildScript ||
    entry.kind == ControlEntryKind::Tool) &&
    !safeWorkspaceScript(workspace_root_, entry.kind, entry.script))
  {
    error = "启动脚本不在固定白名单中";
    return false;
  }
  if (entry.kind == ControlEntryKind::PackageBuild && !safeToken(entry.package, false)) {
    error = "功能包名无效";
    return false;
  }
  if (entry.arguments.size() > 32U) {
    error = "启动参数数量超过限制";
    return false;
  }
  for (const auto & argument : entry.arguments) {
    if (argument.empty() || argument.size() > 256U || argument.find('\0') != std::string::npos) {
      error = "启动参数无效或过长";
      return false;
    }
  }
  auto & record = records_[entry.id];
  if (record.process && record.process->state() != QProcess::NotRunning) {
    error = "入口已经运行";
    return false;
  }
  if (!entry.conflict_group.empty()) {
    for (const auto & pair : records_) {
      if (pair.first != entry.id && pair.second.state != ManagedProcessState::Stopped &&
        groupsConflict(entry.conflict_group, pair.second.conflict_group))
      {
        error = "存在其他受管入口正在运行，请先停止后再启动";
        return false;
      }
    }
  }
  record.conflict_group = entry.conflict_group;

  if (!record.process) {
    record.process = new QProcess(this);
    record.process->setProcessChannelMode(QProcess::MergedChannels);
    connect(record.process, &QProcess::readyReadStandardOutput, this,
      [this, id = entry.id]() { appendOutput(id); });
    connect(record.process, &QProcess::started, this, [this, id = entry.id]() {
      auto & current = records_.at(id);
      current.process_group_id = current.process->processId();
      setState(id, ManagedProcessState::Running);
    });
    connect(record.process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
      [this, id = entry.id](int exit_code, QProcess::ExitStatus) {
        if (log_callback) log_callback(id, QString("进程退出，退出码 %1").arg(exit_code));
        records_.at(id).process_group_id = 0;
        setState(id, ManagedProcessState::Stopped);
      });
    connect(record.process, &QProcess::errorOccurred, this,
      [this, id = entry.id](QProcess::ProcessError) {
        if (log_callback) log_callback(id, records_.at(id).process->errorString());
      });
  }

  QStringList arguments;
  if (entry.kind == ControlEntryKind::RosLaunch) {
    arguments << "ros2" << "launch" << QString::fromStdString(entry.package)
              << QString::fromStdString(entry.executable);
    for (const auto & argument : entry.arguments) arguments << QString::fromStdString(argument);
  } else if (entry.kind == ControlEntryKind::PackageBuild) {
    arguments << "colcon" << "build" << "--packages-select"
              << QString::fromStdString(entry.package);
  } else {
    const bool python = entry.script.size() >= 3U &&
      entry.script.compare(entry.script.size() - 3U, 3U, ".py") == 0;
    arguments << (python ? "python3" : "bash")
              << QString::fromStdString(workspace_root_ + "/" + entry.script);
    for (const auto & argument : entry.arguments) arguments << QString::fromStdString(argument);
  }
  const bool workspace_command = entry.kind == ControlEntryKind::RosLaunch ||
    entry.kind == ControlEntryKind::PackageBuild;
  const std::string working_directory = workspace_command ? workspace_root_ :
    std::filesystem::path(workspace_root_ + "/" + entry.script).parent_path().string();
  record.process->setWorkingDirectory(QString::fromStdString(working_directory));
  setState(entry.id, ManagedProcessState::Starting);
  if (log_callback) log_callback(entry.id, QString::fromStdString(entry.commandText(workspace_root_)));
  if (separate_terminal) {
    if (!startInTerminal(entry, arguments, error)) {
      setState(entry.id, ManagedProcessState::Stopped);
      return false;
    }
  } else {
    record.process->start("/usr/bin/setsid", arguments);
  }
  return true;
}

bool ManagedProcessService::startInTerminal(
  const ControlEntry & entry, const QStringList & command, std::string & error)
{
  QString terminal;
  QStringList terminal_arguments;
  const auto xterm = QStandardPaths::findExecutable("xterm");
  const auto gnome_terminal = QStandardPaths::findExecutable("gnome-terminal");
  if (!xterm.isEmpty()) {
    terminal = xterm;
    terminal_arguments << "-T" << QString("Picker - %1").arg(QString::fromStdString(entry.title))
                       << "-e";
  } else if (!gnome_terminal.isEmpty()) {
    terminal = gnome_terminal;
    terminal_arguments << "--wait" << "--";
  } else {
    error = "未找到可用终端程序（xterm 或 gnome-terminal），已取消独立终端启动";
    return false;
  }

  terminal_arguments << command;
  auto & record = records_.at(entry.id);
  record.process->start("/usr/bin/setsid", QStringList{terminal} + terminal_arguments);
  if (!record.process->waitForStarted(1000)) {
    error = "独立终端启动失败: " + record.process->errorString().toStdString();
    return false;
  }
  if (log_callback) {
    log_callback(entry.id, QString("已打开独立终端（%1）").arg(terminal));
  }
  return true;
}

void ManagedProcessService::stop(const std::string & entry_id)
{
  const auto found = records_.find(entry_id);
  if (found == records_.end() || !found->second.process ||
    found->second.process->state() == QProcess::NotRunning) return;
  auto & record = found->second;
  setState(entry_id, ManagedProcessState::Stopping);
  if (!signalGroup(record.process_group_id, SIGINT)) record.process->terminate();
  QTimer::singleShot(3000, this, [this, entry_id]() {
    auto found = records_.find(entry_id);
    if (found == records_.end() || found->second.state == ManagedProcessState::Stopped) return;
    signalGroup(found->second.process_group_id, SIGTERM);
  });
  QTimer::singleShot(6000, this, [this, entry_id]() {
    auto found = records_.find(entry_id);
    if (found == records_.end() || found->second.state == ManagedProcessState::Stopped) return;
    if (!signalGroup(found->second.process_group_id, SIGKILL)) found->second.process->kill();
  });
}

void ManagedProcessService::stopAll()
{
  for (const auto & pair : records_) stop(pair.first);
}

ManagedProcessState ManagedProcessService::state(const std::string & entry_id) const
{
  const auto found = records_.find(entry_id);
  return found == records_.end() ? ManagedProcessState::Stopped : found->second.state;
}

bool ManagedProcessService::anyRunning() const
{
  for (const auto & pair : records_) {
    if (pair.second.state != ManagedProcessState::Stopped) return true;
  }
  return false;
}

void ManagedProcessService::setState(const std::string & id, const ManagedProcessState state)
{
  records_[id].state = state;
  if (state_callback) state_callback(id, state);
}

void ManagedProcessService::appendOutput(const std::string & id)
{
  const QString output = QString::fromLocal8Bit(records_.at(id).process->readAllStandardOutput()).trimmed();
  if (!output.isEmpty() && log_callback) log_callback(id, output);
}

bool ManagedProcessService::signalGroup(const qint64 process_group_id, const int signal)
{
  return process_group_id > 0 && ::kill(-static_cast<pid_t>(process_group_id), signal) == 0;
}

}  // namespace picker_studio
