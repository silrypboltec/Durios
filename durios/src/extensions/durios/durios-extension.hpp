#include "command-database.hpp"
#include "ui/image/url.hpp"
#include "durios.hpp"
#include <qsqlquery.h>
#include <qurlquery.h>

class DuriosExtension : public BuiltinCommandRepository {
  QString id() const override { return "core"; }
  QString displayName() const override { return "Durios"; }
  QString description() const override { return "General durios-related commands."; }
  ImageURL iconUrl() const override {
    return ImageURL::builtin("durios").setBackgroundTint(Omnicast::ACCENT_COLOR);
  }

public:
  DuriosExtension();
};
