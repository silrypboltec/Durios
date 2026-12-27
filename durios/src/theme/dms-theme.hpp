#pragma once
#include "theme/theme-file.hpp"
#include <expected>
#include <filesystem>
#include <qbytearray.h>
#include <string>

/**
 * Theme derived from the kitty color scheme that DankMaterialShell generates with matugen.
 */
namespace dms {

std::filesystem::path kittyThemePath();

std::expected<ThemeFile::InitData, std::string> parseKittyTheme(const QByteArray &content);

} // namespace dms
