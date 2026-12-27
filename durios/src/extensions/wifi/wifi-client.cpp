#include "wifi-client.hpp"
#include <qcoreapplication.h>
#include <qpointer.h>
#include <qprocess.h>
#include <qtimer.h>

namespace wifi {

static constexpr const int COMMAND_TIMEOUT_MS = 30000;

void Client::run(const QString &program, const QStringList &args, const Callback<QString> &fn) const {
  auto process = new QProcess(QCoreApplication::instance());
  auto env = QProcessEnvironment::systemEnvironment();
  QPointer<QObject> owner = m_owner;

  auto finish = [process, owner, fn](const Result<QString> &result) {
    process->disconnect();
    process->deleteLater();
    if (owner) fn(result);
  };

  env.insert("LC_ALL", "C.UTF-8"); // output is parsed
  process->setProcessEnvironment(env);
  process->setStandardInputFile(QProcess::nullDevice());

  QObject::connect(process, &QProcess::errorOccurred, process, [=](QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) {
      finish(std::unexpected(QString("%1 could not be started. Is it installed?").arg(program)));
    }
  });

  QObject::connect(process, &QProcess::finished, process, [=](int exitCode, QProcess::ExitStatus status) {
    const auto output = QString::fromUtf8(process->readAllStandardOutput());

    if (status == QProcess::NormalExit && exitCode == 0) return finish(output);

    auto message = stripAnsi(QString::fromUtf8(process->readAllStandardError())).trimmed();
    if (message.isEmpty()) message = stripAnsi(output).trimmed();
    if (message.isEmpty()) message = QString("%1 failed with exit code %2").arg(program).arg(exitCode);
    finish(std::unexpected(message));
  });

  QTimer::singleShot(COMMAND_TIMEOUT_MS, process, [=]() {
    process->disconnect();
    process->kill();
    finish(std::unexpected(QString("%1 timed out").arg(program)));
  });

  process->start(program, args);
}

class NmcliClient : public Client {
public:
  explicit NmcliClient(QObject *owner) : Client(owner) {}

  void setPowered(bool value, const Callback<void> &fn) override {
    nmcli({"radio", "wifi", value ? "on" : "off"}, discardOutput(fn));
  }

  void scan(const Callback<std::vector<Network>> &fn) override {
    nmcli({"-t", "-e", "yes", "-f", "IN-USE,BSSID,SSID,MODE,CHAN,RATE,SIGNAL,SECURITY", "device", "wifi",
           "list", "--rescan", "yes"},
          [fn](const Result<QString> &result) { fn(result.transform(parseNmcliNetworks)); });
  }

  void savedNetworks(const Callback<std::vector<SavedNetwork>> &fn) override {
    nmcli({"-t", "-e", "yes", "-f", "NAME,UUID,TYPE,DEVICE,STATE,TIMESTAMP", "connection", "show"},
          [fn](const Result<QString> &result) { fn(result.transform(parseNmcliConnections)); });
  }

  // shortcut: the password is visible in the process list while nmcli runs, talk to NetworkManager over D-Bus
  // if other users of the machine are not trusted
  void connectTo(const Network &network, const Credentials &credentials, const Callback<void> &fn) override {
    QStringList args{"device", "wifi", "connect", network.ssid};
    if (!credentials.password.isEmpty()) args << "password" << credentials.password;
    nmcli(args, discardOutput(fn));
  }

  void connectToSaved(const SavedNetwork &network, const Callback<void> &fn) override {
    nmcli({"connection", "up", "uuid", network.uuid}, discardOutput(fn));
  }

  void disconnect(const Callback<void> &fn) override {
    nmcli({"-t", "-e", "yes", "-f", "DEVICE,TYPE", "device", "status"},
          [this, fn](const Result<QString> &result) {
            if (!result) return fn(std::unexpected(result.error()));

            const auto device = parseNmcliWifiDevice(*result);

            if (device.isEmpty()) return fn(std::unexpected("No Wi-Fi device found"));
            nmcli({"device", "disconnect", device}, discardOutput(fn));
          });
  }

  void forget(const SavedNetwork &network, const Callback<void> &fn) override {
    nmcli({"connection", "delete", "uuid", network.uuid}, discardOutput(fn));
  }

private:
  void nmcli(const QStringList &args, const Callback<QString> &fn) const { run("nmcli", args, fn); }
};

class IwctlClient : public Client {
public:
  explicit IwctlClient(QObject *owner) : Client(owner) {}

  bool isIwd() const override { return true; }

  void setPowered(bool value, const Callback<void> &fn) override {
    withDevice<void>(fn, [=, this](const QString &device) {
      iwctl({"device", device, "set-property", "Powered", value ? "on" : "off"}, discardOutput(fn));
    });
  }

  void scan(const Callback<std::vector<Network>> &fn) override {
    withDevice<std::vector<Network>>(fn, [=, this](const QString &device) {
      // the scan can fail if one is already running, there still are networks to list
      iwctl({"station", device, "scan"}, [=, this](auto &&) {
        iwctl({"station", device, "get-networks", "rssi-dbms"}, [=, this](const Result<QString> &result) {
          if (!result) return fn(std::unexpected(result.error()));
          resolveBssids(device, parseIwctlNetworks(*result), fn);
        });
      });
    });
  }

  void savedNetworks(const Callback<std::vector<SavedNetwork>> &fn) override {
    withDevice<std::vector<SavedNetwork>>(fn, [=, this](const QString &device) {
      iwctl({"station", device, "show"}, [=, this](const Result<QString> &station) {
        const auto current = station ? parseIwctlTable(*station).property("Connected network") : QString();

        iwctl({"known-networks", "list"}, [=, this](const Result<QString> &result) {
          if (!result) return fn(std::unexpected(result.error()));

          auto networks = parseIwctlKnownNetworks(*result);

          for (auto &network : networks) {
            if (network.name != current) continue;
            network.active = true;
            network.state = "activated";
            network.device = device;
          }

          resolveAutoConnect(std::move(networks), fn);
        });
      });
    });
  }

  void connectTo(const Network &network, const Credentials &credentials, const Callback<void> &fn) override {
    withDevice<void>(fn, [=, this](const QString &device) {
      iwctl(credentialArgs(credentials) << "station" << device << "connect" << network.ssid,
            discardOutput(fn));
    });
  }

  void connectToHidden(const QString &ssid, HiddenSecurity security, const Credentials &credentials,
                       const Callback<void> &fn) override {
    withDevice<void>(fn, [=, this](const QString &device) {
      auto args = security == HiddenSecurity::Open ? QStringList() : credentialArgs(credentials);
      iwctl(args << "station" << device << "connect-hidden" << ssid, discardOutput(fn));
    });
  }

  void connectToSaved(const SavedNetwork &network, const Callback<void> &fn) override {
    connectTo(Network{.ssid = network.name}, {}, fn);
  }

  void disconnect(const Callback<void> &fn) override {
    withDevice<void>(fn, [=, this](const QString &device) {
      iwctl({"station", device, "disconnect"}, discardOutput(fn));
    });
  }

  void forget(const SavedNetwork &network, const Callback<void> &fn) override {
    iwctl({"known-networks", network.name, "forget"}, discardOutput(fn));
  }

  void setAutoConnect(const SavedNetwork &network, bool value, const Callback<void> &fn) override {
    iwctl({"known-networks", network.name, "set-property", "AutoConnect", value ? "yes" : "no"},
          discardOutput(fn));
  }

private:
  // same limitation as nmcli: credentials are visible in the process list
  static QStringList credentialArgs(const Credentials &credentials) {
    if (credentials.password.isEmpty()) return {};
    if (credentials.username.isEmpty()) return {"--passphrase=" + credentials.password};
    return {"--username=" + credentials.username, "--password=" + credentials.password};
  }

  void iwctl(const QStringList &args, const Callback<QString> &fn) const {
    run("iwctl", QStringList{"--dont-ask"} + args, fn);
  }

  template <typename T>
  void withDevice(const Callback<T> &fn, const std::function<void(const QString &device)> &next) const {
    iwctl({"device", "list"}, [fn, next](const Result<QString> &result) {
      if (!result) return fn(std::unexpected(result.error()));

      const auto device = parseIwctlTable(*result).value(0, "Name");

      if (device.isEmpty()) return fn(std::unexpected("No Wi-Fi device found"));
      next(device);
    });
  }

  void resolveBssids(const QString &device, std::vector<Network> networks,
                     const Callback<std::vector<Network>> &fn) const {
    if (networks.empty()) return fn(networks);

    auto state = std::make_shared<std::pair<std::vector<Network>, size_t>>(std::move(networks), 0);

    for (size_t i = 0; i != state->first.size(); ++i) {
      iwctl({"station", device, "get-bsses", state->first[i].ssid}, [=](const Result<QString> &result) {
        if (result) state->first[i].bssid = parseIwctlBssid(*result);
        if (++state->second == state->first.size()) fn(state->first);
      });
    }
  }

  void resolveAutoConnect(std::vector<SavedNetwork> networks,
                          const Callback<std::vector<SavedNetwork>> &fn) const {
    if (networks.empty()) return fn(networks);

    auto state = std::make_shared<std::pair<std::vector<SavedNetwork>, size_t>>(std::move(networks), 0);

    for (size_t i = 0; i != state->first.size(); ++i) {
      iwctl({"known-networks", state->first[i].name, "show"}, [=](const Result<QString> &result) {
        if (result) {
          const auto value = parseIwctlTable(*result).property("AutoConnect");
          if (!value.isEmpty()) state->first[i].autoConnect = value == "yes";
        }
        if (++state->second == state->first.size()) fn(state->first);
      });
    }
  }
};

std::unique_ptr<Client> Client::create(const QString &tool, QObject *owner) {
  if (tool == "iwctl") return std::make_unique<IwctlClient>(owner);
  return std::make_unique<NmcliClient>(owner);
}

} // namespace wifi
