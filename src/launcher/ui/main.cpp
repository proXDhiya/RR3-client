// rr3-launcher: the native desktop launcher of the client (Qt Quick, no web page inside).
#include <QApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <cstring>
#include <iostream>

#include "launcher/ui/Backend.h"
#include "platform/Platform.h"

int main(int argc, char** argv) {
  if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    std::cout << "rr3-launcher " << RR3_VERSION << "\n";
    return 0;
  }
  QApplication app(argc, argv);  // QApplication (not QGuiApplication): native file dialogs
  QApplication::setApplicationName("RR3 Launcher");
  QApplication::setOrganizationName("rr3");
  QApplication::setDesktopFileName("rr3-launcher");
  auto shot = QString::fromStdString(rr3::platform::current()->aid("RR3_LAUNCHER_SHOT"));
  bool testing = !shot.isEmpty();
  // one launcher at a time: a second start brings the open window to the front instead
  auto serverName = QString("rr3-launcher-%1").arg(QString::fromLocal8Bit(qgetenv("USER")));
  QLocalServer single;
  if (!testing) {
    QLocalSocket probe;
    probe.connectToServer(serverName);
    if (probe.waitForConnected(300)) {
      probe.write("raise");
      probe.waitForBytesWritten(300);
      return 0;
    }
    QLocalServer::removeServer(serverName);  // a stale socket of a launcher that crashed
    single.listen(serverName);
  }
  auto folders = rr3::platform::current()->folders();
  rr3::launcher::Backend::Places places{QCoreApplication::applicationDirPath() + "/rr3-client",
                                        QString::fromStdString(folders.data.string()),
                                        QString::fromStdString(folders.logs.string()),
                                        QString::fromStdString((folders.logs.parent_path() / "live.json").string()),
                                        ":/Rr3Launcher/src/launcher/ui/docs",
                                        QString::fromStdString((folders.config / "launcher.json").string())};
  rr3::launcher::Backend backend(places);
  auto icon = backend.state().toMap().value("icon").toString();
  if (!icon.isEmpty()) QApplication::setWindowIcon(QIcon(QUrl(icon).toLocalFile()));
  QQmlApplicationEngine engine;
  engine.rootContext()->setContextProperty("backend", &backend);
  engine.load(QUrl(QStringLiteral("qrc:/Rr3Launcher/Main.qml")));
  if (engine.rootObjects().isEmpty()) return 1;
  auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
  QSettings prefs(QString::fromStdString((folders.config / "launcher.ini").string()), QSettings::IniFormat);
  if (!testing) {
    // the window's size, place and maximized state, kept between runs
    auto geometry = prefs.value("window/geometry").toRect();
    if (geometry.width() >= 760 && geometry.height() >= 540 &&
        QApplication::primaryScreen()->availableGeometry().intersects(geometry)) {
      window->setGeometry(geometry);
    }
    if (prefs.value("window/maximized").toBool()) window->showMaximized();
    QObject::connect(&app, &QApplication::aboutToQuit, [&prefs, window] {
      if (window->visibility() != QWindow::Maximized) prefs.setValue("window/geometry", window->geometry());
      prefs.setValue("window/maximized", window->visibility() == QWindow::Maximized);
      prefs.sync();
    });
    QObject::connect(&single, &QLocalServer::newConnection, [&single, window] {
      if (auto* connection = single.nextPendingConnection()) connection->close();
      window->showNormal();
      window->raise();
      window->requestActivate();
    });
  } else {
    // test aid: RR3_LAUNCHER_SHOT=<file.png>[,page[,step...]] saves the window (a page by name) after a
    // moment, then quits. A step is click:<objectName> or set:<objectName>.<property>=<value>, one
    // every 700 ms, so a dialog can be opened and filled before the picture.
    auto parts = shot.split(',');
    if (parts.size() > 1) window->setProperty("page", parts[1]);
    constexpr int kStepMs = 700;
    int at = 1500;
    for (const auto& step : parts.mid(2)) {
      QTimer::singleShot(at, window, [window, step] {
        auto colon = step.indexOf(':');
        auto what = step.mid(colon + 1);
        auto name = what.section('.', 0, 0).section('=', 0, 0);
        auto* item = window->findChild<QObject*>(name);
        if (item == nullptr) return;
        if (step.startsWith("click:")) QMetaObject::invokeMethod(item, "clicked");
        if (step.startsWith("set:")) {
          auto assignment = what.section('.', 1);
          item->setProperty(assignment.section('=', 0, 0).toUtf8().constData(), assignment.section('=', 1));
        }
      });
      at += kStepMs;
    }
    QTimer::singleShot(std::max(3000, at + 1500), window, [window, file = parts[0]] {
      window->grabWindow().save(file);
      QCoreApplication::quit();
    });
  }
  return QApplication::exec();
}
