#include "bluez-client.hpp"
#include "common/context.hpp"
#include "navigation-controller.hpp"
#include "service-registry.hpp"
#include "services/toast/toast-service.hpp"
#include "ui/alert/alert.hpp"
#include "ui/views/form-view.hpp"
#include "ui/form/base-input.hpp"
#include <qdbusargument.h>
#include <qdbusconnection.h>
#include <qdbusmetatype.h>
#include <qdbuspendingcall.h>
#include <qdbuspendingreply.h>

using InterfaceMap = QMap<QString, QVariantMap>;
using ManagedObjects = QMap<QDBusObjectPath, InterfaceMap>;

static const QString BLUEZ = "org.bluez";
static const QString ADAPTER = "org.bluez.Adapter1";
static const QString DEVICE = "org.bluez.Device1";
static const QString BATTERY = "org.bluez.Battery1";
static const QString AGENT_MANAGER = "org.bluez.AgentManager1";
static const QString OBJECT_MANAGER = "org.freedesktop.DBus.ObjectManager";
static const QString PROPERTIES = "org.freedesktop.DBus.Properties";
static const QString AGENT_PATH = "/org/bluez/agent/durios";

static constexpr const int CALL_TIMEOUT_MS = 30000;
static constexpr const int PAIRING_TIMEOUT_MS = 120000; // the user may have to type a code

static QDBusConnection bus() { return QDBusConnection::systemBus(); }

static QString friendlyError(const QDBusError &error) {
  static const std::vector<std::pair<QString, QString>> messages = {
      {"ConnectionAttemptFailed", "Device unreachable. Ensure it's in pairing mode and in range."},
      {"AuthenticationFailed", "Pairing was rejected or failed. Try again."},
      {"AuthenticationCanceled", "Pairing was cancelled."},
      {"NotReady", "Bluetooth adapter not ready. Try turning it on."},
      {"Not Ready", "Bluetooth adapter not ready. Try turning it on."},
      {"NotAvailable", "Device is not available. It may be off or out of range."},
      {"UnknownObject", "Device is not available. It may be off or out of range."},
      {"ServiceUnknown", "The bluetooth service (BlueZ) is not running."},
      {"NoReply", "The device did not answer in time."},
  };
  const QString text = error.name() + " " + error.message();

  for (const auto &[pattern, message] : messages) {
    if (text.contains(pattern, Qt::CaseInsensitive)) return message;
  }

  return error.message().isEmpty() ? error.name() : error.message();
}

const BluetoothDevice *BluetoothState::findDevice(const QString &path) const {
  auto it = std::ranges::find(devices, path, &BluetoothDevice::path);
  return it == devices.end() ? nullptr : &*it;
}

BluezClient::BluezClient(QObject *parent) : QObject(parent) {
  qDBusRegisterMetaType<InterfaceMap>();
  qDBusRegisterMetaType<ManagedObjects>();

  m_changeDebounce.setInterval(200);
  m_changeDebounce.setSingleShot(true);
  connect(&m_changeDebounce, &QTimer::timeout, this, &BluezClient::devicesChanged);

  bus().connect(BLUEZ, "/", OBJECT_MANAGER, "InterfacesAdded", this, SLOT(handleInterfacesChanged()));
  bus().connect(BLUEZ, "/", OBJECT_MANAGER, "InterfacesRemoved", this, SLOT(handleInterfacesChanged()));
  bus().connect(BLUEZ, "", PROPERTIES, "PropertiesChanged", this,
                SLOT(handlePropertiesChanged(QString, QVariantMap)));
}

BluezClient::~BluezClient() { stopDiscovery(); }

void BluezClient::handlePropertiesChanged(const QString &interface, const QVariantMap &changed) {
  // signal strength changes all the time while discovering
  static const QStringList relevant = {"Name", "Alias", "Icon", "Connected", "Paired", "Trusted", "Powered"};

  if (interface == BATTERY || std::ranges::any_of(relevant, [&](auto &&k) { return changed.contains(k); })) {
    m_changeDebounce.start();
  }
}

void BluezClient::state(const Callback<BluetoothState> &fn) {
  auto message = QDBusMessage::createMethodCall(BLUEZ, "/", OBJECT_MANAGER, "GetManagedObjects");
  auto watcher = new QDBusPendingCallWatcher(bus().asyncCall(message, CALL_TIMEOUT_MS), this);

  connect(watcher, &QDBusPendingCallWatcher::finished, this, [fn](QDBusPendingCallWatcher *watcher) {
    QDBusPendingReply<ManagedObjects> reply = *watcher;
    watcher->deleteLater();

    if (reply.isError()) return fn(std::unexpected(friendlyError(reply.error())));

    const ManagedObjects objects = reply.value();
    BluetoothState state;

    for (auto it = objects.begin(); it != objects.end(); ++it) {
      if (!it->contains(ADAPTER)) continue;
      const auto adapter = it->value(ADAPTER);
      state.adapterPath = it.key().path();
      state.powered = adapter.value("Powered").toBool();
      state.discoverable = adapter.value("Discoverable").toBool();
      break;
    }

    if (state.adapterPath.isEmpty()) return fn(std::unexpected("No bluetooth adapter found"));

    for (auto it = objects.begin(); it != objects.end(); ++it) {
      if (!it->contains(DEVICE) || !it.key().path().startsWith(state.adapterPath + "/")) continue;

      const auto props = it->value(DEVICE);
      const QString address = props.value("Address").toString();
      const QString name = props.value("Name").toString().trimmed();

      BluetoothDevice device{
          .path = it.key().path(),
          .address = address,
          // the alias is generated from the address if there is no name
          .name = name.isEmpty() ? address : name,
          .icon = props.value("Icon").toString(),
          .connected = props.value("Connected").toBool(),
          .paired = props.value("Paired").toBool(),
          .trusted = props.value("Trusted").toBool(),
      };

      if (it->contains(BATTERY)) device.battery = it->value(BATTERY).value("Percentage").toInt();

      state.devices.emplace_back(device);
    }

    fn(state);
  });
}

void BluezClient::call(const QDBusMessage &message, const Callback<void> &fn, int timeout) {
  auto watcher = new QDBusPendingCallWatcher(bus().asyncCall(message, timeout), this);

  connect(watcher, &QDBusPendingCallWatcher::finished, this, [fn](QDBusPendingCallWatcher *watcher) {
    watcher->deleteLater();
    if (watcher->isError()) return fn(std::unexpected(friendlyError(watcher->error())));
    fn({});
  });
}

void BluezClient::callDevice(const BluetoothDevice &device, const QString &method, const Callback<void> &fn) {
  call(QDBusMessage::createMethodCall(BLUEZ, device.path, DEVICE, method), fn,
       method == "Pair" ? PAIRING_TIMEOUT_MS : CALL_TIMEOUT_MS);
}

void BluezClient::setProperty(const QString &path, const QString &interface, const QString &name,
                              const QVariant &value, const Callback<void> &fn) {
  auto message = QDBusMessage::createMethodCall(BLUEZ, path, PROPERTIES, "Set");

  message << interface << name << QVariant::fromValue(QDBusVariant(value));
  call(message, fn, CALL_TIMEOUT_MS);
}

void BluezClient::withAdapter(const Callback<void> &fn,
                              const std::function<void(const QString &path)> &next) {
  state([fn, next](const Result<BluetoothState> &state) {
    if (!state) return fn(std::unexpected(state.error()));
    next(state->adapterPath);
  });
}

void BluezClient::setPowered(bool value, const Callback<void> &fn) {
  withAdapter(fn, [=, this](const QString &path) { setProperty(path, ADAPTER, "Powered", value, fn); });
}

void BluezClient::setDiscoverable(bool value, const Callback<void> &fn) {
  withAdapter(fn, [=, this](const QString &path) { setProperty(path, ADAPTER, "Discoverable", value, fn); });
}

void BluezClient::startDiscovery(const Callback<void> &fn) {
  withAdapter(fn, [=, this](const QString &path) {
    m_discoveringAdapter = path;
    call(QDBusMessage::createMethodCall(BLUEZ, path, ADAPTER, "StartDiscovery"), fn, CALL_TIMEOUT_MS);
  });
}

void BluezClient::stopDiscovery() {
  if (m_discoveringAdapter.isEmpty()) return;
  bus().asyncCall(QDBusMessage::createMethodCall(BLUEZ, m_discoveringAdapter, ADAPTER, "StopDiscovery"));
  m_discoveringAdapter.clear();
}

void BluezClient::pair(const BluetoothDevice &device, const Callback<void> &fn) {
  callDevice(device, "Pair", fn);
}

void BluezClient::connectTo(const BluetoothDevice &device, const Callback<void> &fn) {
  callDevice(device, "Connect", fn);
}

void BluezClient::disconnectFrom(const BluetoothDevice &device, const Callback<void> &fn) {
  callDevice(device, "Disconnect", fn);
}

void BluezClient::trust(const BluetoothDevice &device, const Callback<void> &fn) {
  setProperty(device.path, DEVICE, "Trusted", true, fn);
}

void BluezClient::forget(const BluetoothDevice &device, const Callback<void> &fn) {
  withAdapter(fn, [=, this](const QString &path) {
    auto message = QDBusMessage::createMethodCall(BLUEZ, path, ADAPTER, "RemoveDevice");
    message << QVariant::fromValue(QDBusObjectPath(device.path));
    call(message, fn, CALL_TIMEOUT_MS);
  });
}

/* agent */

void BluetoothAgentRequest::accept(const QVariant &value) {
  if (std::exchange(m_answered, true)) return;
  bus().send(value.isValid() ? m_message.createReply(value) : m_message.createReply());
}

void BluetoothAgentRequest::reject() {
  if (std::exchange(m_answered, true)) return;
  bus().send(m_message.createErrorReply("org.bluez.Error.Rejected", "Rejected by the user"));
}

class BluetoothCodeForm : public ManagedFormView {
  QString m_deviceName;
  bool m_numeric;
  std::shared_ptr<BluetoothAgentRequest> m_request;
  BaseInput *m_code = new BaseInput;

  QString initialNavigationTitle() const override { return QString("Pair with %1").arg(m_deviceName); }
  QString submitTitle() const override { return "Pair"; }

  void initializeForm() override {
    m_code->setPlaceholderText(m_numeric ? "6-digit passkey" : "PIN code (1 to 16 characters)");
    form()->addField(m_numeric ? "Passkey" : "PIN code", m_code);
  }

  void onSubmit() override {
    auto toast = context()->services->toastService();
    const QString code = m_code->text().trimmed();

    if (m_numeric) {
      bool ok = false;
      const uint passkey = code.toUInt(&ok);

      if (!ok || passkey > 999999) return toast->failure("The passkey is a number of up to 6 digits");
      m_request->accept(passkey);
    } else {
      if (code.isEmpty() || code.size() > 16) return toast->failure("The PIN code has 1 to 16 characters");
      m_request->accept(code);
    }

    toast->dynamic(QString("Pairing with %1...").arg(m_deviceName));
    popSelf();
  }

public:
  BluetoothCodeForm(const QString &deviceName, bool numeric,
                    const std::shared_ptr<BluetoothAgentRequest> &request)
      : m_deviceName(deviceName), m_numeric(numeric), m_request(request) {}
};

std::shared_ptr<BluetoothAgent> BluetoothAgent::acquire(const ApplicationContext *ctx) {
  static std::weak_ptr<BluetoothAgent> shared;

  if (auto agent = shared.lock()) return agent;

  auto agent = std::shared_ptr<BluetoothAgent>(new BluetoothAgent(ctx));
  shared = agent;
  return agent;
}

BluetoothAgent::BluetoothAgent(const ApplicationContext *ctx) : m_ctx(ctx) {
  if (!bus().registerObject(AGENT_PATH, this, QDBusConnection::ExportScriptableSlots)) {
    qWarning() << "Failed to export bluetooth agent" << bus().lastError();
    return;
  }

  auto message = QDBusMessage::createMethodCall(BLUEZ, "/org/bluez", AGENT_MANAGER, "RegisterAgent");
  message << QVariant::fromValue(QDBusObjectPath(AGENT_PATH)) << QString("KeyboardDisplay");
  bus().asyncCall(message);
}

BluetoothAgent::~BluetoothAgent() {
  auto message = QDBusMessage::createMethodCall(BLUEZ, "/org/bluez", AGENT_MANAGER, "UnregisterAgent");
  message << QVariant::fromValue(QDBusObjectPath(AGENT_PATH));
  bus().asyncCall(message);
  bus().unregisterObject(AGENT_PATH);
}

void BluetoothAgent::makeDefault() {
  auto message = QDBusMessage::createMethodCall(BLUEZ, "/org/bluez", AGENT_MANAGER, "RequestDefaultAgent");
  message << QVariant::fromValue(QDBusObjectPath(AGENT_PATH));
  bus().asyncCall(message);
}

BluetoothAgent::Request BluetoothAgent::delayReply() {
  setDelayedReply(true);
  return std::make_shared<BluetoothAgentRequest>(message());
}

void BluetoothAgent::withDeviceName(const QDBusObjectPath &device,
                                    const std::function<void(const QString &name)> &fn) {
  m_client.state([=, this, path = device.path()](const BluezClient::Result<BluetoothState> &state) {
    const auto found = state ? state->findDevice(path) : nullptr;
    const QString name = found ? found->name : "Unknown device";

    emit pairingDevice(name);
    fn(name);
  });
}

void BluetoothAgent::askConfirmation(const QString &title, const QString &message, const Request &request,
                                     const std::function<void()> &onAccept) {
  auto alert = new CallbackAlertWidget;

  alert->setTitle(title);
  alert->setMessage(message);
  alert->setConfirmText("Accept", SemanticColor::Green);
  alert->setCancelText("Decline", SemanticColor::Foreground);
  alert->setCallback([request, onAccept](bool confirmed) {
    if (!confirmed) return request->reject();
    if (onAccept) onAccept();
    request->accept();
  });
  m_ctx->navigation->showWindow();
  m_ctx->navigation->setDialog(alert);
}

void BluetoothAgent::askCode(const QString &deviceName, bool numeric, const Request &request) {
  m_ctx->navigation->showWindow();
  m_ctx->navigation->pushView(new BluetoothCodeForm(deviceName, numeric, request));
}

QString BluetoothAgent::RequestPinCode(const QDBusObjectPath &device) {
  withDeviceName(device,
                 [this, request = delayReply()](const QString &name) { askCode(name, false, request); });
  return {};
}

uint BluetoothAgent::RequestPasskey(const QDBusObjectPath &device) {
  withDeviceName(device,
                 [this, request = delayReply()](const QString &name) { askCode(name, true, request); });
  return {};
}

// these stay visible until pairing succeeds or fails

void BluetoothAgent::DisplayPinCode(const QDBusObjectPath &device, const QString &pin) {
  m_ctx->services->toastService()->dynamic(QString("Enter PIN %1 on the device").arg(pin));
}

void BluetoothAgent::DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered) {
  m_ctx->services->toastService()->dynamic(
      QString("Enter passkey %1 on the device").arg(passkey, 6, 10, QChar('0')));
}

void BluetoothAgent::RequestConfirmation(const QDBusObjectPath &device, uint passkey) {
  withDeviceName(device, [=, this, request = delayReply()](const QString &name) {
    askConfirmation(QString("Pair with %1?").arg(name),
                    QString("Make sure the device shows this passkey: %1").arg(passkey, 6, 10, QChar('0')),
                    request, [=, this]() { allowDevice(device.path()); });
  });
}

void BluetoothAgent::RequestAuthorization(const QDBusObjectPath &device) {
  withDeviceName(device, [=, this, request = delayReply()](const QString &name) {
    askConfirmation(QString("Pair with %1?").arg(name), "The device wants to pair with this computer.",
                    request, [=, this]() { allowDevice(device.path()); });
  });
}

void BluetoothAgent::AuthorizeService(const QDBusObjectPath &device, const QString &uuid) {
  if (m_allowedDevices.contains(device.path())) return;

  withDeviceName(device, [=, this, request = delayReply()](const QString &name) {
    askConfirmation(QString("Allow %1 to connect?").arg(name), "The device wants to use a bluetooth service.",
                    request, [=, this]() { allowDevice(device.path()); });
  });
}

void BluetoothAgent::Cancel() {
  emit pairingDevice({});
  m_ctx->services->toastService()->failure("Pairing cancelled");
}
