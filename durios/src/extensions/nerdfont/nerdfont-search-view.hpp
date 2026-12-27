#pragma once
#include "nerdfont-icons.hpp"
#include "ui/views/typed-list-view.hpp"
#include "ui/vlist/common/simple-grid-model.hpp"
#include <qjsonarray.h>

class NerdFontGridModel : public durios::ui::SimpleGridModel<NerdFontIcon, int> {
public:
  void setIcons(std::string name, std::vector<const NerdFontIcon *> icons);

  GridData createItemData(const NerdFontIcon &icon) const override;
  VListModel::StableID stableId(const NerdFontIcon &icon, int sectionId) const override;
  int sectionCount() const override { return 1; }
  int sectionItemCount(int id) const override { return m_icons.size(); }
  NerdFontIcon sectionItemAt(int id, int itemIdx) const override { return *m_icons[itemIdx]; }
  double sectionAspectRatio(int id) const override { return 1; }
  int sectionColumns(int id) const override { return 8; }
  int sectionIdFromIndex(int idx) const override { return idx; }
  std::string_view sectionName(int id) const override { return m_name; }

private:
  std::string m_name;
  std::vector<const NerdFontIcon *> m_icons;
};

class NerdFontSearchView : public TypedListView<NerdFontGridModel> {
public:
  void initialize() override;
  void textChanged(const QString &text) override;

protected:
  std::unique_ptr<ActionPanelState> createActionPanel(const ItemType &icon) const override;
  std::optional<QString> navigationTitle(const ItemType &icon) const override;
  void emptied() override;

private:
  static constexpr const int MAX_RECENTS = 24;

  bool showsRecents() const { return m_pack.empty() && searchText().isEmpty(); }
  std::vector<const NerdFontIcon *> recents() const;
  void addRecent(const QString &id) const;
  void reload();

  std::string m_pack; // empty for all packs
};
