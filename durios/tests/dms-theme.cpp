#include "theme/dms-theme.hpp"
#include <catch2/catch_test_macros.hpp>

static QColor colorOf(const ThemeFile::InitData &data, SemanticColor color) {
  return std::get<QColor>(data.semantics.at(color));
}

TEST_CASE("dms kitty theme: dark") {
  const auto data = dms::parseKittyTheme(R"(cursor #c3cd7c
cursor_text_color #2e3400

# comment #ffffff
foreground            #e5e3d6
background            #13140d
selection_background  #c7c9a7
url_color             #c3cd7c
color1   #eb7b6a
color2   garbage
)");

  REQUIRE(data);
  REQUIRE(data->id == "dms");
  REQUIRE(data->variant == ThemeVariant::Dark);
  REQUIRE(data->inherits == "durios-dark");
  REQUIRE(colorOf(*data, SemanticColor::Background) == QColor("#13140d"));
  REQUIRE(colorOf(*data, SemanticColor::Accent) == QColor("#c3cd7c"));
  REQUIRE(colorOf(*data, SemanticColor::AccentForeground) == QColor("#2e3400"));
  REQUIRE(colorOf(*data, SemanticColor::Purple) == QColor("#c7c9a7"));
  REQUIRE(colorOf(*data, SemanticColor::Red) == QColor("#eb7b6a"));
  REQUIRE_FALSE(data->semantics.contains(SemanticColor::Green));
}

TEST_CASE("dms kitty theme: light") {
  const auto data = dms::parseKittyTheme("background #fcfaed\nforeground #1b1c14\nurl_color #5b631e\n");

  REQUIRE(data);
  REQUIRE(data->variant == ThemeVariant::Light);
  REQUIRE(data->inherits == "durios-light");
}

TEST_CASE("dms kitty theme: incomplete file is rejected") {
  REQUIRE_FALSE(dms::parseKittyTheme(""));
  REQUIRE_FALSE(dms::parseKittyTheme("background #13140d\nforeground #e5e3d6\n"));
}
