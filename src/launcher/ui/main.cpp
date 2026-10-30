// rr3-launcher: the native desktop launcher of the client (Qt Quick, no web page inside).
#include <QCoreApplication>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>

#include "launcher/infrastructure/ProfileStore.h"
#include "launcher/ui/Backend.h"
#include "platform/Http.h"
#include "platform/Platform.h"

int main(int argc, char** argv) {
  QGuiApplication app(argc, argv);
  QGuiApplication::setApplicationName("rr3-launcher");
  QQuickStyle::setStyle("Material");
  auto folders = rr3::platform::current()->folders();
  rr3::launcher::ProfileStore store(folders.data / "profiles", folders.config / "launcher.json");
  rr3::launcher::Backend backend(store, rr3::launcher::Accounts(&rr3::platform::http),
                                 QCoreApplication::applicationDirPath() + "/rr3-client",
                                 QString::fromStdString(folders.logs.string()));
  QQmlApplicationEngine engine;
  engine.rootContext()->setContextProperty("backend", &backend);
  engine.load(QUrl(QStringLiteral("qrc:/Rr3Launcher/Main.qml")));
  if (engine.rootObjects().isEmpty()) return 1;
  // test aid: RR3_LAUNCHER_SHOT=<file.png>[,page] saves the window (page 0 to 3) after a moment, then quits
  auto shot = QString::fromStdString(rr3::platform::current()->aid("RR3_LAUNCHER_SHOT"));
  if (!shot.isEmpty()) {
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto parts = shot.split(',');
    if (parts.size() > 1) window->setProperty("page", parts[1].toInt());
    QTimer::singleShot(2500, window, [window, file = parts[0]] {
      window->grabWindow().save(file);
      QCoreApplication::quit();
    });
  }
  return QGuiApplication::exec();
}
