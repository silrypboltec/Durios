#pragma once
#include "wifi-parsers.hpp"
#include <expected>
#include <functional>
#include <memory>
#include <qobject.h>

namespace wifi {

struct Credentials {
  QString username; // enterprise only
  QString password;
};

enum class HiddenSecurity : std::uint8_t { Open, Psk, Enterprise };

/**
 * Manages Wi-Fi using a command line tool.
 *
 * Everything is asynchronous. Callbacks are dropped if the `owner` they are bound to is destroyed before
 * the operation is over, the operation itself is not interrupted.
 */
class Client {
public:
  template <typename T> using Result = std::expected<T, QString>;
  template <typename T> using Callback = std::function<void(Result<T>)>;

  static std::unique_ptr<Client> create(const QString &tool, QObject *owner);

  virtual void setPowered(bool value, const Callback<void> &fn) = 0;
  virtual void scan(const Callback<std::vector<Network>> &fn) = 0;
  virtual void savedNetworks(const Callback<std::vector<SavedNetwork>> &fn) = 0;
  virtual void connectTo(const Network &network, const Credentials &credentials,
                         const Callback<void> &fn) = 0;
  virtual void connectToSaved(const SavedNetwork &network, const Callback<void> &fn) = 0;
  virtual void disconnect(const Callback<void> &fn) = 0;
  virtual void forget(const SavedNetwork &network, const Callback<void> &fn) = 0;

  /**
   * Enterprise credentials, hidden networks and auto connect are only supported using iwctl
   */
  virtual bool isIwd() const { return false; }
  virtual void connectToHidden(const QString &ssid, HiddenSecurity security, const Credentials &credentials,
                               const Callback<void> &fn) {}
  virtual void setAutoConnect(const SavedNetwork &network, bool value, const Callback<void> &fn) {}

  virtual ~Client() = default;

protected:
  explicit Client(QObject *owner) : m_owner(owner) {}

  void run(const QString &program, const QStringList &args, const Callback<QString> &fn) const;

  static Callback<QString> discardOutput(const Callback<void> &fn) {
    return [fn](const Result<QString> &result) { fn(result.transform([](auto &&) {})); };
  }

private:
  QObject *m_owner;
};

} // namespace wifi
