#pragma once
#include "io-image-loader.hpp"
#include "ui/image/image.hpp"
#include <memory>
#include <qbytearray.h>

class DataUriImageLoader : public AbstractImageLoader {
  QByteArray m_data;
  std::unique_ptr<IODeviceImageLoader> m_loader;

  void render(const RenderConfig &config) override;

public:
  DataUriImageLoader(const QString &url);
};
