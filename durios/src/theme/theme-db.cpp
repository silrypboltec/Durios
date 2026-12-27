#include "theme/theme-db.hpp"
#include "theme/dms-theme.hpp"
#include "theme/theme-file.hpp"
#include "theme/theme-parser.hpp"
#include "durios.hpp"
#include "xdgpp/env/env.hpp"
#include <filesystem>
#include <qfile.h>
#include <qfilesystemwatcher.h>
#include <qlogging.h>

namespace fs = std::filesystem;

ThemeDatabase::ThemeDatabase() : m_watcher(new QFileSystemWatcher) {
  using namespace std::chrono_literals;

  m_searchPaths = defaultSearchPaths();
  reinstallWatches();
  m_watcherDebounce.setInterval(50ms);
  m_watcherDebounce.setSingleShot(true);

  {
    std::error_code ec;
    fs::path localThemes = Omnicast::dataDir() / "themes";
    if (!fs::exists(localThemes, ec)) { fs::create_directories(localThemes, ec); }
  }

  connect(&m_watcherDebounce, &QTimer::timeout, this, &ThemeDatabase::scan);
  connect(m_watcher.get(), &QFileSystemWatcher::directoryChanged, this, &ThemeDatabase::directoryChanged);
  connect(m_watcher.get(), &QFileSystemWatcher::fileChanged, this, [this] { m_watcherDebounce.start(); });
}

void ThemeDatabase::scan() {
  std::error_code ec;
  std::vector<std::shared_ptr<ThemeFile>> themes;
  std::unordered_map<QString, std::shared_ptr<ThemeFile>> mapping;
  auto defaultDark = std::make_shared<ThemeFile>(ThemeFile::duriosDark());
  auto defaultLight = std::make_shared<ThemeFile>(ThemeFile::duriosLight());
  ThemeParser parser;

  themes.emplace_back(defaultDark);
  mapping[defaultDark->id()] = defaultDark;
  themes.emplace_back(defaultLight);
  mapping[defaultLight->id()] = defaultLight;

  const auto loadDmsTheme = [&] {
    QFile file(dms::kittyThemePath());
    // the watch is lost when the file is replaced, so it is added again on every scan
    m_watcher->addPath(file.fileName());
    if (!file.open(QIODevice::ReadOnly)) return;

    auto data = dms::parseKittyTheme(file.readAll());
    if (!data) {
      qWarning() << "Failed to parse DMS theme at" << file.fileName() << data.error();
      return;
    }
    if (mapping.contains(data->id)) return;

    data->path = dms::kittyThemePath();
    auto theme = std::make_shared<ThemeFile>(*data);
    themes.emplace_back(theme);
    mapping[theme->id()] = theme;
  };

  for (const auto &path : m_searchPaths) {
    for (const auto &entry : std::filesystem::directory_iterator(path, ec)) {
      if (entry.is_directory()) continue;
      if (entry.path().extension() != ".toml") continue;
      auto res = parser.parse(entry.path());

      if (!res) {
        qCritical() << "Failed to parse theme file at" << entry.path().c_str() << res.error();
        continue;
      }

      if (mapping.contains(res.value().id())) { continue; }

      for (const auto &diagnostic : parser.diagnostics()) {
        qWarning() << "Warning for theme" << res->id() << ":" << diagnostic.c_str();
      }

      auto file = std::make_shared<ThemeFile>(res.value());
      themes.emplace_back(file);
      mapping[file->id()] = file;
    }
  }

  loadDmsTheme();

  for (const auto theme : themes) {
    if (theme->id() == defaultDark->id() || theme->id() == defaultLight->id()) continue;
    if (auto it = mapping.find(theme->inherits()); it != mapping.end()) {
      theme->setParent(it->second);
    } else {
      qWarning() << "failed to find inherited theme" << theme->inherits() << "falling back to default";
      theme->setParent(theme->variant() == ThemeVariant::Dark ? defaultDark : defaultLight);
    }
    emit themeChanged(*theme);
  }

  m_themes = themes;
}

ThemeDatabase::ThemeList ThemeDatabase::themes() const { return m_themes; }

const ThemeFile *ThemeDatabase::ThemeDatabase::theme(const QString &id) {
  auto pred = [&](const std::shared_ptr<ThemeFile> &file) { return file->id() == id; };
  if (auto it = std::ranges::find_if(m_themes, pred); it != m_themes.end()) return it->get();
  return nullptr;
}

std::vector<std::filesystem::path> ThemeDatabase::defaultSearchPaths() {
  std::vector<std::filesystem::path> paths;
  auto dd = xdgpp::dataDirs();
  auto suffix = fs::path("durios") / "themes";

  paths.reserve(dd.size() + 1);
  paths.emplace_back(xdgpp::dataHome() / suffix);

  for (const auto &dir : dd) {
    fs::path path = dir / suffix;
    if (std::ranges::find(paths, path) == paths.end()) { paths.emplace_back(path); }
  }

  return paths;
}

void ThemeDatabase::scanPath(const std::filesystem::path &path) {}

void ThemeDatabase::directoryChanged(const QString &path) {
  qDebug() << "theme directory changed" << path;
  m_watcherDebounce.start();
}

void ThemeDatabase::reinstallWatches() {
  for (const auto &path : m_watcher->directories()) {
    m_watcher->removePath(path);
  }
  for (const auto &path : searchPaths()) {
    m_watcher->addPath(path.c_str());
  }
  m_watcher->addPath(dms::kittyThemePath().parent_path().c_str());
}
