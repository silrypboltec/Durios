#pragma once
#include "bluez-client.hpp"
#include "ui/views/typed-list-view.hpp"

/**
 * Connect to a device and remember it, so that it can be reconnected when bluetooth is turned back on.
 */
void connectBluetoothDevice(BluezClient &client, ToastService *toast, ScopedLocalStorage storage,
                            const BluetoothDevice &device, const std::function<void()> &done = {});
std::optional<QString> lastConnectedBluetoothAddress(ScopedLocalStorage storage);

class BluetoothDeviceListView : public FilteredTypedListView<BluetoothDevice> {
protected:
  virtual DataSet createDataSet(const std::vector<BluetoothDevice> &devices) const = 0;
  virtual void updateEmptyView() = 0;

  void reload();
  void perform(const QString &progress, const QString &success, const QString &failure,
               const std::function<void(const BluezClient::Callback<void> &)> &operation) const;
  void connectTo(const BluetoothDevice &device) const;

  mutable BluezClient m_client;
  QString m_error;
  bool m_loadingUntilStopped = false; // set if loading is not over once devices are listed

private:
  void emptied() override { updateEmptyView(); }
};

class BluetoothScanView : public BluetoothDeviceListView {
  static constexpr const int SCAN_DURATION_MS = 10000;

  QString initialNavigationTitle() const override { return "Scan Bluetooth Devices"; }
  QString initialSearchPlaceholderText() const override { return "Search devices..."; }

  DataSet initializeDataSet() override;
  void onActivate() override { startScan(); }
  void onDeactivate() override { stopScan(); }
  DataSet createDataSet(const std::vector<BluetoothDevice> &devices) const override;
  void updateEmptyView() override;
  FilteredItemData mapFilteredData(const BluetoothDevice &device) const override;
  std::unique_ptr<ActionPanelState> createActionPanel(const BluetoothDevice &device) const override;

  void startScan();
  void stopScan();
  void pair(const BluetoothDevice &device) const;
  AbstractAction *createRescanAction() const;

  QTimer m_scanTimer;
  mutable std::shared_ptr<BluetoothAgent> m_agent;
};

class BluetoothDevicesView : public BluetoothDeviceListView {
  QString initialNavigationTitle() const override { return "Bluetooth Devices"; }
  QString initialSearchPlaceholderText() const override { return "Search paired devices..."; }

  DataSet initializeDataSet() override;
  void onActivate() override { reload(); }
  DataSet createDataSet(const std::vector<BluetoothDevice> &devices) const override;
  void updateEmptyView() override;
  FilteredItemData mapFilteredData(const BluetoothDevice &device) const override;
  std::unique_ptr<ActionPanelState> createActionPanel(const BluetoothDevice &device) const override;
  QWidget *generateDetail(const BluetoothDevice &device) const override;

  void toggleDetails();

  bool m_showDetails = true;
};

/**
 * Makes the adapter discoverable for as long as the view exists.
 */
class BluetoothDiscoverableView : public SimpleView {
public:
  ~BluetoothDiscoverableView();

private:
  QString initialNavigationTitle() const override { return "Bluetooth Discoverable"; }
  bool supportsSearch() const override { return false; }
  void initialize() override;
  void updateText(const QString &pairingDevice);
  void fail(const QString &error);

  EmptyViewWidget *m_status = nullptr;
  BluezClient m_client;
  std::shared_ptr<BluetoothAgent> m_agent;
  bool m_shouldRestore = false;
};
