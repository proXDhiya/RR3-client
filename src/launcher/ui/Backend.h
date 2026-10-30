// What the launcher's screens show and do: profiles and their sign-in, the server's versions, the
// settings, the last sessions' logs, and Play. Network calls run on a worker thread; their answers come
// back on the screens' thread.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <memory>

#include "launcher/application/Accounts.h"
#include "launcher/infrastructure/ProfileStore.h"

namespace rr3::launcher {

class Backend final : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
  Q_PROPERTY(QString current READ current NOTIFY currentChanged)
  Q_PROPERTY(QString status READ status NOTIFY statusChanged)
  Q_PROPERTY(QString signInCode READ signInCode NOTIFY signInChanged)
  Q_PROPERTY(QString signInUrl READ signInUrl NOTIFY signInChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
  Q_PROPERTY(QString gameVersion READ gameVersion NOTIFY settingsChanged)
  Q_PROPERTY(QString gameProblem READ gameProblem NOTIFY settingsChanged)
  Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
  Q_PROPERTY(QVariantList sessions READ sessions NOTIFY sessionsChanged)
  Q_PROPERTY(QStringList serverVersions READ serverVersions NOTIFY serverChanged)
  Q_PROPERTY(int compatibility READ compatibility NOTIFY serverChanged)  // 0 unknown, 1 yes, 2 no, 3 offline

 public:
  Backend(ProfileStore& store, Accounts accounts, QString clientPath, QString logsFolder, QObject* parent = nullptr);
  ~Backend() override { *alive_ = false; }
  Backend(const Backend&) = delete;
  Backend& operator=(const Backend&) = delete;

  QVariantList profiles() const;
  QString current() const { return current_; }
  QString status() const { return status_; }
  QString signInCode() const { return signInCode_; }
  QString signInUrl() const { return signInUrl_; }
  bool busy() const { return busy_; }
  QString gameVersion() const { return gameVersion_; }
  QString gameProblem() const { return gameProblem_; }
  QVariantMap settings() const;
  QVariantList sessions() const;
  QStringList serverVersions() const { return serverVersions_; }
  int compatibility() const { return compatibility_; }

  Q_INVOKABLE void addProfile(const QString& name, const QString& server);
  Q_INVOKABLE void removeProfile(const QString& name);
  Q_INVOKABLE void choose(const QString& name);
  Q_INVOKABLE void signIn(const QString& name);
  Q_INVOKABLE void cancelSignIn();
  Q_INVOKABLE void signOut(const QString& name);
  Q_INVOKABLE void checkServer();
  Q_INVOKABLE void play();
  Q_INVOKABLE void setSetting(const QString& key, const QVariant& value);
  Q_INVOKABLE QString readLog(const QString& session, const QString& file) const;
  Q_INVOKABLE void refreshSessions() { emit sessionsChanged(); }

 signals:
  void profilesChanged();
  void currentChanged();
  void statusChanged();
  void signInChanged();
  void busyChanged();
  void settingsChanged();
  void sessionsChanged();
  void serverChanged();

 private:
  ProfileStore& store_;
  Accounts accounts_;
  QString clientPath_;
  QString logsFolder_;
  QString current_;
  QString status_;
  QString signInCode_;
  QString signInUrl_;
  QString signInProfile_;
  QString gameVersion_;
  QString gameProblem_;
  QStringList serverVersions_;
  int compatibility_ = 0;
  bool busy_ = false;
  std::string deviceCode_;
  QTimer poll_;
  std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);

  void say(const QString& text);
  void setBusy(bool on);
  void readGame();
  Profile profile(const QString& name) const;
  template <typename Work, typename Done>
  void inBackground(Work work, Done done);
  void pollOnce();
};

}  // namespace rr3::launcher
