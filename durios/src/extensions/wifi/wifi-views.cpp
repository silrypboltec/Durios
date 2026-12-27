#include "wifi-views.hpp"
#include "clipboard-actions.hpp"
#include "services/toast/toast-service.hpp"
#include "ui/detail/detail-widget.hpp"
#include "ui/form/password-input.hpp"
#include "ui/preference-dropdown/preference-dropdown.hpp"
#include "ui/typography/typography.hpp"
#include "ui/views/form-view.hpp"
#include "utils/layout.hpp"
#include <qpointer.h>

using namespace wifi;

static std::unique_ptr<Client> clientForView(const BaseView *view, QObject *owner) {
  return Client::create(view->command()->preferenceValues().value("network-cli-tool").toString(), owner);
}

static QString networkName(const Network &network) {
  return network.ssid.isEmpty() ? "Hidden Network" : network.ssid;
}

static DetailWidget *createDetail(const QString &title, const std::vector<MetadataItem> &metadata) {
  auto detail = new DetailWidget;

  detail->setContent(VStack()
                         .addTitle(title, SemanticColor::Foreground, Qt::AlignLeft)
                         .margins(20)
                         .addStretch()
                         .buildWidget());
  detail->setMetadata(metadata);
  return detail;
}

/**
 * Connect to a visible network that requires credentials, or to a hidden network if no network is provided.
 */
class WifiCredentialsForm : public ManagedFormView {
  std::optional<Network> m_network;
  std::unique_ptr<Client> m_client;
  BaseInput *m_ssid = new BaseInput;
  PreferenceDropdown *m_security = new PreferenceDropdown;
  BaseInput *m_username = new BaseInput;
  PasswordInput *m_password = new PasswordInput;
  FormField *m_usernameField = nullptr;
  FormField *m_passwordField = nullptr;

  QString submitTitle() const override { return "Connect"; }
  QString initialNavigationTitle() const override {
    return m_network ? QString("Connect to %1").arg(networkName(*m_network)) : "Connect to Hidden Network";
  }

  HiddenSecurity security() const {
    if (m_network) return m_network->isEnterprise() ? HiddenSecurity::Enterprise : HiddenSecurity::Psk;

    const QString id = m_security->value() ? m_security->value()->id() : "";
    if (id == "psk") return HiddenSecurity::Psk;
    if (id == "8021x") return HiddenSecurity::Enterprise;
    return HiddenSecurity::Open;
  }

  void updateFields() {
    m_usernameField->setVisible(security() == HiddenSecurity::Enterprise);
    m_passwordField->setVisible(security() != HiddenSecurity::Open);
  }

  void initializeForm() override {
    m_client = clientForView(this, this);
    m_ssid->setPlaceholderText("Network name");
    m_username->setPlaceholderText("Login username");
    m_password->setPlaceholderText("Network password");

    if (m_network) {
      m_ssid->hide();
      m_security->hide();
      m_ssid->setParent(this);
      m_security->setParent(this);
    } else {
      m_security->setOptions(
          {{"Open", "open"}, {"WPA/WPA2/PSK", "psk"}, {"WPA2-Enterprise (802.1X)", "8021x"}});
      m_security->setValue("open");
      connect(m_security, &SelectorInput::selectionChanged, this, [this](auto &&) { updateFields(); });
      form()->addField("SSID", m_ssid);
      form()->addField("Security", m_security);
    }

    m_usernameField = form()->addField("Username", m_username);
    m_passwordField = form()->addField("Password", m_password);
    updateFields();
  }

  void onSubmit() override {
    auto toast = context()->services->toastService();
    const QString ssid = m_network ? m_network->ssid : m_ssid->text();
    const auto security = this->security();
    const Credentials credentials{
        .username = security == HiddenSecurity::Enterprise ? m_username->text() : QString(),
        .password = security == HiddenSecurity::Open ? QString() : m_password->text()};

    if (ssid.isEmpty()) return toast->failure("Please enter a network name");
    if (security == HiddenSecurity::Enterprise && credentials.username.isEmpty()) {
      return toast->failure("Please enter a username");
    }
    if (security != HiddenSecurity::Open && credentials.password.isEmpty()) {
      return toast->failure("Please enter a password");
    }

    auto done = [this, toast, ssid](const Client::Result<void> &result) {
      if (!result) return toast->failure(QString("Connection failed: %1").arg(result.error()));
      toast->success(QString("Connected to %1").arg(ssid));
      popSelf();
    };

    toast->dynamic(QString("Connecting to %1...").arg(ssid));

    if (m_network) return m_client->connectTo(*m_network, credentials, done);
    m_client->connectToHidden(ssid, security, credentials, done);
  }

public:
  explicit WifiCredentialsForm(const std::optional<Network> &network = {}) : m_network(network) {}
};

template <typename T> Client &WifiListView<T>::client() const {
  if (!m_client) m_client = clientForView(this, const_cast<WifiListView<T> *>(this));
  return *m_client;
}

template <typename T> void WifiListView<T>::reload() {
  this->setLoading(true);
  fetch([this](const Client::Result<std::vector<T>> &result) {
    this->setLoading(false);
    m_loaded = true;
    m_error = result ? QString() : result.error();

    DataSet data;
    if (result && !result->empty()) {
      data = {{.name = QString("%1 (%2)").arg(sectionTitle()).arg(result->size()).toStdString(),
               .items = *result}};
    }

    this->setDataSet(data);
    if (data.empty()) this->selectionChanged({});
  });
}

template <typename T> void WifiListView<T>::emptied() {
  const bool failed = !m_error.isEmpty();
  const bool filtered = !failed && !this->searchText().isEmpty();
  auto panel = std::make_unique<ListActionPanelState>();
  auto section = panel->createSection();

  this->m_emptyView->setTitle(failed ? "Failed to Load Networks" : filtered ? "No results" : emptyTitle());
  this->m_emptyView->setDescription(failed     ? m_error
                                    : filtered ? "No network matches your search"
                                               : emptyDescription());
  this->m_emptyView->setIcon(ImageURL::builtin(failed ? "warning" : "wifi"));

  if (!m_loaded) {
    this->m_emptyView->setTitle("Loading networks...");
    this->m_emptyView->setDescription("");
  }

  section->addAction(createRefreshAction());
  addGlobalActions(*section);
  this->setActions(std::move(panel));
}

template <typename T> AbstractAction *WifiListView<T>::createRefreshAction() const {
  auto self = const_cast<WifiListView<T> *>(this);
  auto refresh =
      new StaticAction("Refresh", ImageURL::builtin("arrow-clockwise"), [self]() { self->reload(); });

  refresh->setShortcut(Keybind::RefreshAction);
  return refresh;
}

template <typename T>
void WifiListView<T>::perform(const QString &progress, const QString &success, const QString &failure,
                              const std::function<void(const Client::Callback<void> &)> &operation) const {
  auto self = const_cast<WifiListView<T> *>(this);
  auto toast = this->context()->services->toastService();

  toast->dynamic(progress);
  operation([=](const Client::Result<void> &result) {
    if (result) {
      toast->success(success);
    } else {
      toast->failure(QString("%1: %2").arg(failure, result.error()));
    }
    self->reload();
  });
}

template class WifiListView<Network>;
template class WifiListView<SavedNetwork>;

/* available networks */

void ScanWifiView::fetch(const Client::Callback<std::vector<Network>> &fn) { client().scan(fn); }

static ImageURL signalIcon(int signal) {
  const char *name = signal >= 90   ? "full-signal"
                     : signal >= 70 ? "signal-3"
                     : signal >= 50 ? "signal-2"
                     : signal >= 30 ? "signal-1"
                                    : "signal-0";
  return ImageURL::builtin(name);
}

FilteredItemData ScanWifiView::mapFilteredData(const Network &network) const {
  return {
      .id = QString("%1-%2").arg(network.bssid, network.ssid).toStdString(),
      .title = networkName(network).toStdString(),
      .icon = network.inUse ? ImageURL::builtin("check-circle").setFill(SemanticColor::Green)
                            : signalIcon(network.signal),
      .accessories = {{.tooltip = network.isOpen() ? "Open" : network.security,
                       .icon = ImageURL::builtin(network.isOpen() ? "lock-unlocked" : "lock")}},
  };
}

QWidget *ScanWifiView::generateDetail(const Network &network) const {
  std::vector<MetadataItem> metadata;
  auto add = [&](const QString &title, const QString &text) {
    if (!text.isEmpty()) metadata.emplace_back(MetadataLabel{.text = text, .title = title});
  };

  add("Signal Strength", QString("%1%").arg(network.signal));
  add("Rate", network.rate);
  add("Security", network.isOpen() ? "Open" : network.security);
  add("Channel", network.channel);
  metadata.emplace_back(MetadataSeparator{});
  add("BSSID", network.bssid);
  add("Mode", network.mode);

  if (network.inUse) {
    metadata.emplace_back(
        MetadataLabel{.text = "Connected",
                      .title = "Status",
                      .icon = ImageURL::builtin("check-circle").setFill(SemanticColor::Green)});
  }

  return createDetail(networkName(network), metadata);
}

void ScanWifiView::connectTo(const Network &network) const {
  auto self = const_cast<ScanWifiView *>(this);

  if (network.ssid.isEmpty()) {
    context()->services->toastService()->failure("Can't connect to a network without a name");
    return;
  }

  auto connectNow = [this, network]() {
    perform(QString("Connecting to %1...").arg(network.ssid), QString("Connected to %1").arg(network.ssid),
            "Connection failed", [this, network](auto &&fn) { client().connectTo(network, {}, fn); });
  };

  if (network.isOpen()) return connectNow();

  // only ask for credentials if the network is not known already
  client().savedNetworks([=](const Client::Result<std::vector<SavedNetwork>> &saved) {
    if (saved && std::ranges::contains(*saved, network.ssid, &SavedNetwork::name)) return connectNow();
    self->context()->navigation->pushView(new WifiCredentialsForm(network));
  });
}

void ScanWifiView::addGlobalActions(ActionPanelSectionState &section) const {
  if (!client().isIwd()) return;

  auto hidden =
      new StaticAction("Connect to hidden network", ImageURL::builtin("wifi"),
                       [](ApplicationContext *ctx) { ctx->navigation->pushView(new WifiCredentialsForm); });

  hidden->setShortcut(Keybind::NewAction);
  section.addAction(hidden);
}

std::unique_ptr<ActionPanelState> ScanWifiView::createActionPanel(const Network &network) const {
  auto panel = std::make_unique<ListActionPanelState>();
  auto section = panel->createSection();

  if (network.inUse) {
    section->addAction(new StaticAction("Disconnect", ImageURL::builtin("x-mark-circle"), [this]() {
      perform("Disconnecting...", "Disconnected", "Failed to disconnect",
              [this](auto &&fn) { client().disconnect(fn); });
    }));
  } else {
    section->addAction(
        new StaticAction("Connect", ImageURL::builtin("wifi"), [this, network]() { connectTo(network); }));
  }

  auto copySsid = new CopyToClipboardAction(Clipboard::Text(network.ssid), "Copy SSID");
  copySsid->setShortcut(Keybind::CopyAction);
  section->addAction(copySsid);

  if (!network.bssid.isEmpty()) {
    auto copyBssid = new CopyToClipboardAction(Clipboard::Text(network.bssid), "Copy BSSID");
    copyBssid->setShortcut(Keybind::CopyNameAction);
    section->addAction(copyBssid);
  }

  section->addAction(createRefreshAction());
  addGlobalActions(*section);

  return panel;
}

/* saved networks */

void SavedWifiView::fetch(const Client::Callback<std::vector<SavedNetwork>> &fn) {
  client().savedNetworks(fn);
}

FilteredItemData SavedWifiView::mapFilteredData(const SavedNetwork &network) const {
  auto icon = ImageURL::builtin("circle").setFill(SemanticColor::TextMuted);

  if (network.active) {
    icon = ImageURL::builtin("check-circle").setFill(SemanticColor::Green);
  } else if (network.state == "activating") {
    icon = ImageURL::builtin("clock").setFill(SemanticColor::Orange);
  }

  return {
      .id = (network.uuid.isEmpty() ? network.name : network.uuid).toStdString(),
      .title = network.name.toStdString(),
      .icon = icon,
  };
}

QWidget *SavedWifiView::generateDetail(const SavedNetwork &network) const {
  std::vector<MetadataItem> metadata;
  auto add = [&](const QString &title, const QString &text) {
    if (!text.isEmpty()) metadata.emplace_back(MetadataLabel{.text = text, .title = title});
  };

  add("Type", network.type);
  add("Device", network.device.isEmpty() ? "No device" : network.device);
  add("State", network.state);
  add("Security", network.security);
  metadata.emplace_back(MetadataSeparator{});
  add("UUID", network.uuid);
  if (network.autoConnect) add("Auto Connect", *network.autoConnect ? "yes" : "no");
  add("Hidden", network.hidden);
  add("Last Used", network.lastUsed);

  return createDetail(network.name, metadata);
}

std::unique_ptr<ActionPanelState> SavedWifiView::createActionPanel(const SavedNetwork &network) const {
  auto panel = std::make_unique<ListActionPanelState>();
  auto section = panel->createSection();
  const QString name = network.name;

  if (network.active) {
    section->addAction(new StaticAction("Disconnect", ImageURL::builtin("x-mark-circle"), [this]() {
      perform("Disconnecting...", "Disconnected", "Failed to disconnect",
              [this](auto &&fn) { client().disconnect(fn); });
    }));
  } else {
    section->addAction(new StaticAction("Connect", ImageURL::builtin("wifi"), [this, network, name]() {
      perform(QString("Connecting to %1...").arg(name), QString("Connected to %1").arg(name),
              "Connection failed", [this, network](auto &&fn) { client().connectToSaved(network, fn); });
    }));
  }

  if (network.autoConnect) {
    const bool next = !*network.autoConnect;
    section->addAction(new StaticAction(
        next ? "Enable auto connect" : "Disable auto connect", ImageURL::builtin("repeat"),
        [this, network, next]() {
          perform("Updating auto connect...", next ? "Auto connect enabled" : "Auto connect disabled",
                  "Failed to update auto connect",
                  [this, network, next](auto &&fn) { client().setAutoConnect(network, next, fn); });
        }));
  }

  auto copyName = new CopyToClipboardAction(Clipboard::Text(name), "Copy network name");
  copyName->setShortcut(Keybind::CopyAction);
  section->addAction(copyName);

  if (!network.uuid.isEmpty()) {
    auto copyUuid = new CopyToClipboardAction(Clipboard::Text(network.uuid), "Copy UUID");
    copyUuid->setShortcut(Keybind::CopyNameAction);
    section->addAction(copyUuid);
  }

  section->addAction(createRefreshAction());

  auto forget = new StaticAction(
      "Forget network", ImageURL::builtin("trash"), [this, network, name](ApplicationContext *ctx) {
        ctx->navigation->confirmAlert(
            QString("Forget %1?").arg(name), "Its password will have to be entered again to reconnect.",
            [self = QPointer<const SavedWifiView>(this), network, name]() {
              if (!self) return;
              self->perform(QString("Forgetting %1...").arg(name), QString("%1 forgotten").arg(name),
                            "Failed to forget network",
                            [self, network](auto &&fn) { self->client().forget(network, fn); });
            });
      });

  forget->setStyle(AbstractAction::Style::Danger);
  forget->setShortcut(Keybind::RemoveAction);
  panel->createSection()->addAction(forget);

  return panel;
}
