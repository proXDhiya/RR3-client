#include "launcher/ui/Backend.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QUrl>
#include <filesystem>
#include <thread>

#include "gamefiles/application/CheckGame.h"
#include "gamefiles/infrastructure/FolderGame.h"

namespace rr3::launcher {

Backend::Backend(ProfileStore& store, Accounts accounts, QString clientPath, QString logsFolder, QObject* parent)
    : QObject(parent),
      store_(store),
      accounts_(std::move(accounts)),
      clientPath_(std::move(clientPath)),
      logsFolder_(std::move(logsFolder)) {
  current_ = QString::fromStdString(store_.settings().profile);
  connect(&poll_, &QTimer::timeout, this, &Backend::pollOnce);
  readGame();
  checkServer();
}

template <typename Work, typename Done>
void Backend::inBackground(Work work, Done done) {
  auto alive = alive_;
  std::thread([this, alive, work = std::move(work), done = std::move(done)]() mutable {
    auto result = work();
    if (!*alive) return;
    QMetaObject::invokeMethod(
        this, [alive, done = std::move(done), result = std::move(result)]() mutable {
          if (*alive) done(std::move(result));
        },
        Qt::QueuedConnection);
  }).detach();
}

void Backend::say(const QString& text) {
  status_ = text;
  emit statusChanged();
}

void Backend::setBusy(bool on) {
  busy_ = on;
  emit busyChanged();
}

Profile Backend::profile(const QString& name) const {
  for (const auto& p : store_.list()) {
    if (QString::fromStdString(p.name) == name) return p;
  }
  return {};
}

QVariantList Backend::profiles() const {
  QVariantList out;
  for (const auto& p : store_.list()) {
    out.append(QVariantMap{{"name", QString::fromStdString(p.name)},
                           {"server", QString::fromStdString(p.server)},
                           {"user", QString::fromStdString(p.user)},
                           {"signedIn", p.signedIn}});
  }
  return out;
}

QVariantMap Backend::settings() const {
  auto s = store_.settings();
  return {{"fpsCap", s.fpsCap},         {"vsync", s.vsync},
          {"volume", s.volume},         {"mute", s.mute},
          {"sessionsKept", s.sessionsKept}, {"gameFolder", QString::fromStdString(s.gameFolder)}};
}

void Backend::readGame() {
  auto folder = store_.settings().gameFolder;
  gameVersion_.clear();
  gameProblem_.clear();
  if (folder.empty()) {
    gameProblem_ = tr("Choose the folder of your game data in Settings.");
  } else {
    gamefiles::FolderGame game(folder);
    auto report = gamefiles::CheckGame(game).run();
    if (report.complete()) {
      gameVersion_ = QString::fromStdString(report.version->text());
    } else {
      gameProblem_ = QString::fromStdString(gamefiles::CheckGame::describe(report)).trimmed();
    }
  }
  emit settingsChanged();
}

void Backend::addProfile(const QString& name, const QString& server) {
  std::string why;
  if (!store_.create(name.trimmed().toStdString(), server.trimmed().toStdString(), why)) {
    say(QString::fromStdString(why));
    return;
  }
  emit profilesChanged();
  choose(name.trimmed());
  if (!server.trimmed().isEmpty()) signIn(name.trimmed());
}

void Backend::removeProfile(const QString& name) {
  store_.remove(name.toStdString());
  if (current_ == name) choose({});
  emit profilesChanged();
}

void Backend::choose(const QString& name) {
  current_ = name;
  auto s = store_.settings();
  s.profile = name.toStdString();
  store_.save(s);
  emit currentChanged();
  checkServer();
}

void Backend::checkServer() {
  auto p = profile(current_);
  serverVersions_.clear();
  compatibility_ = p.server.empty() ? 3 : 0;
  emit serverChanged();
  if (p.server.empty()) return;
  inBackground([this, server = p.server] {
    std::string why;
    auto versions = accounts_.supportedVersions(server, why);
    return std::make_pair(versions, why);
  },
               [this](auto result) {
                 auto& [versions, why] = result;
                 if (!versions) {
                   compatibility_ = 0;
                   say(tr("The server cannot be reached (%1): the game plays offline.").arg(QString::fromStdString(why)));
                 } else {
                   for (const auto& v : *versions) serverVersions_.append(QString::fromStdString(v));
                   compatibility_ = gameVersion_.isEmpty() ? 0 : (serverVersions_.contains(gameVersion_) ? 1 : 2);
                 }
                 emit serverChanged();
               });
}

void Backend::signIn(const QString& name) {
  auto p = profile(name);
  if (p.server.empty()) {
    say(tr("This profile plays offline: it has no server to sign in to."));
    return;
  }
  signInProfile_ = name;
  setBusy(true);
  say(tr("Asking the server for a sign-in code..."));
  inBackground([this, server = p.server] { return accounts_.startSignIn(server); },
               [this](auto result) {
                 if (auto* failed = std::get_if<Failed>(&result)) {
                   setBusy(false);
                   say(QString::fromStdString(failed->why));
                   return;
                 }
                 auto code = std::get<DeviceCode>(result);
                 deviceCode_ = code.deviceCode;
                 signInCode_ = QString::fromStdString(code.userCode);
                 signInUrl_ = QString::fromStdString(code.verificationUrl);
                 emit signInChanged();
                 say(tr("Confirm the sign-in in your browser. The code is %1.").arg(signInCode_));
                 QDesktopServices::openUrl(QUrl(signInUrl_));
                 poll_.start(std::max(code.interval, 1) * 1000);
               });
}

void Backend::cancelSignIn() {
  poll_.stop();
  deviceCode_.clear();
  signInCode_.clear();
  signInUrl_.clear();
  emit signInChanged();
  setBusy(false);
  say({});
}

void Backend::pollOnce() {
  if (deviceCode_.empty()) return;
  auto p = profile(signInProfile_);
  poll_.stop();
  inBackground([this, server = p.server, code = deviceCode_] { return accounts_.poll(server, code); },
               [this](auto result) {
                 if (auto* tokens = std::get_if<Tokens>(&result)) {
                   store_.signIn(signInProfile_.toStdString(), signInProfile_.toStdString(), *tokens);
                   cancelSignIn();
                   say(tr("Signed in."));
                   emit profilesChanged();
                   checkServer();
                   return;
                 }
                 if (auto* failed = std::get_if<Failed>(&result)) {
                   cancelSignIn();
                   say(QString::fromStdString(failed->why));
                   return;
                 }
                 auto wait = poll_.interval() + (std::holds_alternative<SlowDown>(result) ? 5000 : 0);
                 poll_.start(wait);
               });
}

void Backend::signOut(const QString& name) {
  store_.signOut(name.toStdString());
  emit profilesChanged();
  say(tr("Signed out."));
}

void Backend::play() {
  auto s = store_.settings();
  if (!gameProblem_.isEmpty()) {
    say(gameProblem_);
    return;
  }
  if (current_.isEmpty()) {
    say(tr("Choose a profile first."));
    return;
  }
  if (compatibility_ == 2) {
    say(tr("Incompatible version: the server supports %1, your game is %2.")
            .arg(serverVersions_.join(", "), gameVersion_));
    return;
  }
  auto p = profile(current_);
  auto launch = [this, s]() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("RR3_PROFILE", current_);
    env.insert("RR3_FPS_CAP", QString::number(s.fpsCap));
    env.insert("RR3_VSYNC", s.vsync ? "1" : "0");
    env.insert("RR3_VOLUME", QString::number(s.volume));
    env.insert("RR3_MUTE", s.mute ? "1" : "0");
    env.insert("RR3_SESSIONS_KEPT", QString::number(s.sessionsKept));
    QProcess game;
    game.setProgram(clientPath_);
    game.setArguments({"play", QString::fromStdString(s.gameFolder)});
    game.setProcessEnvironment(env);
    game.setStandardOutputFile(QProcess::nullDevice());
    game.setStandardErrorFile(QProcess::nullDevice());
    if (game.startDetached()) {
      say(tr("The game is starting."));
    } else {
      say(tr("The game could not start: %1").arg(game.errorString()));
    }
    setBusy(false);
  };
  auto refresh = store_.refreshToken(current_.toStdString());
  if (p.server.empty() || !refresh) {
    if (!p.server.empty()) say(tr("Not signed in: the game plays offline."));
    launch();
    return;
  }
  // a fresh token for the game (they last minutes)
  setBusy(true);
  inBackground([this, server = p.server, token = *refresh] { return accounts_.refresh(server, token); },
               [this, launch](auto result) {
                 if (auto* tokens = std::get_if<Tokens>(&result)) {
                   auto p = profile(current_);
                   store_.signIn(current_.toStdString(), p.user, *tokens);
                 } else {
                   say(QString::fromStdString(std::get<Failed>(result).why) + tr(" The game plays offline."));
                 }
                 launch();
               });
}

void Backend::setSetting(const QString& key, const QVariant& value) {
  auto s = store_.settings();
  if (key == "fpsCap") s.fpsCap = value.toInt();
  if (key == "vsync") s.vsync = value.toBool();
  if (key == "volume") s.volume = std::clamp(value.toInt(), 0, 100);
  if (key == "mute") s.mute = value.toBool();
  if (key == "sessionsKept") s.sessionsKept = std::clamp(value.toInt(), 1, 200);
  if (key == "gameFolder") {
    auto folder = value.toString();
    if (folder.startsWith("file://")) folder = QUrl(folder).toLocalFile();
    s.gameFolder = folder.toStdString();
  }
  store_.save(s);
  if (key == "gameFolder") {
    readGame();
    checkServer();
  }
  emit settingsChanged();
}

QVariantList Backend::sessions() const {
  QVariantList out;
  QDir dir(logsFolder_ + "/sessions");
  auto names = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
  for (const auto& name : names) {
    QFile errors(dir.filePath(name + "/errors.log"));
    auto count = 0;
    if (errors.open(QIODevice::ReadOnly)) count = static_cast<int>(errors.readAll().count('\n'));
    out.append(QVariantMap{{"name", name}, {"errors", count}});
  }
  return out;
}

QString Backend::readLog(const QString& session, const QString& file) const {
  if (session.contains('/') || session.contains("..") || (file != "console.log" && file != "errors.log")) return {};
  QFile log(logsFolder_ + "/sessions/" + session + "/" + file);
  if (!log.open(QIODevice::ReadOnly)) return tr("(no log)");
  constexpr qint64 kTail = 200000;  // the end of a long log
  if (log.size() > kTail) log.seek(log.size() - kTail);
  return QString::fromUtf8(log.readAll());
}

}  // namespace rr3::launcher
