#pragma once
#include "common/scored.hpp"
#include <string>
#include <string_view>
#include <vector>

struct NerdFontIcon {
  std::string id; // e.g md-account_box
  std::string pack;
  std::string packLabel;
  std::string displayName;
  std::string glyph;
  std::string code; // lowercase hex codepoint
  std::string searchTokens;

  std::string nerdFontName() const;
};

struct NerdFontPack {
  std::string id;
  std::string label;
};

/**
 * Icons published by the nerd-fonts project, read from the data embedded in the binary.
 */
class NerdFontIcons {
public:
  static constexpr const size_t MAX_RESULTS = 200;

  static const NerdFontIcons &instance();

  const std::vector<NerdFontPack> &packs() const { return m_packs; }
  const NerdFontIcon *findById(std::string_view id) const;

  /**
   * Best matches first. An empty pack searches in every pack.
   * An empty query lists the content of the pack, sorted by name.
   */
  std::vector<const NerdFontIcon *> search(std::string_view query, std::string_view pack = {}) const;

private:
  NerdFontIcons();

  std::vector<NerdFontIcon> m_icons;
  std::vector<NerdFontPack> m_packs;
};
