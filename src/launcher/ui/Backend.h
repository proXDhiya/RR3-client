// What the launcher's pages read and call: the state (settings, game data, the career in use, its
// logo and font from the player's own game), the careers (one account on one server each, or
// offline, with the server's restore points as their backups), the sessions and their logs, the
// live and system figures, the help topics, and Play and Stop.
#pragma once

#include <QObject>
#include <QProcess>
#include <QQuickTextDocument>
#include <QTimer>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <map>
#include <memory>

#include "launcher/application/Accounts.h"
#include "launcher/infrastructure/ProfileStore.h"
#include "platform/Loopback.h"

namespace rr3::launcher {

class Backend final : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariant state READ state NOTIFY stateChanged)
  Q_PROPERTY(QVariant careers READ careers NOTIFY careersChanged)
  Q_PROPERTY(QVariant sessions READ sessions NOTIFY sessionsChanged)
  Q_PROPERTY(QVariant live READ live NOTIFY liveChanged)
  Q_PROPERTY(QVariant system READ systemFigures NOTIFY systemChanged)
  Q_PROPERTY(QString busy READ busy NOTIFY busyChanged)

 public:
  struct Places {
    QString clientPath;    // rr3-client
    QString dataFolder;    // profiles live under <data>/profiles
    QString logsFolder;    // sessions under <logs>/sessions
    QString liveFile;      // the running game's live.json
    QString docsPrefix;    // the help topics (resource folder)
    QString settingsFile;  // launcher.json
  };
  explicit Backend(Places places, QObject* parent = nullptr);
  ~Backend() override;
  Backend(const Backend&) = delete;
  Backend& operator=(const Backend&) = delete;

  QVariant state() const { return state_; }
  QVariant careers() const { return careers_; }
  QVariant sessions() const { return sessions_; }
  QVariant live() const { return live_; }
  QVariant systemFigures() const { return system_; }
  QString busy() const { return busy_; }

  // ---- the game
  Q_INVOKABLE void refresh();
  Q_INVOKABLE void play();
  Q_INVOKABLE void stop();
  Q_INVOKABLE bool saveSettings(const QVariant& data);
  Q_INVOKABLE void importGameData(const QString& how);
  // ---- careers (profiles)
  Q_INVOKABLE void newCareer(const QString& name, const QString& notes);
  // keep: stay signed in after the browser's session ends; create: the server's registration page
  Q_INVOKABLE void signIn(const QString& id, bool keep = false, bool create = false);
  Q_INVOKABLE void signInWithCode();
  Q_INVOKABLE void checkServer(const QString& address);
  Q_INVOKABLE void connectCareer(const QString& id, const QString& address, bool keep, bool create);
  Q_INVOKABLE void disconnectCareer(const QString& id);
  Q_INVOKABLE void cancelSignIn();
  Q_INVOKABLE void signOut(const QString& id);
  Q_INVOKABLE void useCareer(const QString& id);
  Q_INVOKABLE void useAndPlay(const QString& id);
  Q_INVOKABLE void renameCareer(const QString& id, const QString& name, const QString& notes);
  Q_INVOKABLE void setDriverName(const QString& id, const QString& name);
  Q_INVOKABLE void chooseDriverPicture(const QString& id);
  Q_INVOKABLE void removeDriverPicture(const QString& id);
  Q_INVOKABLE void duplicateCareer(const QString& id);
  Q_INVOKABLE void deleteCareer(const QString& id);
  Q_INVOKABLE QVariant careerBackups(const QString& id);
  Q_INVOKABLE void backupCareer(const QString& id, const QString& note);
  Q_INVOKABLE void restoreBackup(const QString& id, const QString& backup);
  Q_INVOKABLE void deleteBackup(const QString& id, const QString& backup);
  Q_INVOKABLE void exportCareer(const QString& id);
  Q_INVOKABLE void importCareer();
  Q_INVOKABLE QVariant careerFiles(const QString& id);
  Q_INVOKABLE QVariant careerFile(const QString& id, const QString& path);
  Q_INVOKABLE void openCareerFolder(const QString& id);
  // ---- sessions
  Q_INVOKABLE QVariant sessionLog(const QString& id, const QString& kind);
  Q_INVOKABLE QVariant sessionMetrics(const QString& id);
  Q_INVOKABLE void deleteSession(const QString& id);
  Q_INVOKABLE void pruneSessions(int keep);
  Q_INVOKABLE void exportSession(const QString& id);
  Q_INVOKABLE void exportMetrics(const QString& id);
  Q_INVOKABLE void openFolder(const QString& what, const QString& id = {});
  // ---- help and text
  Q_INVOKABLE QVariant docTopics();
  Q_INVOKABLE QVariant docTopic(const QString& id, const QVariant& colors, const QString& term);
  Q_INVOKABLE QVariant docSearch(const QString& query);
  // the colouring of a text item of a page (its TextEdit)
  Q_INVOKABLE void highlight(QObject* textEdit, const QString& mode, const QVariant& colors,
                             const QString& term);
  Q_INVOKABLE void copyText(const QString& text);

 signals:
  void stateChanged();
  void careersChanged();
  void sessionsChanged();
  void liveChanged();
  void systemChanged();
  void busyChanged();
  void notify(const QString& kind, const QString& text);
  void gameExited(int code, const QVariant& info);
  void selectCareer(const QString& id);
  void serverChecked(const QVariantMap& result);

 private:
  Places places_;
  ProfileStore store_;
  Accounts accounts_;
  QVariant state_, careers_, sessions_, live_, system_;
  QString busy_;
  QProcess* game_ = nullptr;
  QTimer tick_;
  QTimer systemTick_;
  QTimer poll_;
  double lastBusy_ = 0, lastTotal_ = 0;
  qint64 liveStamp_ = 0;
  QString signInProfile_;
  int signInAttempt_ = 0;  // a newer sign-in or a cancel makes the answers of the older one stale
  bool signInKeep_ = false;
  bool signInWaiting_ = false;  // the browser sign-in is open
  Endpoints signInEndpoints_;
  std::shared_ptr<platform::Loopback> listener_;
  std::map<QString, std::pair<std::string, qint64>>
      access_;  // a career's access token and when it came
  Pkce devicePkce_;
  std::string deviceCode_;
  QString signInCode_, signInUrl_;
  QString iconFile_;
  std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);

  bool running() const;
  QVariantMap settingsMap() const;
  void refreshState();
  void refreshCareers();
  void refreshSessions();
  void onTick();
  void onSystemTick();
  void pollSignIn();
  void signedIn(const Tokens& tokens);
  Profile profileNamed(const QString& id) const;
  std::optional<std::string> accessToken(const QString& id);
  void revokeAtServer(const std::string& server, const std::optional<std::string>& refresh,
                      const QString& done);
  void setBusy(const QString& text);
  void launch();
  QString profileFolder(const QString& id) const;
  QString sessionsFolder() const;
  QString iconFromApk();
  template <typename Work, typename Done>
  void inBackground(Work work, Done done);
};

}  // namespace rr3::launcher
