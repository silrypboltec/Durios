#pragma once
#include "services/extension-store/durios-store.hpp"
#include "ui/views/list-view.hpp"
#include <qboxlayout.h>
#include <qnamespace.h>
#include <qwidget.h>
#include <QFutureWatcher>

class DuriosStoreListingView : public ListView {
public:
  void initialize() override;
  DuriosStoreListingView();

private:
  void refresh();
  void handleDebounce();
  void textChanged(const QString &text) override;
  void handleFinishedQuery();
  void handleFinishedPage();

  DuriosStoreService *m_store = nullptr;
  QFutureWatcher<DuriosStore::ListResult> m_listResultWatcher;
  QFutureWatcher<DuriosStore::ListResult> m_queryResultWatcher;
  QString lastQueryText;
  QTimer m_debounce;
};
