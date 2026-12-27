#include "nerdfont-icons.hpp"
#include "lib/fzf.hpp"
#include <algorithm>
#include <qfile.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlogging.h>
#include <qregularexpression.h>
#include <qset.h>

static QJsonObject readResource(const QString &path) {
  QFile file(path);

  if (!file.open(QIODevice::ReadOnly)) {
    qCritical() << "Failed to open embedded resource" << path;
    return {};
  }

  return QJsonDocument::fromJson(file.readAll()).object();
}

std::string NerdFontIcon::nerdFontName() const {
  std::string name = "nf-" + id;
  std::ranges::replace(name, '_', '-');
  return name;
}

const NerdFontIcons &NerdFontIcons::instance() {
  static NerdFontIcons icons;
  return icons;
}

NerdFontIcons::NerdFontIcons() {
  static const QRegularExpression wordSeparator("[_-]");
  const auto searchData = readResource(":nerdfont/search-data.json");
  const auto packLabels = searchData.value("packLabels").toObject();
  const auto synonyms = searchData.value("tokenSynonyms").toObject();
  const auto glyphs = readResource(":nerdfont/glyphnames.json");
  QSet<QString> acronyms;

  for (const auto &acronym : searchData.value("acronyms").toArray()) {
    acronyms.insert(acronym.toString());
  }

  for (auto it = packLabels.begin(); it != packLabels.end(); ++it) {
    m_packs.emplace_back(it.key().toStdString(), it.value().toString().toStdString());
  }

  std::ranges::sort(m_packs, {}, &NerdFontPack::label);
  m_icons.reserve(glyphs.size());

  auto formatWord = [&](const QString &word) {
    if (word.size() <= 2 || acronyms.contains(word.toLower())) return word.toUpper();
    return word.at(0).toUpper() + word.sliced(1);
  };

  for (auto it = glyphs.begin(); it != glyphs.end(); ++it) {
    if (it.key() == "METADATA") continue;

    const QString pack = it.key().section('-', 0, 0);
    const QString packLabel = packLabels.value(pack).toString(pack.toUpper());
    const auto words = it.key().section('-', 1).split(wordSeparator, Qt::SkipEmptyParts);
    const auto glyph = it.value().toObject();
    const QString code = glyph.value("code").toString();
    QStringList names;
    QStringList tokens{packLabel, code};

    for (const auto &word : words) {
      names << formatWord(word);
      tokens << word;
      for (const auto &synonym : synonyms.value(word.toLower()).toArray()) {
        tokens << synonym.toString();
      }
    }

    tokens.removeDuplicates();
    m_icons.emplace_back(NerdFontIcon{
        .id = it.key().toStdString(),
        .pack = pack.toStdString(),
        .packLabel = packLabel.toStdString(),
        .displayName = (names.isEmpty() ? formatWord(pack) : names.join(' ')).toStdString(),
        .glyph = glyph.value("char").toString().toStdString(),
        .code = code.toStdString(),
        .searchTokens = tokens.join(' ').toStdString(),
    });
  }
}

const NerdFontIcon *NerdFontIcons::findById(std::string_view id) const {
  auto it = std::ranges::find(m_icons, id, &NerdFontIcon::id);
  return it == m_icons.end() ? nullptr : &*it;
}

std::vector<const NerdFontIcon *> NerdFontIcons::search(std::string_view query, std::string_view pack) const {
  std::vector<Scored<const NerdFontIcon *>> matches;

  for (const auto &icon : m_icons) {
    if (!pack.empty() && icon.pack != pack) continue;

    int score = 1;

    if (!query.empty()) {
      std::initializer_list<fzf::WeightedString> fields = {
          {icon.displayName, 1.0f}, {icon.id, 1.0f}, {icon.searchTokens, 0.7f}};
      score = fzf::defaultMatcher.fuzzy_match_v2_score_query(fields, query);
    }

    if (score > 0) matches.emplace_back(&icon, score);
  }

  std::ranges::sort(matches, [](auto &&a, auto &&b) {
    if (a.score != b.score) return a.score > b.score;
    // shorter names are closer to what was typed
    if (a.data->displayName.size() != b.data->displayName.size() && a.score != 1) {
      return a.data->displayName.size() < b.data->displayName.size();
    }
    return a.data->displayName < b.data->displayName;
  });

  if (matches.size() > MAX_RESULTS) matches.resize(MAX_RESULTS);

  std::vector<const NerdFontIcon *> results;
  results.reserve(matches.size());
  for (const auto &match : matches) {
    results.emplace_back(match.data);
  }

  return results;
}
