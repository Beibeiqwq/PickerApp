#pragma once

#include <functional>
#include <string>
#include <unordered_map>

#include <QObject>
#include <QStringList>

#include "picker_studio/model/control_center_model.hpp"

class QProcess;

namespace picker_studio
{

enum class ManagedProcessState
{
  Stopped,
  Starting,
  Running,
  Stopping,
};

class ManagedProcessService : public QObject
{
public:
  explicit ManagedProcessService(std::string workspace_root, QObject * parent = nullptr);
  ~ManagedProcessService() override;

  bool start(const ControlEntry & entry, std::string & error, bool separate_terminal = false);
  void stop(const std::string & entry_id);
  void stopAll();
  ManagedProcessState state(const std::string & entry_id) const;
  bool anyRunning() const;

  std::function<void(const std::string &, const QString &)> log_callback;
  std::function<void(const std::string &, ManagedProcessState)> state_callback;

private:
  struct ProcessRecord
  {
    QProcess * process{nullptr};
    qint64 process_group_id{0};
    ManagedProcessState state{ManagedProcessState::Stopped};
    std::string conflict_group;
  };

  void setState(const std::string & id, ManagedProcessState state);
  void appendOutput(const std::string & id);
  bool startInTerminal(const ControlEntry & entry, const QStringList & command, std::string & error);
  static bool signalGroup(qint64 process_group_id, int signal);

  std::string workspace_root_;
  std::unordered_map<std::string, ProcessRecord> records_;
};

}  // namespace picker_studio
