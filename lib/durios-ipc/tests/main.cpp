#include <catch2/catch_test_macros.hpp>
#include <ostream>
#include "durios-ipc/client.hpp"
#include "durios-ipc/ipc.hpp"

TEST_CASE("test") {
  auto client = ipc::Client<ipc::CliSchema>::make().value();

  auto err = client.request<ipc::Deeplink>({.url = "durios://toggle"});

  REQUIRE(true);
}
