#include <QtTest/QtTest>

#include <QApplication>
#include <QImage>
#include <QLabel>
#include <QListWidget>
#include <QPalette>
#include <QPixmap>
#include <QStandardPaths>
#include <QScrollArea>
#include <QToolButton>
#include <QWebEngineView>

#include "BrowserTab.h"
#include "BrowserWorkspace.h"
#include "MainWindow.h"
#include "ProfileManagementDialog.h"
#include "ProfileSelectionDialog.h"
#include "Provider.h"
#include "ProviderRegistry.h"
#include "ProviderSelectionDialog.h"
#include "SettingsDialog.h"
#include "SettingsManager.h"
#include "Sidebar.h"
#include "TabStore.h"
#include "Theme.h"
#include "ThemedMessageBox.h"
#include "ToolbarIcons.h"

#include <QPushButton>
#include <cmath>
#include <memory>

namespace {

double lightPixelFraction(const QPixmap& pixmap, int threshold) {
  const QImage image = pixmap.toImage();
  int light = 0;
  int total = 0;
  for (int y = 0; y < image.height(); y += 2) {
    for (int x = 0; x < image.width(); x += 2) {
      const QColor colour = image.pixelColor(x, y);
      if (colour.lightness() > threshold) {
        ++light;
      }
      ++total;
    }
  }
  return total == 0 ? 0.0 : static_cast<double>(light) / total;
}

int maxIconLuminance(const QPixmap& pixmap) {
  const QImage image = pixmap.toImage();
  int maximum = 0;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      const QColor colour = image.pixelColor(x, y);
      if (colour.alpha() > 24) {
        maximum = qMax(maximum, colour.lightness());
      }
    }
  }
  return maximum;
}

int opaquePixelCount(const QPixmap& pixmap) {
  const QImage image = pixmap.toImage();
  int count = 0;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      if (image.pixelColor(x, y).alpha() > 24) {
        ++count;
      }
    }
  }
  return count;
}

double channelLinear(int channel) {
  const double c = channel / 255.0;
  return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

double relativeLuminance(const QColor& c) {
  return 0.2126 * channelLinear(c.red()) + 0.7152 * channelLinear(c.green()) +
         0.0722 * channelLinear(c.blue());
}

double contrastRatio(const QColor& a, const QColor& b) {
  const double l1 = relativeLuminance(a);
  const double l2 = relativeLuminance(b);
  return (qMax(l1, l2) + 0.05) / (qMin(l1, l2) + 0.05);
}

int minIconLuminance(const QPixmap& pixmap) {
  const QImage image = pixmap.toImage();
  int minimum = 255;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      const QColor colour = image.pixelColor(x, y);
      if (colour.alpha() > 24) {
        minimum = qMin(minimum, colour.lightness());
      }
    }
  }
  return minimum;
}

}  // namespace

class TestVisualCorrections : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void init();

  void testWorkspaceHasNoProviderHeader();
  void testProviderStripIconsRender();
  void testProviderStripSelectionRendering();
  void testWorkspaceHasNoNavigationToolbar();
  void testSidebarLifecycleIndicatorsMatchStatus();
  void testLoadFailureClearsLoading();
  void testNavigationTimeoutClearsLoading();
  void testTabTitlesUseProviderNames();
  void testDarkSidebarRendersDark();
  void testDarkStatusBarTextContrast();
  void testEmptyStateIconContrast();
  void testCollapsedSidebarNavigation();
  void testCollapsedSidebarPreservesWindowSize();
  void testTabSelectionVisualState();
  void testAccountDialogVisibleAndCapturable();
  void testScreenshotStateConfiguration();
  void testExpandedSidebarSettingsAndBackIconContrast();
  void testDialogsContrastLightAndDark();
};

void TestVisualCorrections::initTestCase() {
  QStandardPaths::setTestModeEnabled(true);
}

void TestVisualCorrections::init() {
  TabStore::clear();
  SettingsManager::instance()->setTheme("light");
  Theme::applyTheme("light");
}

void TestVisualCorrections::testWorkspaceHasNoProviderHeader() {
  SettingsManager::instance()->setTheme("light");
  Theme::applyTheme("light");

  MainWindow window;
  window.show();
  QApplication::processEvents();
  const QList<Provider*> providers = ProviderRegistry::instance()->providers();
  QCOMPARE(providers.size(), 9);

  QVERIFY(window.findChild<QWidget*>("workspaceHeader") == nullptr);
  QVERIFY(window.findChild<QWidget*>("workspaceProviderIcon") == nullptr);
  QVERIFY(window.findChild<QWidget*>("workspaceProviderLabel") == nullptr);

  for (Provider* provider : providers) {
    const QPixmap icon = provider->icon().pixmap(24, 24);
    QVERIFY2(!icon.isNull(),
             qPrintable(QString("Missing provider icon for %1").arg(provider->id())));
    QVERIFY2(opaquePixelCount(icon) > 20,
             qPrintable(QString("Provider icon is blank for %1").arg(provider->id())));
  }
}

void TestVisualCorrections::testProviderStripIconsRender() {
  SettingsManager::instance()->setTheme("light");
  Theme::applyTheme("light");

  Sidebar sidebar;
  sidebar.resize(260, 700);
  sidebar.show();
  QApplication::processEvents();

  const QList<QToolButton*> buttons =
      sidebar.findChildren<QToolButton*>("providerStripButton");
  QCOMPARE(buttons.size(), 9);

  for (QToolButton* button : buttons) {
    QVERIFY(!button->icon().isNull());
    QVERIFY(!button->toolTip().isEmpty());

    const QPixmap rendered = button->grab();
    QVERIFY(!rendered.isNull());
    QVERIFY2(lightPixelFraction(rendered, 220) < 0.98,
             "Provider button rendered as a flat empty surface without an icon");
  }

  sidebar.setSelectedProvider("deepseek");
  QApplication::processEvents();
  QToolButton* selected = nullptr;
  QToolButton* other = nullptr;
  for (QToolButton* button : buttons) {
    if (button->property("providerId").toString() == "deepseek") {
      selected = button;
    } else if (button->property("providerId").toString() == "qwen") {
      other = button;
    }
  }
  QVERIFY(selected != nullptr);
  QVERIFY(other != nullptr);
  QVERIFY(selected->grab().toImage().copy(2, 2, 8, 8) !=
          other->grab().toImage().copy(2, 2, 8, 8));

  sidebar.close();
  QApplication::processEvents();

  SettingsManager::instance()->setTheme("dark");
  Theme::applyTheme("dark");
  Sidebar darkSidebar;
  darkSidebar.resize(260, 700);
  darkSidebar.show();
  QApplication::processEvents();

  for (QToolButton* button : darkSidebar.findChildren<QToolButton*>("providerStripButton")) {
    QApplication::processEvents();
    const QPixmap rendered = button->grab();
    QVERIFY(!rendered.isNull());
    QVERIFY(maxIconLuminance(rendered) > 100);
    QVERIFY(lightPixelFraction(rendered, 220) < 0.60);
    QApplication::processEvents();
  }
}

void TestVisualCorrections::testProviderStripSelectionRendering() {
  const auto verify = [](const QString& theme) {
    SettingsManager::instance()->setTheme(theme);
    Theme::applyTheme(theme);

    Sidebar sidebar;
    sidebar.resize(260, 700);
    sidebar.show();
    QApplication::processEvents();

    QToolButton* selected = nullptr;
    QToolButton* unselected = nullptr;
    for (QToolButton* button :
         sidebar.findChildren<QToolButton*>("providerStripButton")) {
      if (button->property("providerId").toString() == "chatgpt") {
        selected = button;
      } else if (button->property("providerId").toString() == "kimi") {
        unselected = button;
      }
    }
    QVERIFY(selected != nullptr);
    QVERIFY(unselected != nullptr);

    sidebar.setSelectedProvider("chatgpt");
    QApplication::processEvents();
    QVERIFY(selected->property("selected").toBool());
    QVERIFY(!unselected->property("selected").toBool());

    const QImage selectedImage = selected->grab().toImage();
    const QImage unselectedImage = unselected->grab().toImage();
    QVERIFY2(selectedImage != unselectedImage,
             qPrintable(QString("Selected provider is indistinguishable in %1 theme")
                            .arg(theme)));

    sidebar.setSelectedProvider("kimi");
    QApplication::processEvents();
    QVERIFY(!selected->property("selected").toBool());
    QVERIFY(unselected->property("selected").toBool());
  };

  verify("light");
  verify("dark");

  SettingsManager::instance()->setTheme("light");
  Theme::applyTheme("light");
}

void TestVisualCorrections::testWorkspaceHasNoNavigationToolbar() {
  MainWindow window;
  window.show();
  QApplication::processEvents();

  QVERIFY(window.findChild<QWidget*>("workspaceHeader") == nullptr);
  QVERIFY(window.findChild<QWidget*>("workspaceNavigationToolbar") == nullptr);
  QVERIFY(window.findChild<QWidget*>("workspaceBackButton") == nullptr);
  QVERIFY(window.findChild<QWidget*>("workspaceForwardButton") == nullptr);
  QVERIFY(window.findChild<QWidget*>("workspaceReloadButton") == nullptr);
  QVERIFY(window.findChild<QWidget*>("workspaceOpenExternalButton") == nullptr);

  window.resize(1100, 720);
  QApplication::processEvents();
  QWidget* central = window.centralWidget();
  QVERIFY(central != nullptr);
  QWidget* workspace = window.workspaceForTest();
  QVERIFY(workspace != nullptr);
  const QRect workspaceRect(workspace->mapTo(central, QPoint(0, 0)), workspace->size());
  QCOMPARE(workspaceRect.top(), central->rect().top());
  QCOMPARE(workspaceRect.bottom(), central->rect().bottom());
  QVERIFY(workspaceRect.height() > 0);
  QVERIFY(workspaceRect.width() > 0);
}

void TestVisualCorrections::testSidebarLifecycleIndicatorsMatchStatus() {
  MainWindow window;
  BrowserTab tab("deepseek", "default", QUrl("https://chat.deepseek.com/"),
                 LifecycleState::Unloaded);

  Sidebar sidebar;
  sidebar.addTabRow("tab-1", "deepseek", "DeepSeek", QIcon(), LifecycleState::Unloaded, false);

  window.updateStatusDisplayForTest(&tab);
  QCOMPARE(window.statusBadgeLabelForTest()->text(), QString("Unloaded"));

  QListWidgetItem* item = sidebar.tabListForTest()->item(0);
  QVERIFY(item != nullptr);
  QVERIFY(item->toolTip().contains("Unloaded"));

  tab.onLoadStarted();
  sidebar.updateTabRow("tab-1", "DeepSeek", tab.lifecycleState(), false);
  window.updateStatusDisplayForTest(&tab);
  QCOMPARE(tab.lifecycleState(), LifecycleState::Loading);
  QCOMPARE(window.statusBadgeLabelForTest()->text(), QString("Loading..."));
  QVERIFY(item->toolTip().contains("Loading"));

  tab.onLoadFinished(false);
  sidebar.updateTabRow("tab-1", "DeepSeek", tab.lifecycleState(), tab.hasError());
  window.updateStatusDisplayForTest(&tab);
  QCOMPARE(window.statusBadgeLabelForTest()->text(), QString("Error"));
  QVERIFY(item->toolTip().contains("Error"));
  QVERIFY(!item->toolTip().contains("Loading"));
  QWidget* rowWidget = sidebar.tabListForTest()->itemWidget(item);
  QVERIFY(rowWidget != nullptr);
  QLabel* stateBadge = rowWidget->findChild<QLabel*>("tabStateBadge");
  QVERIFY(stateBadge != nullptr);
  QCOMPARE(stateBadge->text(), QString("!"));
}

void TestVisualCorrections::testLoadFailureClearsLoading() {
  BrowserTab tab("deepseek", "default", QUrl("https://chat.deepseek.com/"),
                 LifecycleState::Unloaded);

  tab.onLoadStarted();
  QCOMPARE(tab.lifecycleState(), LifecycleState::Loading);

  tab.onLoadFinished(false);
  QCOMPARE(tab.lifecycleState(), LifecycleState::Unloaded);
  QVERIFY(tab.hasError());
  QVERIFY(!tab.errorTitle().isEmpty());
  QVERIFY(tab.errorWidget() != nullptr);
}

void TestVisualCorrections::testNavigationTimeoutClearsLoading() {
  BrowserTab tab("deepseek", "default", QUrl("https://chat.deepseek.com/"),
                 LifecycleState::Unloaded);

  tab.onLoadStarted();
  QCOMPARE(tab.lifecycleState(), LifecycleState::Loading);

  const bool invoked = QMetaObject::invokeMethod(&tab, "onLoadTimeout", Qt::DirectConnection);
  QVERIFY(invoked);
  QCOMPARE(tab.lifecycleState(), LifecycleState::Unloaded);
  QVERIFY(tab.hasError());
  QVERIFY(tab.errorTitle().contains("Timed Out"));
}

void TestVisualCorrections::testTabTitlesUseProviderNames() {
  MainWindow window;
  BrowserTab tab("gemini", "default", QUrl("https://gemini.google.com/"),
                 LifecycleState::Active);

  QCOMPARE(window.tabDisplayTitleForTest(&tab), QString("Google Gemini"));

  tab.onTitleChanged("gemini.google.com");
  QVERIFY(tab.title().isEmpty());
  tab.onTitleChanged("https://gemini.google.com/app");
  QVERIFY(tab.title().isEmpty());

  tab.onTitleChanged("Google Gemini");
  QCOMPARE(tab.title(), QString("Google Gemini"));
  QCOMPARE(window.tabDisplayTitleForTest(&tab), QString("Google Gemini"));
}

void TestVisualCorrections::testDarkSidebarRendersDark() {
  SettingsManager::instance()->setTheme("dark");
  Theme::applyTheme("dark");

  MainWindow window;
  window.resize(1000, 700);
  window.show();
  QApplication::processEvents();

  Sidebar* sidebar = window.sidebarForTest();
  QVERIFY(sidebar != nullptr);
  const QPixmap rendered = sidebar->grab();
  QVERIFY(!rendered.isNull());
  QVERIFY2(lightPixelFraction(rendered, 180) < 0.10,
           "Dark sidebar contains large unintentional light surfaces");

  const QColor sidebarColour = rendered.toImage().pixelColor(rendered.width() / 2, 40);
  QVERIFY2(sidebarColour.lightness() < 80,
           qPrintable(QString("Dark sidebar surface is too light: %1")
                          .arg(sidebarColour.name())));
}

void TestVisualCorrections::testDarkStatusBarTextContrast() {
  SettingsManager::instance()->setTheme("dark");
  Theme::applyTheme("dark");

  MainWindow window;
  window.show();
  QApplication::processEvents();

  QLabel* statusLabel = window.statusTabInfoLabelForTest();
  QVERIFY(statusLabel != nullptr);
  statusLabel->ensurePolished();
  const QColor textColour = statusLabel->palette().color(QPalette::WindowText);
  QVERIFY2(textColour.lightness() > 120,
           qPrintable(QString("Status bar text is too dark in dark theme: %1")
                          .arg(textColour.name())));
}

void TestVisualCorrections::testEmptyStateIconContrast() {
  SettingsManager::instance()->setTheme("dark");
  Theme::applyTheme("dark");
  {
    BrowserWorkspace workspace;
    QLabel* label = workspace.emptyStateFolderIconLabelForTest();
    QVERIFY(label != nullptr);
    QVERIFY(!label->pixmap().isNull());
    QVERIFY2(maxIconLuminance(label->pixmap()) > 140,
             "Empty-state icon is not visible on the dark theme");
  }

  SettingsManager::instance()->setTheme("light");
  Theme::applyTheme("light");
  {
    BrowserWorkspace workspace;
    QLabel* label = workspace.emptyStateFolderIconLabelForTest();
    QVERIFY(label != nullptr);
    QVERIFY2(maxIconLuminance(label->pixmap()) < 100,
             "Empty-state icon is not visible on the light theme");
  }
}

void TestVisualCorrections::testCollapsedSidebarNavigation() {
  Sidebar sidebar;
  sidebar.resize(260, 700);
  sidebar.show();
  QApplication::processEvents();

  sidebar.setCollapsed(true);
  QVERIFY(sidebar.isCollapsed());
  QCOMPARE(sidebar.width(), 60);
  QVERIFY(sidebar.collapsedRailForTest()->isVisible());
  QVERIFY(!sidebar.providerScrollAreaForTest()->isVisible());
  QVERIFY(!sidebar.tabListForTest()->isVisible());

  // Collapsed rail now shows open tabs, not permanent provider shortcuts
  // With no tabs, the rail should be empty (no permanent provider shortcuts)
  const QMap<QString, QToolButton*>& tabButtons = sidebar.collapsedTabButtonsForTest();
  QCOMPARE(tabButtons.size(), 0);

  // Add a tab and verify it appears in collapsed rail
  sidebar.addTabRow("tab-1", "deepseek", "DeepSeek Tab", QIcon(), LifecycleState::Active, false);
  QApplication::processEvents();

  const QMap<QString, QToolButton*>& tabButtons2 = sidebar.collapsedTabButtonsForTest();
  QCOMPARE(tabButtons2.size(), 1);
  QVERIFY(tabButtons2.contains("tab-1"));
  QVERIFY(!tabButtons2["tab-1"]->toolTip().isEmpty());
  QVERIFY(!tabButtons2["tab-1"]->icon().isNull());

  // Click the tab button should select the tab
  QSignalSpy tabSpy(&sidebar, &Sidebar::tabSelected);
  tabButtons2["tab-1"]->click();
  QCOMPARE(tabSpy.count(), 1);
  QCOMPARE(tabSpy.first().first().toString(), QString("tab-1"));

  // Add another tab from same provider - should create separate icon
  sidebar.addTabRow("tab-2", "deepseek", "DeepSeek Tab 2", QIcon(), LifecycleState::Active, false);
  QApplication::processEvents();

  const QMap<QString, QToolButton*>& tabButtons3 = sidebar.collapsedTabButtonsForTest();
  QCOMPARE(tabButtons3.size(), 2);
  QVERIFY(tabButtons3.contains("tab-2"));
}

void TestVisualCorrections::testCollapsedSidebarPreservesWindowSize() {
  MainWindow window;
  window.resize(1100, 720);
  window.show();
  QApplication::processEvents();

  const QSize before = window.size();
  window.collapseSidebarForTest();
  QApplication::processEvents();
  QCOMPARE(window.size(), before);

  window.expandSidebarForTest();
  QApplication::processEvents();
  QCOMPARE(window.size(), before);
}

void TestVisualCorrections::testTabSelectionVisualState() {
  SettingsManager::instance()->setTheme("dark");
  Theme::applyTheme("dark");

  Sidebar sidebar;
  sidebar.resize(260, 700);
  sidebar.addTabRow("tab-a", "deepseek", "DeepSeek", QIcon(), LifecycleState::Active, false);
  sidebar.addTabRow("tab-b", "qwen", "Qwen", QIcon(), LifecycleState::Active, false);
  sidebar.show();
  QApplication::processEvents();

  sidebar.selectTabRow("tab-a");
  QApplication::processEvents();

  QWidget* first = sidebar.tabListForTest()->itemWidget(sidebar.tabListForTest()->item(0));
  QWidget* second = sidebar.tabListForTest()->itemWidget(sidebar.tabListForTest()->item(1));
  QVERIFY(first != nullptr);
  QVERIFY(second != nullptr);
  QVERIFY(first->property("selected").toBool());
  QVERIFY(!second->property("selected").toBool());

  const QColor selectedColour = first->grab().toImage().pixelColor(6, 6);
  const QColor idleColour = second->grab().toImage().pixelColor(6, 6);
  QVERIFY2(selectedColour != idleColour,
           qPrintable(QString("Selected tab row is visually indistinguishable: %1")
                          .arg(selectedColour.name())));

  sidebar.selectTabRow("tab-b");
  QApplication::processEvents();
  QVERIFY(!first->property("selected").toBool());
  QVERIFY(second->property("selected").toBool());
}

void TestVisualCorrections::testAccountDialogVisibleAndCapturable() {
  SettingsManager::instance()->setTheme("dark");
  Theme::applyTheme("dark");
  {
    ProfileManagementDialog dialog;
    dialog.show();
    QVERIFY(dialog.isVisible());
    QApplication::processEvents();

    const QPixmap capture = dialog.grab();
    QVERIFY(!capture.isNull());
    QCOMPARE(capture.size(), dialog.size());
    QVERIFY(lightPixelFraction(capture, 0) > 0.0);
    const QImage image = capture.toImage();
    QVERIFY2(image.pixelColor(2, 2).lightness() < 80,
             qPrintable(QString("Account dialog surface is not dark: %1")
                            .arg(image.pixelColor(2, 2).name())));
  }

  SettingsManager::instance()->setTheme("light");
  Theme::applyTheme("light");
  {
    ProfileManagementDialog dialog;
    dialog.show();
    QVERIFY(dialog.isVisible());
    QApplication::processEvents();

    const QPixmap capture = dialog.grab();
    QVERIFY(!capture.isNull());
    QCOMPARE(capture.size(), dialog.size());
    const QImage image = capture.toImage();
    QVERIFY2(image.pixelColor(2, 2).lightness() > 180,
             qPrintable(QString("Account dialog surface is not light: %1")
                            .arg(image.pixelColor(2, 2).name())));
  }
}

void TestVisualCorrections::testScreenshotStateConfiguration() {
  MainWindow window;
  window.show();
  QApplication::processEvents();
  BrowserWorkspace* workspace = window.workspaceForTest();
  Sidebar* sidebar = window.sidebarForTest();
  QVERIFY(workspace != nullptr);
  QVERIFY(sidebar != nullptr);
  QCOMPARE(workspace->tabCount(), 0);
  QVERIFY(!sidebar->isCollapsed());

  window.collapseSidebarForTest();
  QVERIFY(sidebar->isCollapsed());
  QVERIFY(sidebar->collapsedRailForTest()->isVisible());

  window.expandSidebarForTest();
  QVERIFY(!sidebar->isCollapsed());
  QVERIFY(!sidebar->collapsedRailForTest()->isVisible());
}

void TestVisualCorrections::testExpandedSidebarSettingsAndBackIconContrast() {
  SettingsManager::instance()->setTheme("light");
  Theme::applyTheme("light");

  MainWindow window;
  window.resize(1100, 720);
  window.show();
  QApplication::processEvents();

  Sidebar* sidebar = window.sidebarForTest();
  QVERIFY(sidebar != nullptr);
  QToolButton* backBtn = sidebar->expandedCollapseButtonForTest();
  QToolButton* settingsBtn = sidebar->expandedSettingsButtonForTest();
  QToolButton* collapsedExpandBtn = sidebar->collapsedExpandButtonForTest();
  QToolButton* collapsedSettingsBtn = sidebar->collapsedSettingsButtonForTest();

  QVERIFY(backBtn != nullptr);
  QVERIFY(settingsBtn != nullptr);
  QVERIFY(collapsedExpandBtn != nullptr);
  QVERIFY(collapsedSettingsBtn != nullptr);
  QVERIFY(backBtn != collapsedExpandBtn);
  QVERIFY(settingsBtn != collapsedSettingsBtn);

  // Switch via SettingsManager::setTheme to verify live settingChanged handling.
  SettingsManager::instance()->setTheme("dark");
  QApplication::processEvents();

  QWidget* bottomSection = backBtn->parentWidget();
  QVERIFY(bottomSection != nullptr);
  QPixmap darkBottomGrab = bottomSection->grab();
  QPixmap darkBackGrab = darkBottomGrab.copy(backBtn->geometry());
  QPixmap darkSettingsGrab = darkBottomGrab.copy(settingsBtn->geometry());
  QVERIFY(!darkBackGrab.isNull());
  QVERIFY(!darkSettingsGrab.isNull());

  const QColor darkBg = darkBackGrab.toImage().pixelColor(1, 1);
  QVERIFY2(darkBg.lightness() < 60,
           qPrintable(QString("Expanded bottom bar is not dark: %1").arg(darkBg.name())));
  QVERIFY2(maxIconLuminance(darkBackGrab) > 180,
           "Expanded Back icon has poor contrast in dark mode");
  QVERIFY2(maxIconLuminance(darkSettingsGrab) > 180,
           "Expanded Settings icon has poor contrast in dark mode");

  // Disabled state must remain legible and distinct.
  backBtn->setEnabled(false);
  settingsBtn->setEnabled(false);
  QApplication::processEvents();
  QPixmap darkDisabledGrab = bottomSection->grab();
  QVERIFY2(maxIconLuminance(darkDisabledGrab.copy(backBtn->geometry())) > 100,
           "Disabled Back icon has too little contrast in dark mode");
  QVERIFY2(maxIconLuminance(darkDisabledGrab.copy(settingsBtn->geometry())) > 100,
           "Disabled Settings icon has too little contrast in dark mode");
  backBtn->setEnabled(true);
  settingsBtn->setEnabled(true);

  // Switch back to light mode and verify expanded icons update again.
  SettingsManager::instance()->setTheme("light");
  QApplication::processEvents();
  QPixmap lightBottomGrab = bottomSection->grab();
  QPixmap lightBackGrab = lightBottomGrab.copy(backBtn->geometry());
  QPixmap lightSettingsGrab = lightBottomGrab.copy(settingsBtn->geometry());
  const QColor lightBg = lightBackGrab.toImage().pixelColor(1, 1);
  QVERIFY2(lightBg.lightness() > 210,
           qPrintable(QString("Expanded bottom bar is not light: %1").arg(lightBg.name())));
  QVERIFY2(minIconLuminance(lightBackGrab) < 70,
           "Expanded Back icon has poor contrast in light mode");
  QVERIFY2(minIconLuminance(lightSettingsGrab) < 70,
           "Expanded Settings icon has poor contrast in light mode");

  // Verify ToolbarIcons states directly.
  for (bool dark : {false, true}) {
    for (const QIcon& icon : {ToolbarIcons::backIcon(dark), ToolbarIcons::settingsIcon(dark),
                              ToolbarIcons::forwardIcon(dark)}) {
      const QPixmap normalPm = icon.pixmap(20, 20, QIcon::Normal);
      const QPixmap activePm = icon.pixmap(20, 20, QIcon::Active);
      const QPixmap disabledPm = icon.pixmap(20, 20, QIcon::Disabled);
      QVERIFY(opaquePixelCount(normalPm) > 10);
      QVERIFY(opaquePixelCount(activePm) > 10);
      QVERIFY(opaquePixelCount(disabledPm) > 10);
      if (dark) {
        QVERIFY(maxIconLuminance(normalPm) > 180);
        QVERIFY(maxIconLuminance(activePm) > 200);
        QVERIFY(maxIconLuminance(disabledPm) > 100);
      } else {
        QVERIFY(minIconLuminance(normalPm) < 70);
        QVERIFY(minIconLuminance(activePm) < 70);
        QVERIFY(minIconLuminance(disabledPm) < 150);
      }
    }
  }
}

void TestVisualCorrections::testDialogsContrastLightAndDark() {
  MainWindow window;
  window.resize(1000, 700);
  window.show();
  QApplication::processEvents();

  const auto checkDialog = [](QDialog* dialog, const QString& name, bool dark) {
    dialog->show();
    QApplication::processEvents();

    const QPixmap shot = dialog->grab();
    QVERIFY2(!shot.isNull(), qPrintable(name + " grab failed"));
    const QColor bg = shot.toImage().pixelColor(2, 2);
    if (dark) {
      QVERIFY2(bg.lightness() < 60,
               qPrintable(QString("%1 background is not dark: %2").arg(name, bg.name())));
    } else {
      QVERIFY2(bg.lightness() > 210,
               qPrintable(QString("%1 background is not light: %2").arg(name, bg.name())));
    }

    const QColor linkColor = dialog->palette().color(QPalette::Link);
    QVERIFY2(contrastRatio(linkColor, bg) >= 4.5,
             qPrintable(QString("%1 link contrast too low: %2 on %3")
                            .arg(name, linkColor.name(), bg.name())));

    for (QLabel* lbl : dialog->findChildren<QLabel*>()) {
      if (!lbl->isVisible() || lbl->text().isEmpty()) {
        continue;
      }
      const QColor fg = lbl->palette().color(QPalette::WindowText);
      QVERIFY2(contrastRatio(fg, bg) >= 7.0,
               qPrintable(QString("%1 label '%2' low contrast: %3 on %4")
                              .arg(name, lbl->text().left(24), fg.name(), bg.name())));
      const QPixmap lpm = lbl->grab();
      QVERIFY(!lpm.isNull());
      if (dark) {
        QVERIFY2(maxIconLuminance(lpm) > 170,
                 qPrintable(QString("%1 label '%2' rendered dark text on dark bg")
                                .arg(name, lbl->text().left(24))));
      } else {
        QVERIFY2(minIconLuminance(lpm) < 90,
                 qPrintable(QString("%1 label '%2' rendered light text on light bg")
                                .arg(name, lbl->text().left(24))));
      }
    }

    for (QPushButton* btn : dialog->findChildren<QPushButton*>()) {
      if (!btn->isVisible() || !btn->isEnabled()) {
        continue;
      }
      const QColor btnBg = btn->palette().color(QPalette::Button);
      const QColor btnFg = btn->palette().color(QPalette::ButtonText);
      QVERIFY2(contrastRatio(btnFg, btnBg) >= 4.5,
               qPrintable(QString("%1 button '%2' low contrast: %3 on %4")
                              .arg(name, btn->text(), btnFg.name(), btnBg.name())));
    }
  };

  for (const QString& theme : {QString("light"), QString("dark")}) {
    const bool dark = (theme == "dark");
    SettingsManager::instance()->setTheme(theme);
    Theme::applyTheme(theme);
    QApplication::processEvents();

    std::unique_ptr<ThemedMessageBox> aboutBox(
        ThemedMessageBox::createAboutBox(&window, "About Multai", MainWindow::aboutDialogText()));
    checkDialog(aboutBox.get(), "About-" + theme, dark);

    std::unique_ptr<ThemedMessageBox> warnBox(ThemedMessageBox::createStandardBox(
        QMessageBox::Warning, &window, "Delete Account",
        "This account is currently in use by an open tab."));
    checkDialog(warnBox.get(), "Warning-" + theme, dark);

    std::unique_ptr<ThemedMessageBox> infoBox(ThemedMessageBox::createStandardBox(
        QMessageBox::Information, &window, "Multai Information",
        "Session metadata and persistent profile storage are active."));
    checkDialog(infoBox.get(), "Information-" + theme, dark);

    SettingsDialog settingsDlg(&window);
    checkDialog(&settingsDlg, "Settings-" + theme, dark);

    ProfileManagementDialog profileMgmtDlg(&window);
    checkDialog(&profileMgmtDlg, "ProfileMgmt-" + theme, dark);

    ProfileSelectionDialog profileSelDlg("deepseek", "DeepSeek", &window);
    checkDialog(&profileSelDlg, "ProfileSel-" + theme, dark);

    ProviderSelectionDialog providerSelDlg(&window);
    checkDialog(&providerSelDlg, "ProviderSel-" + theme, dark);
  }
}

int main(int argc, char* argv[]) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  TestVisualCorrections test;
  return QTest::qExec(&test, argc, argv);
}

#include "test_visual_corrections.moc"
