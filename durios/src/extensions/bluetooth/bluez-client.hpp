#pragma once
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <qdbuscontext.h>
#include <qdbusextratypes.h>
#include <qdbusmessage.h>
#include <qobject.h>
#include <qset.h>
#include <qtimer.h>
#include <vector>

struct ApplicationContext;

struct BluetoothDevice {
  QString path;
  QString address;
  QString name; // same as the address if the device didn't advertise one
  QString icon; // freedesktop icon name describing the kind of device
  bool connected = false;
  bool paired = false;
  bool trusted = false;
  std::optional<int> battery; // percentage

  bool isNamed() const { return name != address; }
};

struct BluetoothState {
  QString adapterPath;
  bool powered = false;
  bool discoverable = false;
  std::vector<BluetoothDevice> devices;

  const BluetoothDevice *findDevice(const QString &path) const;
};

/**
 * Asynchronous client for the first bluetooth adapter exposed by BlueZ.
 * Pending callbacks are dropped when the client is destroyed.
 */
class BluezClient : public QObject {
  Q_OBJECT

signals:
  /**
   * A device was added, removed, or had one of its relevant properties changed.
   */
  void devicesChanged() const;

public:
  template <typename T> using Result = std::expected<T, QString>;
  template <typename T> using Callback = std::function<void(Result<T>)>;

  explicit BluezClient(QObject *parent = nullptr);
  ~BluezClient();

  void state(const Callback<BluetoothState> &fn);

  void setPowered(bool value, const Callback<void> &fn);
  void setDiscoverable(bool value, const Callback<void> &fn);
  void startDiscovery(const Callback<void> &fn);
  void stopDiscovery();

  void pair(const BluetoothDevice &device, const Callback<void> &fn);
  void connectTo(const BluetoothDevice &device, const Callback<void> &fn);
  void disconnectFrom(const BluetoothDevice &device, const Callback<void> &fn);
  void trust(const BluetoothDevice &device, const Callback<void> &fn);
  void forget(const BluetoothDevice &device, const Callback<void> &fn);

private slots:
  void handleInterfacesChanged() { m_changeDebounce.start(); }
  void handlePropertiesChanged(const QString &interface, const QVariantMap &changed);

private:
  void call(const QDBusMessage &message, const Callback<void> &fn, int timeout);
  void callDevice(const BluetoothDevice &device, const QString &method, const Callback<void> &fn);
  void setProperty(const QString &path, const QString &interface, const QString &name, const QVariant &value,
                   const Callback<void> &fn);
  void withAdapter(const Callback<void> &fn, const std::function<void(const QString &path)> &next);

  QTimer m_changeDebounce;
  QString m_discoveringAdapter;
};

/**
 * A question asked by BlueZ during pairing. Rejected if it's destroyed without having been answered.
 */
class BluetoothAgentRequest {
public:
  explicit BluetoothAgentRequest(const QDBusMessage &message) : m_message(message) {}
  ~BluetoothAgentRequest() { reject(); }

  void accept(const QVariant &value = {});
  void reject();

private:
  QDBusMessage m_message;
  bool m_answered = false;
};

/**
 * Pairing agent, asks the user for codes and confirmations.
 */
class BluetoothAgent : public QObject, protected QDBusContext {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")

signals:
  // empty if the pairing was cancelled
  void pairingDevice(const QString &name) const;

public:
  /**
   * The agent is shared, and unregistered once the last reference is dropped.
   */
  static std::shared_ptr<BluetoothAgent> acquire(const ApplicationContext *ctx);

  /**
   * Also handle pairing requests initiated by other devices.
   */
  void makeDefault();

  // services of devices the user explicitly paired do not require another confirmation
  void allowDevice(const QString &path) { m_allowedDevices.insert(path); }

  ~BluetoothAgent();

public slots:
  Q_SCRIPTABLE void Release() {}
  Q_SCRIPTABLE QString RequestPinCode(const QDBusObjectPath &device);
  Q_SCRIPTABLE void DisplayPinCode(const QDBusObjectPath &device, const QString &pin);
  Q_SCRIPTABLE uint RequestPasskey(const QDBusObjectPath &device);
  Q_SCRIPTABLE void DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered);
  Q_SCRIPTABLE void RequestConfirmation(const QDBusObjectPath &device, uint passkey);
  Q_SCRIPTABLE void RequestAuthorization(const QDBusObjectPath &device);
  Q_SCRIPTABLE void AuthorizeService(const QDBusObjectPath &device, const QString &uuid);
  Q_SCRIPTABLE void Cancel();

private:
  using Request = std::shared_ptr<BluetoothAgentRequest>;

  explicit BluetoothAgent(const ApplicationContext *ctx);

  Request delayReply();
  void withDeviceName(const QDBusObjectPath &device, const std::function<void(const QString &name)> &fn);
  void askConfirmation(const QString &title, const QString &message, const Request &request,
                       const std::function<void()> &onAccept = {});
  void askCode(const QString &deviceName, bool numeric, const Request &request);

  const ApplicationContext *m_ctx;
  BluezClient m_client;
  QSet<QString> m_allowedDevices;
};
