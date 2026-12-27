#pragma once
#include "wifi-client.hpp"
#include "ui/views/typed-list-view.hpp"

/**
 * Behavior shared by the lists that show the result of a wifi command.
 */
template <typename T> class WifiListView : public FilteredTypedListView<T> {
protected:
  using DataSet = typename FilteredTypedListView<T>::DataSet;

  // created on first use: the list can report that it is empty before the view is fully initialized
  wifi::Client &client() const;

  virtual void fetch(const wifi::Client::Callback<std::vector<T>> &fn) = 0;
  virtual QString sectionTitle() const = 0;
  virtual QString emptyTitle() const = 0;
  virtual QString emptyDescription() const = 0;
  virtual void addGlobalActions(ActionPanelSectionState &section) const {}

  void reload();
  AbstractAction *createRefreshAction() const;

  /**
   * Run a client operation with toasts to report progress, then refresh the list.
   */
  void perform(const QString &progress, const QString &success, const QString &failure,
               const std::function<void(const wifi::Client::Callback<void> &)> &operation) const;

private:
  DataSet initializeDataSet() override { return {}; }
  void onActivate() override { reload(); }
  void emptied() override;

  mutable std::unique_ptr<wifi::Client> m_client;
  QString m_error;
  bool m_loaded = false;
};

class ScanWifiView : public WifiListView<wifi::Network> {
  void fetch(const wifi::Client::Callback<std::vector<wifi::Network>> &fn) override;
  QString sectionTitle() const override { return "Available Networks"; }
  QString emptyTitle() const override { return "No Networks Found"; }
  QString emptyDescription() const override {
    return "No Wi-Fi networks were found. Make sure Wi-Fi is enabled.";
  }
  QString initialSearchPlaceholderText() const override { return "Search Wi-Fi networks..."; }
  void addGlobalActions(ActionPanelSectionState &section) const override;

  FilteredItemData mapFilteredData(const wifi::Network &network) const override;
  std::unique_ptr<ActionPanelState> createActionPanel(const wifi::Network &network) const override;
  QWidget *generateDetail(const wifi::Network &network) const override;

  void connectTo(const wifi::Network &network) const;
};

class SavedWifiView : public WifiListView<wifi::SavedNetwork> {
  void fetch(const wifi::Client::Callback<std::vector<wifi::SavedNetwork>> &fn) override;
  QString sectionTitle() const override { return "Saved Networks"; }
  QString emptyTitle() const override { return "No Saved Networks"; }
  QString emptyDescription() const override {
    return "No saved Wi-Fi networks found. Connect to a network first to save it.";
  }
  QString initialSearchPlaceholderText() const override { return "Search saved networks..."; }

  FilteredItemData mapFilteredData(const wifi::SavedNetwork &network) const override;
  std::unique_ptr<ActionPanelState> createActionPanel(const wifi::SavedNetwork &network) const override;
  QWidget *generateDetail(const wifi::SavedNetwork &network) const override;
};
