#include "nerdfont-search-view.hpp"
#include "clipboard-actions.hpp"
#include "ui/preference-dropdown/preference-dropdown.hpp"
#include "utils.hpp"
#include <format>
#include <qfontdatabase.h>
#include <qtimer.h>

static const QString RECENTS_KEY = "recent-icons";
static const QString ALL_PACKS = "all";

/**
 * Installed font used to preview the glyphs. Any patched font has all of them.
 */
static const QString &previewFontFamily() {
  static const QString family = []() -> QString {
    const auto families = QFontDatabase::families();

    for (const auto &preferred : {"Symbols Nerd Font Mono", "JetBrainsMono Nerd Font Mono"}) {
      if (families.contains(preferred)) return preferred;
    }

    auto it = std::ranges::find_if(families, [](auto &&name) { return name.contains("Nerd Font"); });

    return it == families.end() ? QString() : *it;
  }();

  return family;
}

static ImageURL glyphImage(const NerdFontIcon &icon) {
  const auto svg =
      QString(
          R"(<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256" viewBox="0 0 256 256">)"
          R"(<text x="128" y="180" font-family="%1" font-size="160" text-anchor="middle">&#x%2;</text></svg>)")
          .arg(previewFontFamily().toHtmlEscaped(), icon.code.c_str());

  return ImageURL::rawData(svg.toUtf8(), "image/svg+xml").setFill(SemanticColor::Foreground);
}

// Runs a hook before copying, as the view may be gone once the copy is done.
class CopyNerdFontIconAction : public CopyToClipboardAction {
  std::function<void()> m_beforeCopy;

  void execute(ApplicationContext *ctx) override {
    m_beforeCopy();
    CopyToClipboardAction::execute(ctx);
  }

public:
  CopyNerdFontIconAction(const QString &title, const ImageURL &icon, const std::string &text,
                         const std::function<void()> &beforeCopy)
      : CopyToClipboardAction(Clipboard::Text(text.c_str()), title), m_beforeCopy(beforeCopy) {
    m_icon = icon;
  }
};

void NerdFontGridModel::setIcons(std::string name, std::vector<const NerdFontIcon *> icons) {
  m_name = std::move(name);
  m_icons = std::move(icons);
  emit dataChanged();
}

NerdFontGridModel::GridData NerdFontGridModel::createItemData(const NerdFontIcon &icon) const {
  return {.icon = glyphImage(icon),
          .title = QString::fromStdString(icon.displayName),
          .tooltip = QString::fromStdString(icon.nerdFontName())};
}

durios::ui::VListModel::StableID NerdFontGridModel::stableId(const NerdFontIcon &icon, int sectionId) const {
  return hash(icon.id);
}

void NerdFontSearchView::initialize() {
  TypedListView::initialize();
  m_list->setMargins(QMargins(20, 10, 20, 10));
  setSearchPlaceholderText("Search Nerd Font icons...");

  auto filter = new PreferenceDropdown;
  std::vector<Preference::DropdownData::Option> options{{"All icon packs", ALL_PACKS}};

  for (const auto &pack : NerdFontIcons::instance().packs()) {
    options.emplace_back(pack.label.c_str(), pack.id.c_str());
  }

  filter->setOptions(options);
  filter->setValue(ALL_PACKS);
  filter->setMinimumWidth(200);
  connect(filter, &SelectorInput::selectionChanged, this, [this](const SelectorInput::AbstractItem &item) {
    m_pack = item.id() == ALL_PACKS ? "" : item.id().toStdString();
    reload();
  });
  setSearchAccessory(filter);

  setModel(new NerdFontGridModel);
  reload();
}

void NerdFontSearchView::textChanged(const QString &text) { reload(); }

void NerdFontSearchView::reload() {
  const auto &icons = NerdFontIcons::instance();

  if (showsRecents()) {
    m_model->setIcons("Recently Copied", recents());
  } else {
    auto pack = std::ranges::find(icons.packs(), m_pack, &NerdFontPack::id);
    auto results = icons.search(searchText().toStdString(), m_pack);

    m_model->setIcons(pack == icons.packs().end() ? "All icon packs" : pack->label, std::move(results));
  }

  m_list->selectFirst();
  // the reason why there is nothing to show may have changed
  if (m_model->isEmpty()) selectionChanged({});
}

void NerdFontSearchView::emptied() {
  if (previewFontFamily().isEmpty()) {
    m_emptyView->setTitle("No Nerd Font installed");
    m_emptyView->setDescription("Icons can be searched and copied, but previews need a Nerd Font.");
    m_emptyView->setIcon(ImageURL::builtin("warning"));
    return;
  }

  m_emptyView->setTitle(showsRecents() ? "Start searching" : "No icons found");
  m_emptyView->setDescription(showsRecents() ? "Type to search for icons"
                                             : "Try a different search term or pick another icon pack");
  m_emptyView->setIcon(ImageURL::builtin("magnifying-glass"));
}

std::optional<QString> NerdFontSearchView::navigationTitle(const ItemType &icon) const {
  return QString("%1 (%2)").arg(icon.displayName.c_str(), icon.packLabel.c_str());
}

std::vector<const NerdFontIcon *> NerdFontSearchView::recents() const {
  std::vector<const NerdFontIcon *> icons;

  for (const auto &id : command()->storage().getItem(RECENTS_KEY).toArray()) {
    if (auto icon = NerdFontIcons::instance().findById(id.toString().toStdString())) {
      icons.emplace_back(icon);
    }
  }

  return icons;
}

void NerdFontSearchView::addRecent(const QString &id) const {
  auto storage = command()->storage();
  QJsonArray ids{id};

  for (const auto &recent : storage.getItem(RECENTS_KEY).toArray()) {
    if (ids.size() == MAX_RECENTS) break;
    if (recent.toString() != id) ids.append(recent);
  }

  storage.setItem(RECENTS_KEY, ids);
}

std::unique_ptr<ActionPanelState> NerdFontSearchView::createActionPanel(const ItemType &icon) const {
  auto self = const_cast<NerdFontSearchView *>(this);
  auto panel = std::make_unique<ListActionPanelState>();
  auto section = panel->createSection();
  auto copy = [&](const QString &title, const char *actionIcon, const std::string &text) {
    auto action = new CopyNerdFontIconAction(title, ImageURL::builtin(actionIcon), text,
                                             [self, id = QString::fromStdString(icon.id)]() {
                                               self->addRecent(id);
                                               // reloading right now would delete the running action
                                               QTimer::singleShot(0, self, [self]() {
                                                 if (self->showsRecents()) self->reload();
                                               });
                                             });
    section->addAction(action);
    return action;
  };

  std::string hex = icon.code;
  std::ranges::transform(hex, hex.begin(), [](unsigned char c) { return std::toupper(c); });

  copy("Copy glyph", "copy-clipboard", icon.glyph)->setShortcut(Keybind::CopyAction);
  copy("Copy Nerd Font name", "hashtag", icon.nerdFontName())->setShortcut(Keybind::CopyNameAction);
  copy("Copy identifier", "blank-document", icon.id);
  copy("Copy Unicode codepoint", "terminal", "0x" + hex);
  copy("Copy HTML entity", "globe-01", std::format("&#x{};", icon.code));

  if (showsRecents()) {
    auto clear = new StaticAction("Clear recently copied icons", ImageURL::builtin("trash"), [self]() {
      self->command()->storage().removeItem(RECENTS_KEY);
      QTimer::singleShot(0, self, [self]() { self->reload(); });
    });

    clear->setStyle(AbstractAction::Style::Danger);
    clear->setShortcut(Keybind::DangerousRemoveAction);
    panel->createSection("Recent icons")->addAction(clear);
  }

  return panel;
}
