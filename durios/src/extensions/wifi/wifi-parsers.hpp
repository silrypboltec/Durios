#pragma once
#include <optional>
#include <qstring.h>
#include <qstringlist.h>
#include <vector>

/**
 * Parsers for the output of `nmcli` (terse mode) and `iwctl` (human readable tables).
 */
namespace wifi {

struct Network {
  QString ssid; // empty if hidden
  QString bssid;
  QString mode;
  QString channel;
  QString rate;
  QString security; // empty if open
  int signal = 0;   // percentage
  bool inUse = false;

  bool isOpen() const { return security.isEmpty(); }
  bool isEnterprise() const;
};

struct SavedNetwork {
  QString name;
  QString uuid; // nmcli only
  QString type;
  QString device;
  QString state;
  QString security;
  QString hidden;
  QString lastUsed;
  std::optional<bool> autoConnect;
  bool active = false;
};

/**
 * Split a line produced by `nmcli -t -e yes`, in which ':' and '\' are escaped using '\'.
 */
QStringList splitTerse(const QString &line);

// expected fields: IN-USE,BSSID,SSID,MODE,CHAN,RATE,SIGNAL,SECURITY
std::vector<Network> parseNmcliNetworks(const QString &output);

// expected fields: NAME,UUID,TYPE,DEVICE,STATE,TIMESTAMP
std::vector<SavedNetwork> parseNmcliConnections(const QString &output);

// expected fields: DEVICE,TYPE
QString parseNmcliWifiDevice(const QString &output);

struct Table {
  QStringList columns;
  std::vector<QStringList> rows;

  QString value(size_t row, const QString &column) const;
  /**
   * For property/value tables
   */
  QString property(const QString &name) const;
};

Table parseIwctlTable(const QString &output);

// expects the output of `station <device> get-networks rssi-dbms`
std::vector<Network> parseIwctlNetworks(const QString &output);
std::vector<SavedNetwork> parseIwctlKnownNetworks(const QString &output);
QString parseIwctlBssid(const QString &output);

QString stripAnsi(const QString &text);

} // namespace wifi
