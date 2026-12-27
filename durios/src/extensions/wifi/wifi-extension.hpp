#pragma once
#include "command-controller.hpp"
#include "command-database.hpp"
#include "navigation-controller.hpp"
#include "service-registry.hpp"
#include "services/toast/toast-service.hpp"
#include "single-view-command-context.hpp"
#include "wifi-views.hpp"
#include <qcoreapplication.h>
#include <qtimer.h>

class SetWifiPowerCommand : public BuiltinCallbackCommand {
protected:
  using ClientPtr = std::shared_ptr<wifi::Client>;

  static ClientPtr createClient(CommandController *ctrl) {
    return wifi::Client::create(ctrl->preferenceValues().value("network-cli-tool").toString(),
                                QCoreApplication::instance());
  }

  static void setPower(const ClientPtr &client, ToastService *toast, bool value,
                       const std::function<void()> &onSuccess) {
    // capturing the client keeps it alive until the command is done
    client->setPowered(value, [client, toast, onSuccess](const wifi::Client::Result<void> &result) {
      if (!result) return toast->failure(QString("Wi-Fi command failed: %1").arg(result.error()));
      onSuccess();
    });
  }
};

class TurnWifiOnCommand : public SetWifiPowerCommand {
  QString id() const override { return "toggle-wifi-on"; }
  QString name() const override { return "Turn Wi-Fi On"; }
  QString description() const override { return "Turn on Wi-Fi radio to enable wireless connections"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("wifi").setBackgroundTint(SemanticColor::Green);
  }

  void execute(CommandController *ctrl) const override {
    auto toast = ctrl->context()->services->toastService();
    toast->dynamic("Turning Wi-Fi on...");
    setPower(createClient(ctrl), toast, true, [toast]() { toast->success("Wi-Fi turned on"); });
  }
};

class TurnWifiOffCommand : public SetWifiPowerCommand {
  QString id() const override { return "toggle-wifi-off"; }
  QString name() const override { return "Turn Wi-Fi Off"; }
  QString description() const override { return "Turn off Wi-Fi radio to disable wireless connections"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("wifi-disabled").setBackgroundTint(SemanticColor::Red);
  }

  void execute(CommandController *ctrl) const override {
    auto toast = ctrl->context()->services->toastService();
    toast->dynamic("Turning Wi-Fi off...");
    setPower(createClient(ctrl), toast, false, [toast]() { toast->success("Wi-Fi turned off"); });
  }
};

class RestartWifiCommand : public SetWifiPowerCommand {
  QString id() const override { return "restart-wifi"; }
  QString name() const override { return "Restart Wi-Fi"; }
  QString description() const override { return "Turn Wi-Fi off and on again to resolve connection issues"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("arrow-clockwise").setBackgroundTint(SemanticColor::Orange);
  }

  void execute(CommandController *ctrl) const override {
    auto toast = ctrl->context()->services->toastService();
    auto client = createClient(ctrl);

    toast->dynamic("Restarting Wi-Fi...");
    setPower(client, toast, false, [client, toast]() {
      QTimer::singleShot(1000, QCoreApplication::instance(), [client, toast]() {
        setPower(client, toast, true, [toast]() { toast->success("Wi-Fi restarted"); });
      });
    });
  }
};

class ScanWifiCommand : public BuiltinViewCommand<ScanWifiView> {
  QString id() const override { return "scan-wifi"; }
  QString name() const override { return "Scan Wi-Fi Networks"; }
  QString description() const override {
    return "List available Wi-Fi networks with their signal strength and security";
  }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("wifi").setBackgroundTint(SemanticColor::Blue);
  }
};

class SavedWifiCommand : public BuiltinViewCommand<SavedWifiView> {
  QString id() const override { return "manage-saved-networks"; }
  QString name() const override { return "Manage Saved Wi-Fi Networks"; }
  QString description() const override { return "List saved Wi-Fi networks, connect to them or forget them"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("wifi").setBackgroundTint(SemanticColor::Purple);
  }
};

class WifiExtension : public BuiltinCommandRepository {
public:
  QString id() const override { return "wifi"; }
  QString displayName() const override { return "Wi-Fi Commander"; }
  QString description() const override { return "Toggle Wi-Fi, scan networks and manage saved ones"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("wifi").setBackgroundTint(SemanticColor::Blue);
  }

  std::vector<Preference> preferences() const override {
    auto tool = Preference::makeDropdown("network-cli-tool", {{"nmcli", "nmcli"}, {"iwctl", "iwctl"}});

    tool.setTitle("Network CLI Tool");
    tool.setDescription(
        "The command line tool used to manage Wi-Fi: nmcli for NetworkManager, iwctl for iwd");
    tool.setDefaultValue("nmcli");
    return {tool};
  }

  WifiExtension() {
    registerCommand<TurnWifiOnCommand>();
    registerCommand<TurnWifiOffCommand>();
    registerCommand<RestartWifiCommand>();
    registerCommand<ScanWifiCommand>();
    registerCommand<SavedWifiCommand>();
  }
};
