#include "bluetooth-views.hpp"
#include "services/toast/toast-service.hpp"
#include "ui/detail/detail-widget.hpp"
#include "ui/empty-view/empty-view.hpp"
#include <qjsonobject.h>
#include <qpointer.h>

static const QString LAST_CONNECTED_KEY = "bluetooth-last-connected";

static ImageURL deviceIcon(const BluetoothDevice &device) {
  // most specific first
  static const std::vector<std::pair<QString, const char *>> icons = {
      {"headset", "headphones"},     {"headphones", "headphones"}, {"audio", "headphones"},
      {"keyboard", "keyboard"},      {"mouse", "mouse"},           {"phone", "mobile"},
      {"gaming", "game-controller"}, {"camera", "camera"},         {"video", "camera"},
      {"printer", "print"},          {"network", "network"},       {"wireless", "network"},
      {"computer", "desktop"},       {"laptop", "desktop"},
  };

  for (const auto &[pattern, icon] : icons) {
    if (device.icon.contains(pattern)) return ImageURL::builtin(icon);
  }

  return ImageURL::builtin("bluetooth");
}

void connectBluetoothDevice(BluezClient &client, ToastService *toast, ScopedLocalStorage storage,
                            const BluetoothDevice &device, const std::function<void()> &done) {
  toast->dynamic(QString("Connecting to %1...").arg(device.name));
  client.connectTo(device, [=](const BluezClient::Result<void> &result) mutable {
    if (result) {
      storage.setItem(LAST_CONNECTED_KEY, QJsonObject{{"mac", device.address}, {"name", device.name}});
      toast->success(QString("Connected to %1").arg(device.name));
    } else {
      toast->failure(QString("Connection failed: %1").arg(result.error()));
    }
    if (done) done();
  });
}

std::optional<QString> lastConnectedBluetoothAddress(ScopedLocalStorage storage) {
  const auto mac = storage.getItem(LAST_CONNECTED_KEY).toObject().value("mac").toString();
  return mac.isEmpty() ? std::nullopt : std::optional(mac);
}

/* shared list behavior */

void BluetoothDeviceListView::reload() {
  m_client.state([this](const BluezClient::Result<BluetoothState> &state) {
    if (!m_loadingUntilStopped) setLoading(false);
    m_error = !state ? state.error() : !state->powered ? "Bluetooth is turned off" : QString();

    const auto data = state ? createDataSet(state->devices) : DataSet{};
    setDataSet(data);
    if (model()->isEmpty()) selectionChanged({});
  });
}

void BluetoothDeviceListView::perform(
    const QString &progress, const QString &success, const QString &failure,
    const std::function<void(const BluezClient::Callback<void> &)> &operation) const {
  auto self = const_cast<BluetoothDeviceListView *>(this);
  auto toast = context()->services->toastService();

  toast->dynamic(progress);
  operation([=](const BluezClient::Result<void> &result) {
    if (result) {
      toast->success(success);
    } else {
      toast->failure(QString("%1: %2").arg(failure, result.error()));
    }
    self->reload();
  });
}

void BluetoothDeviceListView::connectTo(const BluetoothDevice &device) const {
  auto self = const_cast<BluetoothDeviceListView *>(this);
  connectBluetoothDevice(m_client, context()->services->toastService(), command()->storage(), device,
                         [self]() { self->reload(); });
}

/* scan */

BluetoothScanView::DataSet BluetoothScanView::initializeDataSet() {
  m_loadingUntilStopped = true;
  m_scanTimer.setSingleShot(true);
  m_scanTimer.setInterval(SCAN_DURATION_MS);
  connect(&m_scanTimer, &QTimer::timeout, this, &BluetoothScanView::stopScan);
  connect(&m_client, &BluezClient::devicesChanged, this, [this]() { reload(); });
  return {};
}

void BluetoothScanView::startScan() {
  setLoading(true);
  m_scanTimer.start();
  reload();
  // failing to start is not fatal: a scan may be running already, and known devices are listed regardless
  m_client.startDiscovery([](const BluezClient::Result<void> &result) {
    if (!result) qWarning() << "Failed to start bluetooth discovery" << result.error();
  });
}

void BluetoothScanView::stopScan() {
  m_scanTimer.stop();
  m_client.stopDiscovery();
  setLoading(false);
  if (model()->isEmpty()) selectionChanged({});
}

BluetoothScanView::DataSet
BluetoothScanView::createDataSet(const std::vector<BluetoothDevice> &devices) const {
  Section section{.name = "Devices"};

  std::ranges::copy_if(devices, std::back_inserter(section.items), [](auto &&d) { return !d.connected; });
  std::ranges::sort(section.items, [](const BluetoothDevice &a, const BluetoothDevice &b) {
    if (a.isNamed() != b.isNamed()) return a.isNamed();
    return a.name.localeAwareCompare(b.name) < 0;
  });

  return {section};
}

void BluetoothScanView::updateEmptyView() {
  auto panel = std::make_unique<ListActionPanelState>();

  m_emptyView->setIcon(ImageURL::builtin("bluetooth"));
  m_emptyView->setTitle(m_error.isEmpty() ? "No devices found" : m_error);
  m_emptyView->setDescription(m_error.isEmpty() ? "Make sure the device is in pairing mode and in range."
                                                : "Make sure bluetooth is turned on, then scan again.");
  panel->createSection()->addAction(createRescanAction());
  setActions(std::move(panel));
}

FilteredItemData BluetoothScanView::mapFilteredData(const BluetoothDevice &device) const {
  FilteredItemData item{
      .id = device.path.toStdString(), .title = device.name.toStdString(), .icon = deviceIcon(device)};

  if (device.isNamed()) item.subtitle = device.address.toStdString();
  if (device.paired) item.accessories = {{.text = "Paired", .color = SemanticColor::Green}};
  return item;
}

void BluetoothScanView::pair(const BluetoothDevice &device) const {
  auto self = const_cast<BluetoothScanView *>(this);
  auto toast = context()->services->toastService();

  // BlueZ uses the agent registered by the program that requests the pairing
  m_agent = BluetoothAgent::acquire(context());
  m_agent->allowDevice(device.path);
  toast->dynamic(QString("Pairing with %1...").arg(device.name));
  m_client.pair(device, [=](const BluezClient::Result<void> &result) {
    if (!result) return toast->failure(QString("Pairing failed: %1").arg(result.error()));
    self->connectTo(device);
  });
}

AbstractAction *BluetoothScanView::createRescanAction() const {
  auto self = const_cast<BluetoothScanView *>(this);
  auto rescan = new StaticAction("Rescan", ImageURL::builtin("arrow-clockwise"), [self]() {
    self->m_client.stopDiscovery();
    self->startScan();
  });

  rescan->setShortcut(Keybind::RefreshAction);
  return rescan;
}

std::unique_ptr<ActionPanelState> BluetoothScanView::createActionPanel(const BluetoothDevice &device) const {
  auto panel = std::make_unique<ListActionPanelState>();
  auto section = panel->createSection();

  if (!device.paired) {
    section->addAction(new StaticAction("Pair", ImageURL::builtin("link"), [=, this]() { pair(device); }));
  }

  section->addAction(
      new StaticAction("Connect", ImageURL::builtin("bluetooth"), [=, this]() { connectTo(device); }));
  section->addAction(createRescanAction());

  return panel;
}

/* paired devices */

BluetoothDevicesView::DataSet BluetoothDevicesView::initializeDataSet() {
  setLoading(true);
  connect(&m_client, &BluezClient::devicesChanged, this, [this]() { reload(); });
  return {};
}

BluetoothDevicesView::DataSet
BluetoothDevicesView::createDataSet(const std::vector<BluetoothDevice> &devices) const {
  Section section{.name = "Paired Devices"};

  std::ranges::copy_if(devices, std::back_inserter(section.items), [](auto &&d) { return d.paired; });
  std::ranges::sort(section.items, [](const BluetoothDevice &a, const BluetoothDevice &b) {
    if (a.connected != b.connected) return a.connected;
    return a.name.localeAwareCompare(b.name) < 0;
  });

  return {section};
}

static AbstractAction *createScanAction() {
  auto scan = new StaticAction("Start scanning", ImageURL::builtin("bluetooth"), [](ApplicationContext *ctx) {
    ctx->navigation->pushView(new BluetoothScanView);
  });

  scan->setShortcut(Keybind::NewAction);
  return scan;
}

static AbstractAction *createDiscoverableAction() {
  return new StaticAction("Make discoverable", ImageURL::builtin("eye"), [](ApplicationContext *ctx) {
    ctx->navigation->pushView(new BluetoothDiscoverableView);
  });
}

void BluetoothDevicesView::updateEmptyView() {
  auto panel = std::make_unique<ListActionPanelState>();
  auto section = panel->createSection();

  m_emptyView->setIcon(ImageURL::builtin("bluetooth"));
  m_emptyView->setTitle(m_error.isEmpty() ? "No Devices Found" : m_error);
  m_emptyView->setDescription("No paired bluetooth device to show. Scan to find new devices.");
  section->addAction(createScanAction());
  section->addAction(createDiscoverableAction());
  setActions(std::move(panel));
}

FilteredItemData BluetoothDevicesView::mapFilteredData(const BluetoothDevice &device) const {
  auto icon = deviceIcon(device);

  if (device.connected) icon.setFill(SemanticColor::Yellow);

  FilteredItemData item{.id = device.path.toStdString(),
                        .title = device.name.toStdString(),
                        .subtitle = device.address.toStdString(),
                        .icon = icon};

  if (!m_showDetails) {
    item.accessories = {
        {.text = device.trusted ? "Trusted" : "Not Trusted",
         .color = device.trusted ? SemanticColor::Green : SemanticColor::Orange,
         .icon = ImageURL::builtin("lock")},
        {.text = device.connected ? "Connected" : "Disconnected",
         .color = device.connected ? SemanticColor::Green : SemanticColor::Red,
         .icon = ImageURL::builtin(device.connected ? "check-circle" : "x-mark-circle")},
    };
  }

  return item;
}

QWidget *BluetoothDevicesView::generateDetail(const BluetoothDevice &device) const {
  if (!m_showDetails) return nullptr;

  auto detail = new DetailWidget;
  auto icon = new ImageWidget;
  std::vector<MetadataItem> metadata = {
      MetadataLabel{.text = device.name, .title = "Device Name"},
      MetadataLabel{.text = device.address, .title = "MAC Address"},
      MetadataSeparator{},
      MetadataLabel{.text = device.trusted ? "Trusted" : "Not Trusted",
                    .title = "Trust Status",
                    .icon = ImageURL::builtin("lock").setFill(device.trusted ? SemanticColor::Green
                                                                             : SemanticColor::Orange)},
      MetadataLabel{.text = device.connected ? "Connected" : "Disconnected",
                    .title = "Connection Status",
                    .icon = ImageURL::builtin(device.connected ? "check-circle" : "x-mark-circle")
                                .setFill(device.connected ? SemanticColor::Green : SemanticColor::Red)},
  };

  if (device.connected && device.battery) {
    const auto color = *device.battery > 20  ? SemanticColor::Green
                       : *device.battery > 5 ? SemanticColor::Orange
                                             : SemanticColor::Red;
    metadata.emplace_back(MetadataLabel{.text = QString("%1 %").arg(*device.battery),
                                        .title = "Battery Level",
                                        .icon = ImageURL::builtin("battery").setFill(color)});
  }

  icon->setContentsMargins(60, 60, 60, 60);
  icon->setUrl(deviceIcon(device));
  detail->setContent(icon);
  detail->setMetadata(metadata);

  return detail;
}

void BluetoothDevicesView::toggleDetails() {
  m_showDetails = !m_showDetails;
  reload();
  refreshCurrent();
}

std::unique_ptr<ActionPanelState>
BluetoothDevicesView::createActionPanel(const BluetoothDevice &device) const {
  auto self = const_cast<BluetoothDevicesView *>(this);
  auto panel = std::make_unique<ListActionPanelState>();
  auto section = panel->createSection();
  auto other = panel->createSection();
  const bool singleToggle = command()->preferenceValues().value("connectionToggleable").toBool();

  auto connectAction =
      new StaticAction("Connect", ImageURL::builtin("bluetooth"), [=, this]() { connectTo(device); });
  auto disconnectAction = new StaticAction("Disconnect", ImageURL::builtin("x-mark-circle"), [=, this]() {
    perform(QString("Disconnecting from %1...").arg(device.name),
            QString("Disconnected from %1").arg(device.name), "Disconnection failed",
            [=, this](auto &&fn) { m_client.disconnectFrom(device, fn); });
  });

  disconnectAction->setStyle(AbstractAction::Style::Danger);

  // the action that makes sense comes first, the other one is only there if the user wants both
  std::unique_ptr<AbstractAction> first(device.connected ? disconnectAction : connectAction);
  std::unique_ptr<AbstractAction> second(device.connected ? connectAction : disconnectAction);

  section->addAction(first.release());
  if (!singleToggle) section->addAction(second.release());

  if (!device.trusted) {
    section->addAction(new StaticAction("Trust", ImageURL::builtin("heart"), [=, this]() {
      perform(QString("Trusting %1...").arg(device.name), QString("%1 is now trusted").arg(device.name),
              "Failed to trust device", [=, this](auto &&fn) { m_client.trust(device, fn); });
    }));
  }

  other->addAction(createScanAction());
  other->addAction(createDiscoverableAction());

  auto details = new StaticAction(m_showDetails ? "Hide details" : "Show details",
                                  ImageURL::builtin(m_showDetails ? "eye-disabled" : "eye"), [self]() {
                                    // updating the view right now would delete the running action
                                    QTimer::singleShot(0, self, [self]() { self->toggleDetails(); });
                                  });
  auto refresh =
      new StaticAction("Refresh", ImageURL::builtin("arrow-clockwise"), [self]() { self->reload(); });
  auto forget = new StaticAction("Forget", ImageURL::builtin("trash"), [=, this](ApplicationContext *ctx) {
    ctx->navigation->confirmAlert(
        QString("Forget %1?").arg(device.name), "It will have to be paired again to be used.",
        [self = QPointer<const BluetoothDevicesView>(this), device]() {
          if (!self) return;
          self->perform(QString("Removing %1...").arg(device.name), QString("%1 removed").arg(device.name),
                        "Removal failed", [self, device](auto &&fn) { self->m_client.forget(device, fn); });
        });
  });

  refresh->setShortcut(Keybind::RefreshAction);
  forget->setStyle(AbstractAction::Style::Danger);
  forget->setShortcut(Keybind::RemoveAction);
  other->addAction(details);
  other->addAction(refresh);
  other->addAction(forget);

  return panel;
}

/* discoverable */

void BluetoothDiscoverableView::initialize() {
  m_status = new EmptyViewWidget;
  m_status->setTitle("Setting up discoverability");
  m_status->setDescription("");
  m_status->setIcon(ImageURL::builtin("eye"));
  setupUI(m_status);
  setLoading(true);

  m_client.state([this](const BluezClient::Result<BluetoothState> &state) {
    if (!state) return fail(state.error());
    if (!state->powered) return fail("Bluetooth is turned off");

    m_shouldRestore = !state->discoverable;
    m_agent = BluetoothAgent::acquire(context());
    m_agent->makeDefault();
    connect(m_agent.get(), &BluetoothAgent::pairingDevice, this, &BluetoothDiscoverableView::updateText);
    m_client.setDiscoverable(true, [this](const BluezClient::Result<void> &result) {
      if (!result) return fail(result.error());
      setLoading(false);
      updateText({});
    });
  });
}

void BluetoothDiscoverableView::fail(const QString &error) {
  setLoading(false);
  m_status->setTitle("Failed to make device discoverable");
  m_status->setDescription(error);
  m_status->setIcon(ImageURL::builtin("warning").setFill(SemanticColor::Red));
}

void BluetoothDiscoverableView::updateText(const QString &pairingDevice) {
  const bool pairing = !pairingDevice.isEmpty();

  m_status->setTitle(pairing ? QString("Pairing with %1").arg(pairingDevice) : "Device is Discoverable");
  m_status->setDescription(
      "Your device is visible to other bluetooth devices while this view is open. The original "
      "state is restored when you leave it.");
  m_status->setIcon(ImageURL::builtin(pairing ? "link" : "eye")
                        .setFill(pairing ? SemanticColor::Blue : SemanticColor::Green));
}

BluetoothDiscoverableView::~BluetoothDiscoverableView() {
  if (!m_shouldRestore) return;

  // outlives the view
  auto client = new BluezClient;
  client->setDiscoverable(false, [client](const BluezClient::Result<void> &result) {
    if (!result) qWarning() << "Failed to restore bluetooth discoverability" << result.error();
    client->deleteLater();
  });
}
