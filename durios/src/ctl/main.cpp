// Minimal client for window keybinds. The main binary links Qt and friends, which costs ~90ms of
// dynamic loading per invocation before it can send anything to the server.
#include <algorithm>
#include <array>
#include <iostream>
#include <string>
#include <string_view>
#include "durios-ipc/client.hpp"

int main(int argc, char **argv) {
  constexpr std::array<std::string_view, 3> commands{"open", "close", "toggle"};

  if (argc != 2 || !std::ranges::contains(commands, std::string_view(argv[1]))) {
    std::cerr << "Usage: durios-ctl <open|close|toggle>\n";
    return 2;
  }

  if (auto res = ipc::CliClient::deeplink("durios://" + std::string(argv[1])); !res) {
    std::cerr << "Failed to " << argv[1] << ": " << res.error() << "\n";
    return 1;
  }

  return 0;
}
