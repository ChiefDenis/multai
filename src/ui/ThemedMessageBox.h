#pragma once

#include <QMessageBox>

class QEvent;
class QPaintEvent;

class ThemedMessageBox : public QMessageBox {
  Q_OBJECT
public:
  explicit ThemedMessageBox(QWidget* parent = nullptr);
  ThemedMessageBox(Icon icon, const QString& title, const QString& text,
                   StandardButtons buttons = NoButton, QWidget* parent = nullptr);

  static ThemedMessageBox* createAboutBox(QWidget* parent, const QString& title,
                                          const QString& text);
  static ThemedMessageBox* createStandardBox(Icon icon, QWidget* parent, const QString& title,
                                             const QString& text,
                                             StandardButtons buttons = Ok,
                                             StandardButton defaultButton = NoButton);

  static void about(QWidget* parent, const QString& title, const QString& text);
  static StandardButton information(QWidget* parent, const QString& title, const QString& text,
                                    StandardButtons buttons = Ok,
                                    StandardButton defaultButton = NoButton);
  static StandardButton warning(QWidget* parent, const QString& title, const QString& text,
                                StandardButtons buttons = Ok,
                                StandardButton defaultButton = NoButton);
  static StandardButton question(QWidget* parent, const QString& title, const QString& text,
                                 StandardButtons buttons = Yes | No,
                                 StandardButton defaultButton = NoButton);

protected:
  void changeEvent(QEvent* event) override;
  void paintEvent(QPaintEvent* event) override;

private:
  void syncThemePalette();
};
