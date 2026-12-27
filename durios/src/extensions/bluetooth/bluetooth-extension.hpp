#pragma once
#include "bluetooth-views.hpp"
#include "command-controller.hpp"
#include "command-database.hpp"
#include "service-registry.hpp"
#include "services/toast/toast-service.hpp"
#include "single-view-command-context.hpp"

class BluetoothOnCommand : public BuiltinCallbackCommand {
  QString id() const override { return "bluetooth-on"; }
  QString name() const override { return "Bluetooth On"; }
  QString description() const override {
    return "Turn on the bluetooth adapter and reconnect to the last connected device";
  }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("bluetooth").setBackgroundTint(SemanticColor::Green);
  }

  void execute(CommandController *ctrl) const override {
    auto toast = ctrl->context()->services->toastService();
    auto storage = ctrl->storage();
    auto client = new BluezClient; // deletes itself once done

    client->setPowered(true, [=](const BluezClient::Result<void> &result) {
      if (!result) {
        toast->failure(QString("Failed to turn bluetooth on: %1").arg(result.error()));
        return client->deleteLater();
      }

      toast->success("Bluetooth turned on");

      const auto last = lastConnectedBluetoothAddress(storage);
      if (!last) return client->deleteLater();

      client->state([=](const BluezClient::Result<BluetoothState> &state) {
        if (!state) return client->deleteLater();

        auto device = std::ranges::find(state->devices, *last, &BluetoothDevice::address);

        if (device == state->devices.end() || device->connected) return client->deleteLater();
        connectBluetoothDevice(*client, toast, storage, *device, [client]() { client->deleteLater(); });
      });
    });
  }
};

class BluetoothOffCommand : public BuiltinCallbackCommand {
  QString id() const override { return "bluetooth-off"; }
  QString name() const override { return "Bluetooth Off"; }
  QString description() const override { return "Turn off the bluetooth adapter"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("bluetooth").setBackgroundTint(SemanticColor::Red);
  }

  void execute(CommandController *ctrl) const override {
    auto toast = ctrl->context()->services->toastService();
    auto client = new BluezClient; // deletes itself once done

    client->setPowered(false, [=](const BluezClient::Result<void> &result) {
      if (result) {
        toast->success("Bluetooth turned off");
      } else {
        toast->failure(QString("Failed to turn bluetooth off: %1").arg(result.error()));
      }
      client->deleteLater();
    });
  }
};

class BluetoothScanCommand : public BuiltinViewCommand<BluetoothScanView> {
  QString id() const override { return "scan"; }
  QString name() const override { return "Scan Bluetooth Devices"; }
  QString description() const override { return "Find nearby bluetooth devices, pair and connect to them"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("bluetooth").setBackgroundTint(SemanticColor::Blue);
  }
};

class BluetoothDevicesCommand : public BuiltinViewCommand<BluetoothDevicesView> {
  QString id() const override { return "devices"; }
  QString name() const override { return "Bluetooth Devices"; }
  QString description() const override { return "Manage paired bluetooth devices"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("bluetooth").setBackgroundTint(SemanticColor::Blue);
  }
};

class BluetoothDiscoverableCommand : public BuiltinViewCommand<BluetoothDiscoverableView> {
  QString id() const override { return "discoverable"; }
  QString name() const override { return "Make Discoverable over Bluetooth"; }
  QString description() const override {
    return "Make this device discoverable so that others can pair with it";
  }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("eye").setBackgroundTint(SemanticColor::Blue);
  }
};

class BluetoothExtension : public BuiltinCommandRepository {
public:
  QString id() const override { return "bluetooth"; }
  QString displayName() const override { return "Bluetooth"; }
  QString description() const override { return "Manage bluetooth devices"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("bluetooth").setBackgroundTint(SemanticColor::Blue);
  }

  std::vector<Preference> preferences() const override {
    auto toggle = Preference::makeCheckbox("connectionToggleable");

    toggle.setTitle("Connection Toggleable");
    toggle.setDescription("Use a single toggle action for connect/disconnect instead of separate actions");
    toggle.setDefaultValue(false);
    return {toggle};
  }

  BluetoothExtension() {
    registerCommand<BluetoothOnCommand>();
    registerCommand<BluetoothOffCommand>();
    registerCommand<BluetoothScanCommand>();
    registerCommand<BluetoothDevicesCommand>();
    registerCommand<BluetoothDiscoverableCommand>();
  }
};
