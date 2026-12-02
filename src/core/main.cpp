#include "Application.h"
#include "MainWindow.h"
#include "ProfileManager.h"
#include <QCommandLineParser>
#include <QCommandLineOption>
#include <cstdio>
#include <memory>

int main(int argc, char* argv[]) {
  Application app(argc, argv);

  QCommandLineParser parser;
  parser.setApplicationDescription("Multai - Multi-provider AI desktop application");
  parser.addHelpOption();
  parser.addVersionOption();
  parser.process(app);

  if (parser.isSet("version")) {
    std::printf("Multai %s\n", qPrintable(app.applicationVersion()));
    return 0;
  }

  std::unique_ptr<MainWindow> mainWindow = std::make_unique<MainWindow>();
  app.setMainWindow(mainWindow.get());
  mainWindow->show();

  const int exitCode = app.exec();
  app.setMainWindow(nullptr);
  mainWindow.reset();
  ProfileManager::instance()->releaseWebEngineProfiles();
  return exitCode;
}
