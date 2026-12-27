#include "wifi-parsers.hpp"
#include <algorithm>
#include <qregularexpression.h>

namespace wifi {

bool Network::isEnterprise() const {
  return security.contains("802.1X", Qt::CaseInsensitive) || security.contains("8021x", Qt::CaseInsensitive);
}

QStringList splitTerse(const QString &line) {
  QStringList fields{QString()};

  for (qsizetype i = 0; i < line.size(); ++i) {
    if (line[i] == '\\' && i + 1 < line.size()) {
      fields.back().append(line[++i]);
    } else if (line[i] == ':') {
      fields.append(QString());
    } else {
      fields.back().append(line[i]);
    }
  }

  return fields;
}

std::vector<Network> parseNmcliNetworks(const QString &output) {
  std::vector<Network> networks;

  for (const auto &line : output.split('\n', Qt::SkipEmptyParts)) {
    const auto fields = splitTerse(line);

    if (fields.size() < 8) continue;

    networks.emplace_back(Network{
        .ssid = fields[2],
        .bssid = fields[1],
        .mode = fields[3],
        .channel = fields[4],
        .rate = fields[5],
        .security = fields[7] == "--" ? QString() : fields[7],
        .signal = fields[6].toInt(),
        .inUse = fields[0] == "*",
    });
  }

  std::ranges::stable_sort(networks, [](const Network &a, const Network &b) {
    if (a.inUse != b.inUse) return a.inUse;
    return a.signal > b.signal;
  });

  return networks;
}

std::vector<SavedNetwork> parseNmcliConnections(const QString &output) {
  std::vector<std::pair<qint64, SavedNetwork>> connections;

  for (const auto &line : output.split('\n', Qt::SkipEmptyParts)) {
    const auto fields = splitTerse(line);

    if (fields.size() < 6 || !(fields[2].contains("wireless") || fields[2] == "wifi")) continue;

    connections.emplace_back(fields[5].toLongLong(),
                             SavedNetwork{
                                 .name = fields[0],
                                 .uuid = fields[1],
                                 .type = "Wi-Fi",
                                 .device = fields[3],
                                 .state = fields[4].isEmpty() ? "inactive" : fields[4],
                                 .active = fields[4] == "activated",
                             });
  }

  std::ranges::stable_sort(connections, [](auto &&a, auto &&b) {
    if (a.second.active != b.second.active) return a.second.active;
    return a.first > b.first;
  });

  std::vector<SavedNetwork> networks;
  for (auto &connection : connections) {
    networks.emplace_back(std::move(connection.second));
  }

  return networks;
}

QString parseNmcliWifiDevice(const QString &output) {
  for (const auto &line : output.split('\n', Qt::SkipEmptyParts)) {
    const auto fields = splitTerse(line);
    if (fields.size() >= 2 && fields[1] == "wifi") return fields[0];
  }
  return {};
}

QString stripAnsi(const QString &text) {
  static const QRegularExpression ansi("\x1b\\[[0-9;]*[A-Za-z]");
  return QString(text).remove(ansi);
}

QString Table::value(size_t row, const QString &column) const {
  const auto idx = columns.indexOf(column);
  return row < rows.size() && idx != -1 ? rows[row].value(idx) : QString();
}

QString Table::property(const QString &name) const {
  for (size_t i = 0; i != rows.size(); ++i) {
    if (value(i, "Property") == name) return value(i, "Value");
  }
  return {};
}

/**
 * Tables look like this. Names can contain spaces so cells are read based on where the column starts.
 *
 *        Title
 * ---------------------------
 *   Network name   Security
 * ---------------------------
 *   > My network   psk
 */
Table parseIwctlTable(const QString &output) {
  static const QRegularExpression cellRegex(R"(\S+(?: \S+)*)");
  Table table;
  std::vector<qsizetype> offsets;
  int separators = 0;

  for (const auto &line : stripAnsi(output).split('\n')) {
    if (line.trimmed().isEmpty()) continue;
    if (line.trimmed().startsWith("-----")) {
      ++separators;
      continue;
    }

    // columns are aligned on code points, not on UTF-16 units
    const auto text = line.toStdU32String();

    if (separators == 1) {
      for (const auto &match : cellRegex.globalMatch(line)) {
        table.columns << match.captured();
        offsets.emplace_back(match.capturedStart());
      }
    } else if (separators >= 2) {
      QStringList cells;

      for (size_t i = 0; i != offsets.size(); ++i) {
        const size_t start = std::min<size_t>(offsets[i], text.size());
        const size_t end =
            i + 1 < offsets.size() ? std::min<size_t>(offsets[i + 1], text.size()) : text.size();
        cells << QString::fromStdU32String(text.substr(start, end - start)).trimmed();
      }

      // selection marker, shown before the first column
      const auto prefix = text.substr(0, offsets.empty() ? 0 : std::min<size_t>(offsets[0], text.size()));
      if (prefix.contains(U'>')) cells << ">";

      table.rows.emplace_back(cells);
    }
  }

  return table;
}

static int rssiToPercent(double rssi) { return static_cast<int>(std::clamp(2 * (rssi + 100), 0.0, 100.0)); }

std::vector<Network> parseIwctlNetworks(const QString &output) {
  const auto table = parseIwctlTable(output);
  std::vector<Network> networks;

  for (size_t i = 0; i != table.rows.size(); ++i) {
    const QString ssid = table.value(i, "Network name");
    const QString security = table.value(i, "Security");
    bool ok = false;
    // hundredths of dBm
    const int rssi = table.value(i, "Signal").toInt(&ok);

    if (ssid.isEmpty() || security.isEmpty()) continue;

    networks.emplace_back(Network{
        .ssid = ssid,
        .security = security == "open" ? QString() : security,
        .signal = ok ? rssiToPercent(rssi / 100.0) : 0,
        .inUse = table.rows[i].size() > table.columns.size(),
    });
  }

  return networks;
}

std::vector<SavedNetwork> parseIwctlKnownNetworks(const QString &output) {
  const auto table = parseIwctlTable(output);
  std::vector<SavedNetwork> networks;

  for (size_t i = 0; i != table.rows.size(); ++i) {
    const QString name = table.value(i, "Name");

    if (name.isEmpty()) continue;

    const QString hidden = table.value(i, "Hidden");

    networks.emplace_back(SavedNetwork{
        .name = name,
        .type = "Wi-Fi",
        .state = "inactive",
        .security = table.value(i, "Security"),
        .hidden = hidden.isEmpty() ? "no" : hidden,
        .lastUsed = table.value(i, "Last connected"),
    });
  }

  return networks;
}

QString parseIwctlBssid(const QString &output) {
  static const QRegularExpression mac("(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}");
  return mac.match(output).captured();
}

} // namespace wifi
