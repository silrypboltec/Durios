#include "extensions/wifi/wifi-parsers.hpp"
#include <catch2/catch_test_macros.hpp>

using namespace wifi;

TEST_CASE("terse fields are unescaped") {
  REQUIRE(splitTerse(R"(a\:b:c\\d::)") == QStringList{"a:b", R"(c\d)", "", ""});
}

TEST_CASE("nmcli networks: connected first, then by signal") {
  const auto networks = parseNmcliNetworks(R"( :AA\:AA\:AA\:AA\:AA\:AA:Cafe\: free:Infra:1:130 Mbit/s:80:
*:BB\:BB\:BB\:BB\:BB\:BB:Home:Infra:36:270 Mbit/s:60:WPA2
 :CC\:CC\:CC\:CC\:CC\:CC::Infra:6:54 Mbit/s:90:WPA2 802.1X
garbage
)");

  REQUIRE(networks.size() == 3);
  REQUIRE(networks[0].ssid == "Home");
  REQUIRE(networks[0].inUse);
  REQUIRE(networks[0].bssid == "BB:BB:BB:BB:BB:BB");
  REQUIRE(networks[1].ssid.isEmpty());
  REQUIRE(networks[1].isEnterprise());
  REQUIRE(networks[2].ssid == "Cafe: free");
  REQUIRE(networks[2].isOpen());
  REQUIRE(networks[2].signal == 80);
}

TEST_CASE("nmcli connections: only wireless ones, most recent first") {
  const auto saved = parseNmcliConnections("Old:u1:802-11-wireless:::100\n"
                                           "Wired:u2:802-3-ethernet:eth0:activated:300\n"
                                           "New:u3:802-11-wireless:::200\n"
                                           "Current:u4:802-11-wireless:wlan0:activated:50\n");

  REQUIRE(saved.size() == 3);
  REQUIRE(saved[0].name == "Current");
  REQUIRE(saved[0].active);
  REQUIRE(saved[1].name == "New");
  REQUIRE(saved[1].state == "inactive");
  REQUIRE(saved[2].uuid == "u1");
}

TEST_CASE("nmcli wifi device ignores p2p devices") {
  REQUIRE(parseNmcliWifiDevice("eth0:ethernet\np2p-dev-wlan0:wifi-p2p\nwlan0:wifi\n") == "wlan0");
  REQUIRE(parseNmcliWifiDevice("eth0:ethernet\n").isEmpty());
}

static const QString IWCTL_NETWORKS =
    "                               Available networks                             \n"
    "--------------------------------------------------------------------------------\n"
    "\x1b[1;90m      Network name                      Security            Signal\x1b[0m\n"
    "--------------------------------------------------------------------------------\n"
    "\x1b[0m  \x1b[1;90m> \x1b[0m  Home  network                     psk                 -4500   \n"
    "      Café                              open                -10000  \n"
    "      Corp                              8021x               -7000   \n"
    "\n";

TEST_CASE("iwctl networks") {
  const auto networks = parseIwctlNetworks(IWCTL_NETWORKS);

  REQUIRE(networks.size() == 3);
  REQUIRE(networks[0].ssid == "Home  network");
  REQUIRE(networks[0].inUse);
  REQUIRE(networks[0].security == "psk");
  REQUIRE(networks[0].signal == 100);
  REQUIRE(networks[1].ssid == QString::fromUtf8("Café"));
  REQUIRE(networks[1].isOpen());
  REQUIRE_FALSE(networks[1].inUse);
  REQUIRE(networks[1].signal == 0);
  REQUIRE(networks[2].isEnterprise());
  REQUIRE(networks[2].signal == 60);
}

TEST_CASE("iwctl known networks and properties") {
  const auto known = parseIwctlKnownNetworks(
      "                                 Known Networks                               \n"
      "--------------------------------------------------------------------------------\n"
      "  Name                              Security     Hidden     Last connected     \n"
      "--------------------------------------------------------------------------------\n"
      "\x1b[0m  Home                              psk                     Dec 1, 10:00 AM    \n"
      "  Secret place                      psk          yes        Nov 3,  9:00 AM    \n");

  REQUIRE(known.size() == 2);
  REQUIRE(known[0].hidden == "no");
  REQUIRE(known[0].lastUsed == "Dec 1, 10:00 AM");
  REQUIRE(known[1].name == "Secret place");
  REQUIRE(known[1].hidden == "yes");

  const auto properties =
      parseIwctlTable("                                 Station: wlan0                               \n"
                      "--------------------------------------------------------------------------------\n"
                      "  Settable  Property              Value                                        \n"
                      "--------------------------------------------------------------------------------\n"
                      "            State                 connected                                    \n"
                      "            Connected network     Home                                         \n"
                      "         *  AutoConnect           yes                                          \n");

  REQUIRE(properties.property("Connected network") == "Home");
  REQUIRE(properties.property("AutoConnect") == "yes");
  REQUIRE(properties.property("Nope").isEmpty());
}

TEST_CASE("empty output does not crash") {
  REQUIRE(parseIwctlNetworks("").empty());
  REQUIRE(parseIwctlNetworks("No networks available\n").empty());
  REQUIRE(parseNmcliNetworks("").empty());
  REQUIRE(parseIwctlTable("").value(0, "Name").isEmpty());
}
