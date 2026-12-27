#include "data-uri-image-loader.hpp"
#include "data-uri/data-uri.hpp"

DataUriImageLoader::DataUriImageLoader(const QString &url) : m_data(DataUri(url).decodeContent()) {}

void DataUriImageLoader::render(const RenderConfig &config) {
  // the loader consumes its data, so every render needs a new one
  m_loader = std::make_unique<IODeviceImageLoader>(m_data);
  m_loader->forwardSignals(this);
  m_loader->render(config);
}
