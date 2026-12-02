#include "ThemedMessageBox.h"

#include "SettingsManager.h"
#include "Theme.h"

#include <QApplication>
#include <QEvent>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStyle>

#include <memory>

ThemedMessageBox::ThemedMessageBox(QWidget* parent)
  : QMessageBox(parent) {
  syncThemePalette();
}

ThemedMessageBox::ThemedMessageBox(Icon icon, const QString& title, const QString& text,
                                   StandardButtons buttons, QWidget* parent)
  : QMessageBox(icon, title, text, buttons, parent) {
  syncThemePalette();
}

void ThemedMessageBox::syncThemePalette() {
  const Theme::Mode mode =
      Theme::effectiveMode(Theme::modeFromString(SettingsManager::instance()->theme()));
  const QPalette pal = Theme::paletteForMode(mode);
  setPalette(pal);

  for (QLabel* label : findChildren<QLabel*>()) {
    label->setPalette(pal);
    label->update();
  }
  for (QPushButton* button : findChildren<QPushButton*>()) {
    button->setPalette(pal);
    button->update();
  }
  update();
}

void ThemedMessageBox::changeEvent(QEvent* event) {
  QMessageBox::changeEvent(event);
  if (event->type() == QEvent::ApplicationPaletteChange ||
      event->type() == QEvent::ThemeChange ||
      event->type() == QEvent::StyleChange) {
    syncThemePalette();
  }
}

void ThemedMessageBox::paintEvent(QPaintEvent* event) {
  QPainter painter(this);
  painter.fillRect(rect(), palette().color(QPalette::Window));
  QMessageBox::paintEvent(event);
}

ThemedMessageBox* ThemedMessageBox::createAboutBox(QWidget* parent, const QString& title,
                                                   const QString& text) {
  auto* box = new ThemedMessageBox(parent);
  box->setWindowTitle(title);
  box->setTextFormat(Qt::RichText);
  box->setText(text);
  box->setTextInteractionFlags(Qt::TextBrowserInteraction);
  box->setStandardButtons(QMessageBox::Ok);
  box->setDefaultButton(QMessageBox::Ok);

  QIcon icon = parent ? parent->windowIcon() : QIcon();
  if (icon.isNull()) {
    icon = QApplication::windowIcon();
  }
  if (!icon.isNull()) {
    box->setIconPixmap(icon.pixmap(64, 64));
  }
  box->syncThemePalette();
  return box;
}

ThemedMessageBox* ThemedMessageBox::createStandardBox(Icon icon, QWidget* parent,
                                                      const QString& title, const QString& text,
                                                      StandardButtons buttons,
                                                      StandardButton defaultButton) {
  auto* box = new ThemedMessageBox(icon, title, text, buttons, parent);
  if (defaultButton != NoButton) {
    box->setDefaultButton(defaultButton);
  }
  box->syncThemePalette();
  return box;
}

void ThemedMessageBox::about(QWidget* parent, const QString& title, const QString& text) {
  std::unique_ptr<ThemedMessageBox> box(createAboutBox(parent, title, text));
  box->exec();
}

QMessageBox::StandardButton ThemedMessageBox::information(QWidget* parent, const QString& title,
                                                          const QString& text,
                                                          StandardButtons buttons,
                                                          StandardButton defaultButton) {
  std::unique_ptr<ThemedMessageBox> box(
      createStandardBox(Information, parent, title, text, buttons, defaultButton));
  return static_cast<StandardButton>(box->exec());
}

QMessageBox::StandardButton ThemedMessageBox::warning(QWidget* parent, const QString& title,
                                                      const QString& text,
                                                      StandardButtons buttons,
                                                      StandardButton defaultButton) {
  std::unique_ptr<ThemedMessageBox> box(
      createStandardBox(Warning, parent, title, text, buttons, defaultButton));
  return static_cast<StandardButton>(box->exec());
}

QMessageBox::StandardButton ThemedMessageBox::question(QWidget* parent, const QString& title,
                                                       const QString& text,
                                                       StandardButtons buttons,
                                                       StandardButton defaultButton) {
  std::unique_ptr<ThemedMessageBox> box(
      createStandardBox(Question, parent, title, text, buttons, defaultButton));
  return static_cast<StandardButton>(box->exec());
}
