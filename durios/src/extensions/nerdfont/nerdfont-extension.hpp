#pragma once
#include "command-database.hpp"
#include "nerdfont-search-view.hpp"
#include "single-view-command-context.hpp"

class NerdFontSearchCommand : public BuiltinViewCommand<NerdFontSearchView> {
  QString id() const override { return "search"; }
  QString name() const override { return "Search NerdFont Icons"; }
  QString description() const override {
    return "Find Nerd Font icons and copy them to the clipboard. Requires a Nerd Font to be installed.";
  }
  std::vector<QString> keywords() const override { return {"glyph", "icon", "symbol"}; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("text").setBackgroundTint(SemanticColor::Purple);
  }
};

class NerdFontExtension : public BuiltinCommandRepository {
public:
  QString id() const override { return "nerdfont"; }
  QString displayName() const override { return "NerdFonts"; }
  QString description() const override { return "Search Nerd Font icons and copy them to the clipboard"; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("text").setBackgroundTint(SemanticColor::Purple);
  }

  NerdFontExtension() { registerCommand<NerdFontSearchCommand>(); }
};
