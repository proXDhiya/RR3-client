#include "launcher/ui/Backend.h"

#include <QClipboard>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <thread>

#include "gamefiles/application/CheckGame.h"
#include "gamefiles/domain/EventDates.h"
#include "gamefiles/infrastructure/FolderGame.h"
#include "gamefiles/infrastructure/GameCipher.h"
#include "platform/Http.h"
#include "platform/Process.h"
#include "saves/application/SaveSync.h"
#include "saves/domain/SaveSet.h"

namespace rr3::launcher {
namespace {

constexpr const char* kVersion = "0.1.0";
const QStringList kQuality{"low", "medium", "high", "ultra"};
const QMap<QString, QString> kQualityProfiles{
    {"low", "AndroidLow"}, {"medium", "AndroidMid"}, {"high", "AndroidHigh"}, {"ultra", "AndroidXtraHigh"}};
const QMap<QString, QString> kQualityLabels{{"low", "Low"}, {"medium", "Medium"}, {"high", "High"}, {"ultra", "Ultra (max)"}};

QVariantMap qualityLabels() {
  QVariantMap out;
  for (auto it = kQualityLabels.begin(); it != kQualityLabels.end(); ++it) out[it.key()] = it.value();
  return out;
}

// the settings of the game, as the launcher has always kept them
QVariantMap defaults() {
  return {{"fps_cap", 60},       {"quality", "high"},   {"width", 1280},   {"height", 720},
          {"fullscreen", false}, {"vsync", false},      {"upscale", "off"}, {"volume", 100},
          {"muted", false},      {"fps_in_title", true}, {"log_level", "INFO"}, {"keep_sessions", 30},
          {"appearance", "system"}};
}

QVariantMap validated(QVariantMap s) {
  auto d = defaults();
  for (auto it = d.begin(); it != d.end(); ++it) {
    if (!s.contains(it.key())) s[it.key()] = it.value();
  }
  if (!QList<int>{30, 60, 120, 144, 0}.contains(s["fps_cap"].toInt())) s["fps_cap"] = 60;
  if (!kQuality.contains(s["quality"].toString())) s["quality"] = "high";
  if (!QStringList{"off", "ultra", "quality", "balanced", "performance", "ss15", "ss2"}.contains(s["upscale"].toString())) {
    s["upscale"] = "off";
  }
  s["width"] = std::clamp(s["width"].toInt(), 640, 7680);
  s["height"] = std::clamp(s["height"].toInt(), 360, 4320);
  s["volume"] = std::clamp(s["volume"].toInt(), 0, 100);
  if (!QStringList{"DEBUG", "INFO", "WARNING", "ERROR"}.contains(s["log_level"].toString())) s["log_level"] = "INFO";
  s["keep_sessions"] = std::clamp(s["keep_sessions"].toInt(), 1, 500);
  if (!QStringList{"system", "dark", "light"}.contains(s["appearance"].toString())) s["appearance"] = "system";
  return s;
}

QJsonObject readJsonFile(const QString& path) {
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) return {};
  return QJsonDocument::fromJson(f.readAll()).object();
}

void writeJsonFile(const QString& path, const QJsonObject& data, bool secret = false) {
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile f(path + ".tmp");
  if (!f.open(QIODevice::WriteOnly)) return;
  f.write(QJsonDocument(data).toJson(QJsonDocument::Indented));
  f.close();
  if (secret) f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
  QFile::remove(path);
  QFile::rename(path + ".tmp", path);
}

QString fileUrl(const QString& path) { return QFile::exists(path) ? QUrl::fromLocalFile(path).toString() : QString(); }

qint64 folderSize(const QString& path) {
  qint64 total = 0;
  QDirIterator it(path, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
  while (it.hasNext()) total += QFileInfo(it.next()).size();
  return total;
}

// ---- help topics (Markdown to the blocks the Help page draws)
struct Topic {
  QString id, title;
  QStringList lines;
};

const QList<QPair<QString, QStringList>> kGroups{
    {"Get started", {"getting-started", "installing", "game-data"}},
    {"Use the launcher", {"playing", "careers", "backups", "export-import", "settings", "events", "server"}},
    {"Monitor", {"performance", "logs"}},
    {"Reference", {"troubleshooting", "files-and-commands"}}};

QString groupOf(const QString& id) {
  for (const auto& [group, ids] : kGroups) {
    if (ids.contains(id)) return group;
  }
  return {};
}

QList<Topic> readTopics(const QString& prefix) {
  QList<Topic> out;
  QDir dir(prefix);
  for (const auto& f : dir.entryList({"*.md"}, QDir::Files, QDir::Name)) {
    QFile file(dir.filePath(f));
    if (!file.open(QIODevice::ReadOnly)) continue;
    auto lines = QString::fromUtf8(file.readAll()).split('\n');
    Topic t;
    t.id = f.mid(3, f.size() - 6);
    t.title = lines.isEmpty() ? f : lines.first().remove(QRegularExpression("^#+\\s*")).trimmed();
    if (!lines.isEmpty()) lines.removeFirst();
    t.lines = lines;
    out.append(t);
  }
  return out;
}

const QRegularExpression kListItem("^(\\s*)([-*]|\\d+\\.)\\s+");

QVariantList parse(const QStringList& lines) {
  QVariantList blocks;
  QStringList para;
  auto flush = [&] {
    if (!para.isEmpty()) {
      blocks.append(QVariantMap{{"type", "p"}, {"text", para.join(' ')}});
      para.clear();
    }
  };
  for (int i = 0; i < lines.size(); ++i) {
    const auto& ln = lines[i];
    auto s = ln.trimmed();
    if (s.startsWith("```")) {
      flush();
      QStringList code;
      for (++i; i < lines.size() && !lines[i].trimmed().startsWith("```"); ++i) code.append(lines[i]);
      blocks.append(QVariantMap{{"type", "code"}, {"text", code.join('\n')}});
    } else if (s.startsWith('#')) {
      flush();
      auto level = s.size() - QString(s).remove(QRegularExpression("^#+")).size();
      blocks.append(QVariantMap{{"type", level <= 2 ? "h2" : "h3"}, {"text", QString(s).remove(QRegularExpression("^#+\\s*")).trimmed()}});
    } else if (s.startsWith('>')) {
      flush();
      QStringList quote;
      for (; i < lines.size() && lines[i].trimmed().startsWith('>'); ++i) quote.append(lines[i].trimmed().mid(1).trimmed());
      --i;
      auto text = quote.join(' ');
      static const QRegularExpression kind("^\\*\\*(\\w+)\\*\\*\\s*(.*)$");
      auto m = kind.match(text);
      QString k = "Note";
      QString body = text;
      if (m.hasMatch() && QStringList{"Tip", "Note", "Important", "Warning"}.contains(m.captured(1))) {
        k = m.captured(1);
        body = m.captured(2);
      }
      blocks.append(QVariantMap{{"type", "callout"}, {"kind", k}, {"text", body}});
    } else if (s.startsWith('|')) {
      flush();
      QVariantList rows;
      for (; i < lines.size() && lines[i].trimmed().startsWith('|'); ++i) {
        auto inner = lines[i].trimmed();
        inner = inner.mid(1, inner.endsWith('|') ? inner.size() - 2 : inner.size() - 1);
        QStringList cells;
        bool separator = true;
        for (auto c : inner.split('|')) {
          c = c.trimmed();
          cells.append(c);
          if (!c.isEmpty() && !QRegularExpression("^:?-{2,}:?$").match(c).hasMatch()) separator = false;
        }
        if (!separator) rows.append(cells);
      }
      --i;
      blocks.append(QVariantMap{{"type", "table"}, {"rows", rows}});
    } else if (kListItem.match(ln).hasMatch()) {
      flush();
      bool ordered = QRegularExpression("^\\s*\\d+\\.").match(ln).hasMatch();
      QStringList items;
      for (; i < lines.size() && kListItem.match(lines[i]).hasMatch(); ++i) {
        auto item = QString(lines[i]).remove(kListItem);
        while (i + 1 < lines.size() && lines[i + 1].startsWith("   ") && !lines[i + 1].trimmed().isEmpty() &&
               !kListItem.match(lines[i + 1]).hasMatch()) {
          item += " " + lines[++i].trimmed();
        }
        items.append(item);
      }
      --i;
      blocks.append(QVariantMap{{"type", ordered ? "ol" : "ul"}, {"items", items}});
    } else if (s.isEmpty()) {
      flush();
    } else {
      para.append(s);
    }
  }
  flush();
  return blocks;
}

QString plain(QString s) {
  static const QRegularExpression markup("\\*\\*([^*]+)\\*\\*|\\*([^*]+)\\*|`([^`]+)`");
  QString out;
  qsizetype pos = 0;
  auto it = markup.globalMatch(s);
  while (it.hasNext()) {
    auto m = it.next();
    out += s.mid(pos, m.capturedStart() - pos);
    out += !m.captured(1).isEmpty() ? m.captured(1) : !m.captured(2).isEmpty() ? m.captured(2) : m.captured(3);
    pos = m.capturedEnd();
  }
  return out + s.mid(pos);
}

QString inlineHtml(const QString& s, const QVariantMap& c, const QString& term, const QMap<QString, QString>& titles,
                   const QString& here) {
  static const QRegularExpression pattern("`([^`]+)`|\\*\\*([^*]+)\\*\\*|(?<![*\\w])\\*([^*]+)\\*(?![*\\w])");
  auto text = [&](const QString& t) {
    auto e = t.toHtmlEscaped();
    if (!term.isEmpty()) {
      QRegularExpression match("(" + QRegularExpression::escape(term.toHtmlEscaped()) + ")",
                               QRegularExpression::CaseInsensitiveOption);
      e.replace(match, QString("<span style=\"background-color:%1; color:%2;\">\\1</span>")
                           .arg(c["match"].toString(), c["text"].toString()));
    }
    return e;
  };
  QString out;
  qsizetype pos = 0;
  auto it = pattern.globalMatch(s);
  while (it.hasNext()) {
    auto m = it.next();
    out += text(s.mid(pos, m.capturedStart() - pos));
    if (!m.captured(1).isNull() && m.capturedStart(1) >= 0) {
      out += QString("<span style=\"font-family:'%1'; background-color:%2; color:%3;\">%4</span>")
                 .arg(c["mono"].toString(), c["codeBg"].toString(), c["codeText"].toString(), text(m.captured(1)));
    } else if (m.capturedStart(2) >= 0) {
      auto tid = titles.value(m.captured(2).toLower());
      if (!tid.isEmpty() && tid != here) {
        out += QString("<a href=\"topic:%1\" style=\"color:%2; text-decoration:none;\"><b>%3</b></a>")
                   .arg(tid, c["link"].toString(), text(m.captured(2)));
      } else {
        out += "<b>" + text(m.captured(2)) + "</b>";
      }
    } else {
      auto inner = m.captured(3);
      auto tid = titles.value(inner.toLower());
      if (!tid.isEmpty() && tid != here) {
        out += QString("<a href=\"topic:%1\" style=\"color:%2; text-decoration:none;\">%3</a>")
                   .arg(tid, c["link"].toString(), text(inner));
      } else {
        out += "<i>" + text(inner) + "</i>";
      }
    }
    pos = m.capturedEnd();
  }
  return out + text(s.mid(pos));
}

// ---- the text viewer's colours (logs, requests, files), set on the whole document at once
class Highlighter final : public QObject {
 public:
  Highlighter(QTextDocument* document, QString mode, const QVariantMap& c, QString term)
      : QObject(document), mode_(std::move(mode)), term_(std::move(term).toLower()) {
    auto fmt = [](const QString& color, bool bold = false, const QString& background = {}) {
      QTextCharFormat f;
      f.setForeground(QColor(color));
      if (bold) f.setFontWeight(QFont::DemiBold);
      if (!background.isEmpty()) f.setBackground(QColor(background));
      return f;
    };
    dim_ = fmt(c["dim"].toString());
    warn_ = fmt(c["warn"].toString());
    error_ = fmt(c["error"].toString());
    ok_ = fmt(c["ok"].toString());
    key_ = fmt(c["key"].toString());
    value_ = fmt(c["value"].toString());
    match_ = fmt(c["text"].toString(), true, c["match"].toString());
    connect(document, &QTextDocument::contentsChange, this, [this](int pos, int, int added) {
      if (!busy_) apply(pos, added);
    });
    apply(0, document->characterCount());
  }

 private:
  QString mode_, term_;
  QTextCharFormat dim_, warn_, error_, ok_, key_, value_, match_;
  bool busy_ = false;
  QTextDocument* doc() const { return qobject_cast<QTextDocument*>(parent()); }

  void apply(int pos, int length) {
    auto* d = doc();
    if (d == nullptr) return;
    auto block = d->findBlock(pos);
    auto end = d->findBlock(std::max(pos, pos + length - 1));
    if (!block.isValid()) return;
    int start = block.position();
    int stop = end.isValid() ? end.position() + end.length() : d->characterCount();
    while (block.isValid() && block.position() < stop) {
      block.layout()->setFormats(ranges(block.text()));
      block = block.next();
    }
    busy_ = true;
    d->markContentsDirty(start, stop - start);
    busy_ = false;
  }

  QList<QTextLayout::FormatRange> ranges(const QString& text) const {
    static const QRegularExpression level("\\b(ERROR|CRITICAL|FATAL|Traceback|WARNING|WARN)\\b");
    static const QRegularExpression stamp(
        "^\\s*(\\d{4}-\\d\\d-\\d\\d \\d\\d:\\d\\d:\\d\\d(\\.\\d+)?|\\d+:\\d\\d:\\d\\d(\\.\\d+)?|[0-9a-f]{8}:)");
    static const QRegularExpression jsonKey("\"([^\"\\\\]|\\\\.)*\"(?=\\s*:)");
    static const QRegularExpression jsonValue("\"([^\"\\\\]|\\\\.)*\"|\\b-?\\d+(\\.\\d+)?\\b|\\btrue\\b|\\bfalse\\b|\\bnull\\b");
    static const QRegularExpression httpStatus("^\\S+\\s+(\\d{3}|0)\\b");
    struct Span {
      int start, length;
      const QTextCharFormat* format;
    };
    std::vector<Span> spans;
    auto add = [&spans](int start, int length, const QTextCharFormat& f) {
      if (length > 0) spans.push_back({start, length, &f});
    };
    if (mode_ == "log" || mode_ == "console") {
      auto m = level.match(text.left(120));
      if (m.hasMatch()) {
        bool bad = QStringList{"ERROR", "CRITICAL", "FATAL", "Traceback"}.contains(m.captured(1));
        add(0, static_cast<int>(text.size()), bad ? error_ : warn_);
      }
      // the client's own game lines: [game 6 ...] errors, [game 5 ...] warnings
      if (text.startsWith("[game 6 ") || text.startsWith("[game 7 ")) add(0, static_cast<int>(text.size()), error_);
      if (text.startsWith("[game 5 ")) add(0, static_cast<int>(text.size()), warn_);
      auto st = stamp.match(text);
      if (st.hasMatch()) add(0, static_cast<int>(st.capturedEnd()), dim_);
    } else if (mode_ == "net") {
      auto st = stamp.match(text);
      if (st.hasMatch()) add(0, static_cast<int>(st.capturedEnd()), dim_);
      auto m = httpStatus.match(text);
      if (m.hasMatch()) {
        auto code = m.captured(1);
        add(static_cast<int>(m.capturedStart(1)), static_cast<int>(code.size()),
            code.startsWith('2') ? ok_ : (code[0] == '0' || code[0] == '5') ? error_ : warn_);
      }
    } else if (mode_ == "json") {
      for (auto it = jsonValue.globalMatch(text); it.hasNext();) {
        auto m = it.next();
        add(static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength()), value_);
      }
      for (auto it = jsonKey.globalMatch(text); it.hasNext();) {
        auto m = it.next();
        add(static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength()), key_);
      }
    } else if (mode_ == "hex" && text.size() > 10) {
      add(0, 9, dim_);
      add(text.size() > 60 ? static_cast<int>(text.size()) - 17 : static_cast<int>(text.size()), 17, dim_);
    }
    if (!term_.isEmpty()) {
      auto low = text.toLower();
      for (qsizetype i = low.indexOf(term_); i >= 0; i = low.indexOf(term_, i + term_.size())) {
        add(static_cast<int>(i), static_cast<int>(term_.size()), match_);
      }
    }
    // overlapping spans: the later one wins, as sorted, separate ranges
    QList<QTextLayout::FormatRange> out;
    if (spans.empty()) return out;
    std::vector<int> cuts;
    for (const auto& s : spans) {
      cuts.push_back(s.start);
      cuts.push_back(s.start + s.length);
    }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());
    for (std::size_t k = 0; k + 1 < cuts.size(); ++k) {
      int a = cuts[k];
      int b = cuts[k + 1];
      const QTextCharFormat* format = nullptr;
      for (auto it = spans.rbegin(); it != spans.rend(); ++it) {
        if (it->start <= a && b <= it->start + it->length) {
          format = it->format;
          break;
        }
      }
      if (format == nullptr) continue;
      if (!out.isEmpty() && out.last().format == *format && out.last().start + out.last().length == a) {
        out.last().length += b - a;
      } else {
        QTextLayout::FormatRange r;
        r.start = a;
        r.length = b - a;
        r.format = *format;
        out.append(r);
      }
    }
    return out;
  }
};

}  // namespace

Backend::Backend(Places places, QObject* parent)
    : QObject(parent),
      places_(std::move(places)),
      store_((places_.dataFolder + "/profiles").toStdString(), places_.settingsFile.toStdString()),
      accounts_(&platform::http) {
  connect(&tick_, &QTimer::timeout, this, &Backend::onTick);
  connect(&systemTick_, &QTimer::timeout, this, &Backend::onSystemTick);
  connect(&poll_, &QTimer::timeout, this, &Backend::pollSignIn);
  tick_.start(500);
  systemTick_.start(2000);
  refresh();
  onSystemTick();
}

Backend::~Backend() { *alive_ = false; }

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

bool Backend::running() const { return game_ != nullptr && game_->state() != QProcess::NotRunning; }

void Backend::setBusy(const QString& text) {
  busy_ = text;
  emit busyChanged();
}

QString Backend::profileFolder(const QString& id) const {
  if (!validProfileName(id.toStdString())) return {};
  return places_.dataFolder + "/profiles/" + id;
}

QVariantMap Backend::settingsMap() const {
  auto all = readJsonFile(places_.settingsFile).toVariantMap();
  QVariantMap s;
  auto d = defaults();
  for (auto it = d.begin(); it != d.end(); ++it) {
    if (all.contains(it.key())) s[it.key()] = all[it.key()];
  }
  return validated(s);
}

// ---- the game's logo: the launcher icon of the player's own APK, kept in the launcher's cache
QString Backend::iconFromApk() {
  auto folder = readJsonFile(places_.settingsFile).value("game_folder").toString();
  if (folder.isEmpty()) return {};
  auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/icon.png";
  if (QFile::exists(cache)) return cache;
  gamefiles::FolderGame game(folder.toStdString());
  for (const char* name : {"res/o-.png", "res/mipmap-xxxhdpi-v4/ic_launcher.png", "res/mipmap-xxhdpi-v4/ic_launcher.png",
                           "res/mipmap-xhdpi-v4/ic_launcher.png", "res/drawable-xxxhdpi-v4/ic_launcher.png",
                           "res/drawable-xxhdpi-v4/ic_launcher.png", "res/drawable-xhdpi-v4/icon.png"}) {
    auto bytes = game.apkEntry(name);
    if (!bytes || bytes->empty()) continue;
    QDir().mkpath(QFileInfo(cache).absolutePath());
    QFile out(cache);
    if (out.open(QIODevice::WriteOnly)) {
      out.write(reinterpret_cast<const char*>(bytes->data()), static_cast<qint64>(bytes->size()));
      return cache;
    }
  }
  return {};
}

void Backend::refresh() {
  refreshState();
  refreshCareers();
  refreshSessions();
}

void Backend::refreshState() {
  auto launcher = readJsonFile(places_.settingsFile);
  auto folder = launcher.value("game_folder").toString();
  bool libs = false;
  bool dataReady = false;
  QString apk;
  QString version = "14.0.1";
  if (!folder.isEmpty()) {
    gamefiles::FolderGame game(folder.toStdString());
    auto report = gamefiles::CheckGame(game).run();
    libs = report.version.has_value();
    dataReady = report.complete();
    if (report.version) version = QString::fromStdString(report.version->text());
    apk = QFileInfo(QString::fromStdString(game.apkPath().string())).fileName();
  }
  if (iconFile_.isEmpty()) iconFile_ = iconFromApk();
  auto depot = folder + "/files/.depot/";
  QVariantMap active;
  auto chosen = launcher.value("profile").toString();
  for (const auto& p : store_.list()) {
    if (QString::fromStdString(p.name) != chosen) continue;
    auto meta = readJsonFile(profileFolder(chosen) + "/profile.json");
    active = {{"id", chosen}, {"name", chosen}, {"modified", QFileInfo(profileFolder(chosen)).lastModified().toString(Qt::ISODate)},
              {"notes", meta.value("notes").toString()}};
  }
  state_ = QVariantMap{{"version", kVersion},
                       {"running", running()},
                       {"settings", settingsMap()},
                       {"defaults", defaults()},
                       {"active", active.isEmpty() ? QVariant() : QVariant(active)},
                       {"apk", apk},
                       {"libs", libs},
                       {"dataReady", dataReady},
                       {"dataBytes", -1},
                       {"gameVersion", version},
                       {"gameFolder", folder},
                       {"icon", fileUrl(iconFile_)},
                       {"hero", QString()},
                       {"fontDisplay", fileUrl(depot + "EurostileLTStd-BoldEx2.otf")},
                       {"fontDisplayLight", fileUrl(depot + "EurostileLTStd-Ex2.otf")},
                       {"qualityLabels", qualityLabels()},
                       {"signInCode", signInCode_},
                       {"signInUrl", signInUrl_},
                       {"server", QVariantMap()},
                       {"serverDefaults", QVariantMap()}};
  emit stateChanged();
  if (!folder.isEmpty()) {
    inBackground([path = folder + "/files"] { return folderSize(path); },
                 [this](qint64 bytes) {
                   auto s = state_.toMap();
                   s["dataBytes"] = bytes;
                   state_ = s;
                   emit stateChanged();
                 });
  }
}

void Backend::refreshCareers() {
  auto chosen = readJsonFile(places_.settingsFile).value("profile").toString();
  // play history from the sessions
  QMap<QString, QVariantMap> stats;
  for (const auto& v : sessions_.toList()) {
    auto s = v.toMap();
    auto& st = stats[s["save_slot"].toString()];
    st["sessions"] = st["sessions"].toInt() + 1;
    st["playSeconds"] = st["playSeconds"].toDouble() + s["duration_s"].toDouble();
    st["lastPlayed"] = std::max(st["lastPlayed"].toString(), s["started"].toString());
  }
  QVariantList out;
  for (const auto& p : store_.list()) {
    auto id = QString::fromStdString(p.name);
    auto folder = profileFolder(id);
    auto meta = readJsonFile(folder + "/profile.json");
    auto st = stats.value(id);
    QString picture = folder + "/driver.png";
    QVariantMap career{{"id", id},
                       {"name", id},
                       {"notes", meta.value("notes").toString()},
                       {"created", meta.value("created").toString(QFileInfo(folder).birthTime().toString(Qt::ISODate))},
                       {"modified", QFileInfo(folder).lastModified().toString(Qt::ISODate)},
                       {"driverName", meta.value("driver").toString(QString::fromStdString(p.user))},
                       {"driverPicture", QFile::exists(picture) ? fileUrl(picture) + "?" +
                                                                    QString::number(QFileInfo(picture).lastModified().toSecsSinceEpoch())
                                                              : QString()},
                       {"origin", p.server.empty() ? QString("offline") : QString::fromStdString(p.server)},
                       {"server", QString::fromStdString(p.server)},
                       {"signedIn", p.signedIn},
                       {"active", id == chosen},
                       {"size", 0},
                       {"backups", meta.value("backups").toInt()},
                       {"sessions", st.value("sessions", 0)},
                       {"playSeconds", st.value("playSeconds", 0)},
                       {"lastPlayed", st.value("lastPlayed", "")},
                       {"playingNow", id == chosen && running()}};
    out.append(career);
  }
  std::sort(out.begin(), out.end(), [](const QVariant& a, const QVariant& b) {
    auto x = a.toMap();
    auto y = b.toMap();
    if (x["active"].toBool() != y["active"].toBool()) return x["active"].toBool();
    return x["modified"].toString() > y["modified"].toString();
  });
  careers_ = out;
  emit careersChanged();
  // sizes, off the screens' thread
  QStringList ids;
  for (const auto& c : out) ids.append(c.toMap()["id"].toString());
  inBackground(
      [this, ids] {
        QMap<QString, qint64> sizes;
        for (const auto& id : ids) sizes[id] = folderSize(profileFolder(id));
        return sizes;
      },
      [this](const QMap<QString, qint64>& sizes) {
        auto list = careers_.toList();
        for (auto& c : list) {
          auto m = c.toMap();
          m["size"] = sizes.value(m["id"].toString());
          c = m;
        }
        careers_ = list;
        emit careersChanged();
      });
}

void Backend::refreshSessions() {
  QVariantList out;
  QDir dir(places_.logsFolder + "/sessions");
  for (const auto& name : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
    auto info = readJsonFile(dir.filePath(name + "/session.json")).toVariantMap();
    if (info.isEmpty()) info = {{"id", name}, {"status", "unknown"}};
    info["id"] = name;
    if (info["status"].toString() == "running" && !running()) info["status"] = "stopped";
    info["hasMetrics"] = QFile::exists(dir.filePath(name + "/metrics.csv"));
    info.remove("settings");
    out.append(info);
  }
  sessions_ = out;
  emit sessionsChanged();
}

void Backend::onTick() {
  static bool wasRunning = false;
  bool now = running();
  if (now != wasRunning) {
    wasRunning = now;
    if (!now) {
      live_ = QVariantMap();
      emit liveChanged();
    }
    refresh();
  }
  if (!now) return;
  QFileInfo file(places_.liveFile);
  if (!file.exists() || file.lastModified().toMSecsSinceEpoch() == liveStamp_) return;
  liveStamp_ = file.lastModified().toMSecsSinceEpoch();
  auto data = readJsonFile(places_.liveFile).toVariantMap();
  if (data.value("state").toString() != "exited" && !data.isEmpty()) {
    live_ = data;
    emit liveChanged();
  }
}

void Backend::onSystemTick() {
  if (running()) return;
  auto s = platform::systemStats();
  double pct = lastTotal_ > 0 ? 100.0 * (s.busySeconds - lastBusy_) / std::max(1e-6, s.totalSeconds - lastTotal_) : 0.0;
  lastBusy_ = s.busySeconds;
  lastTotal_ = s.totalSeconds;
  system_ = QVariantMap{{"cpuPct", pct},
                        {"cores", s.cores},
                        {"memUsed", s.memTotalMb - s.memAvailableMb},
                        {"memTotal", s.memTotalMb},
                        {"gpu", QVariantMap()}};
  emit systemChanged();
}

// ---- the game
void Backend::play() {
  if (running()) return;
  auto launcher = readJsonFile(places_.settingsFile);
  if (launcher.value("game_folder").toString().isEmpty()) {
    emit notify("error", "Game data is missing. Import it in Settings → Game files.");
    return;
  }
  auto chosen = launcher.value("profile").toString();
  if (chosen.isEmpty()) {
    emit notify("error", "Choose a career first (Careers).");
    return;
  }
  auto refresh = store_.refreshToken(chosen.toStdString());
  Profile profile;
  for (const auto& p : store_.list()) {
    if (QString::fromStdString(p.name) == chosen) profile = p;
  }
  if (profile.server.empty() || !refresh) {
    launch();
    return;
  }
  setBusy("Signing in");
  inBackground([this, server = profile.server, token = *refresh] { return accounts_.refresh(server, token); },
               [this, chosen, user = profile.user](const std::variant<Tokens, Failed>& result) {
                 setBusy("");
                 if (const auto* tokens = std::get_if<Tokens>(&result)) {
                   store_.signIn(chosen.toStdString(), user, *tokens);
                 } else {
                   emit notify("error", QString::fromStdString(std::get<Failed>(result).why) + " The game plays offline.");
                 }
                 launch();
               });
}

void Backend::launch() {
  auto s = settingsMap();
  auto launcher = readJsonFile(places_.settingsFile);
  QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
  env.insert("RR3_PROFILE", launcher.value("profile").toString());
  env.insert("RR3_FPS", QString::number(s["fps_cap"].toInt()));
  env.insert("RR3_QUALITY_PROFILE", kQualityProfiles.value(s["quality"].toString(), "AndroidHigh"));
  env.insert("RR3_VOLUME", QString::number(s["volume"].toInt()));
  env.insert("RR3_LOG_LEVEL", s["log_level"].toString());
  env.insert("RR3_VSYNC", s["vsync"].toBool() ? "1" : "0");
  env.insert("RR3_TITLE_FPS", s["fps_in_title"].toBool() ? "1" : "0");
  env.insert("RR3_UPSCALE", s["upscale"].toString());
  env.insert("RR3_SESSIONS_KEPT", QString::number(s["keep_sessions"].toInt()));
  if (s["muted"].toBool()) env.insert("RR3_MUTE", "1");
  QStringList args{"play", "--width", QString::number(s["width"].toInt()), "--height", QString::number(s["height"].toInt())};
  if (s["fullscreen"].toBool()) args.append("--fullscreen");
  args.append(launcher.value("game_folder").toString());
  delete game_;
  game_ = new QProcess(this);
  game_->setProcessEnvironment(env);
  game_->setStandardOutputFile(QProcess::nullDevice());
  game_->setStandardErrorFile(QProcess::nullDevice());
  connect(game_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
    refreshSessions();
    auto latest = sessions_.toList().isEmpty() ? QVariantMap() : sessions_.toList().first().toMap();
    emit gameExited(status == QProcess::CrashExit ? -11 : code, latest);
    refresh();
  });
  game_->start(places_.clientPath, args);
  if (!game_->waitForStarted(5000)) {
    emit notify("error", "The game could not start: " + game_->errorString());
    return;
  }
  emit notify("info", "Starting Real Racing 3…");
  onTick();
}

void Backend::stop() {
  if (!running()) return;
  game_->terminate();  // the game saves as it closes
  emit notify("info", "Closing the game. It saves your progress first.");
}

bool Backend::saveSettings(const QVariant& data) {
  auto s = validated(data.toMap());
  auto launcher = readJsonFile(places_.settingsFile);
  for (auto it = s.begin(); it != s.end(); ++it) launcher[it.key()] = QJsonValue::fromVariant(it.value());
  writeJsonFile(places_.settingsFile, launcher);
  refreshState();
  return true;
}

void Backend::importGameData(const QString& how) {
  if (running()) {
    emit notify("error", "Close the game first.");
    return;
  }
  QString folder;
  if (how == "folder") {
    folder = QFileDialog::getExistingDirectory(nullptr, "The folder with your APK and the game data");
  } else {
    auto zip = QFileDialog::getOpenFileName(nullptr, "Game data (.zip)", QDir::homePath(), "Zip archives (*.zip)");
    if (zip.isEmpty()) return;
    folder = places_.dataFolder + "/game";
    QDir().mkpath(folder);
    setBusy("Importing game data");
    auto* unzip = new QProcess(this);
    connect(unzip, &QProcess::finished, this, [this, unzip, folder](int code) {
      unzip->deleteLater();
      setBusy("");
      if (code != 0) {
        emit notify("error", "The archive could not be read.");
        return;
      }
      auto launcher = readJsonFile(places_.settingsFile);
      launcher["game_folder"] = folder;
      writeJsonFile(places_.settingsFile, launcher);
      iconFile_.clear();
      refreshState();
      emit notify("ok", "Game data imported.");
    });
    unzip->start("unzip", {"-oq", zip, "-d", folder});
    return;
  }
  if (folder.isEmpty()) return;
  gamefiles::FolderGame game(folder.toStdString());
  auto report = gamefiles::CheckGame(game).run();
  auto launcher = readJsonFile(places_.settingsFile);
  launcher["game_folder"] = folder;
  writeJsonFile(places_.settingsFile, launcher);
  iconFile_.clear();
  refreshState();
  if (report.complete()) {
    emit notify("ok", "Game data found: Real Racing 3 " + QString::fromStdString(report.version->text()) + ".");
  } else {
    emit notify("error", QString::fromStdString(gamefiles::CheckGame::describe(report)).trimmed());
  }
}

// ---- careers (profiles)
void Backend::newCareer(const QString& name, const QString& notes) {
  std::string why;
  auto id = name.trimmed();
  id.replace(QRegularExpression("[^A-Za-z0-9_-]+"), "-");
  if (!store_.create(id.toStdString(), "", why)) {
    emit notify("error", QString::fromStdString(why));
    return;
  }
  QJsonObject meta{{"notes", notes}, {"created", QDateTime::currentDateTime().toString(Qt::ISODate)}};
  writeJsonFile(profileFolder(id) + "/profile.json", meta);
  emit notify("ok", "Career '" + id + "' created. It plays offline until it has a server.");
  refreshCareers();
  emit selectCareer(id);
}

void Backend::newServerCareer(const QString& name, const QString& server) {
  std::string why;
  auto id = name.trimmed();
  id.replace(QRegularExpression("[^A-Za-z0-9_-]+"), "-");
  if (!store_.create(id.toStdString(), server.trimmed().toStdString(), why)) {
    emit notify("error", QString::fromStdString(why));
    return;
  }
  writeJsonFile(profileFolder(id) + "/profile.json", {{"created", QDateTime::currentDateTime().toString(Qt::ISODate)}});
  refreshCareers();
  emit selectCareer(id);
  signIn(id);
}

void Backend::signIn(const QString& id) {
  Profile profile;
  for (const auto& p : store_.list()) {
    if (QString::fromStdString(p.name) == id) profile = p;
  }
  if (profile.server.empty()) {
    emit notify("error", "This career plays offline: it has no server to sign in to.");
    return;
  }
  signInProfile_ = id;
  setBusy("Signing in");
  inBackground([this, server = profile.server] { return accounts_.startSignIn(server); },
               [this](const std::variant<DeviceCode, Failed>& result) {
                 if (const auto* failed = std::get_if<Failed>(&result)) {
                   setBusy("");
                   emit notify("error", QString::fromStdString(failed->why));
                   return;
                 }
                 const auto& code = std::get<DeviceCode>(result);
                 deviceCode_ = code.deviceCode;
                 signInCode_ = QString::fromStdString(code.userCode);
                 signInUrl_ = QString::fromStdString(code.verificationUrl);
                 refreshState();
                 emit notify("info", "Confirm the sign-in in your browser. The code is " + signInCode_ + ".");
                 QDesktopServices::openUrl(QUrl(signInUrl_));
                 poll_.start(std::max(code.interval, 1) * 1000);
               });
}

void Backend::cancelSignIn() {
  poll_.stop();
  deviceCode_.clear();
  signInCode_.clear();
  signInUrl_.clear();
  setBusy("");
  refreshState();
}

void Backend::pollSignIn() {
  if (deviceCode_.empty()) return;
  Profile profile;
  for (const auto& p : store_.list()) {
    if (QString::fromStdString(p.name) == signInProfile_) profile = p;
  }
  poll_.stop();
  inBackground([this, server = profile.server, code = deviceCode_] { return accounts_.poll(server, code); },
               [this](const PollResult& result) {
                 if (const auto* tokens = std::get_if<Tokens>(&result)) {
                   store_.signIn(signInProfile_.toStdString(), signInProfile_.toStdString(), *tokens);
                   cancelSignIn();
                   emit notify("ok", "Signed in.");
                   refreshCareers();
                   return;
                 }
                 if (const auto* failed = std::get_if<Failed>(&result)) {
                   cancelSignIn();
                   emit notify("error", QString::fromStdString(failed->why));
                   return;
                 }
                 poll_.start(poll_.interval() + (std::holds_alternative<SlowDown>(result) ? 5000 : 0));
               });
}

void Backend::signOut(const QString& id) {
  store_.signOut(id.toStdString());
  emit notify("ok", "Signed out.");
  refreshCareers();
}

void Backend::useCareer(const QString& id) {
  auto launcher = readJsonFile(places_.settingsFile);
  launcher["profile"] = id;
  writeJsonFile(places_.settingsFile, launcher);
  emit notify("ok", "'" + id + "' is used when you press Play.");
  refresh();
}

void Backend::useAndPlay(const QString& id) {
  useCareer(id);
  play();
}

void Backend::renameCareer(const QString& id, const QString& name, const QString& notes) {
  auto folder = profileFolder(id);
  auto meta = readJsonFile(folder + "/profile.json");
  meta["notes"] = notes;
  writeJsonFile(folder + "/profile.json", meta);
  auto target = name.trimmed();
  target.replace(QRegularExpression("[^A-Za-z0-9_-]+"), "-");
  if (!target.isEmpty() && target != id && validProfileName(target.toStdString())) {
    if (QDir().rename(folder, profileFolder(target))) {
      auto launcher = readJsonFile(places_.settingsFile);
      if (launcher.value("profile").toString() == id) {
        launcher["profile"] = target;
        writeJsonFile(places_.settingsFile, launcher);
      }
    }
  }
  refresh();
}

void Backend::setDriverName(const QString& id, const QString& name) {
  auto file = profileFolder(id) + "/profile.json";
  auto meta = readJsonFile(file);
  meta["driver"] = name.trimmed();
  writeJsonFile(file, meta);
  refreshCareers();
}

void Backend::chooseDriverPicture(const QString& id) {
  auto picked = QFileDialog::getOpenFileName(nullptr, "Driver picture", QDir::homePath(), "Pictures (*.png *.jpg *.jpeg)");
  if (picked.isEmpty()) return;
  QImage image(picked);
  if (image.isNull()) {
    emit notify("error", "That file is not a picture.");
    return;
  }
  auto side = std::min(image.width(), image.height());
  image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side)
      .scaled(256, 256, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
      .save(profileFolder(id) + "/driver.png");
  refreshCareers();
}

void Backend::removeDriverPicture(const QString& id) {
  QFile::remove(profileFolder(id) + "/driver.png");
  refreshCareers();
}

void Backend::duplicateCareer(const QString& id) {
  auto source = profileFolder(id);
  QString target;
  for (int n = 2; target.isEmpty() || QDir(target).exists(); ++n) target = source + "-" + QString::number(n);
  std::error_code error;
  std::filesystem::copy(source.toStdString(), target.toStdString(), std::filesystem::copy_options::recursive, error);
  QFile::remove(target + "/server.json");  // a copy plays offline: the account stays with the original
  QFile::remove(target + "/save.json");
  emit notify(error ? "error" : "ok", error ? QString::fromStdString(error.message()) : "Copied to '" + QFileInfo(target).fileName() + "'.");
  refreshCareers();
}

void Backend::deleteCareer(const QString& id) {
  if (store_.remove(id.toStdString())) emit notify("ok", "'" + id + "' deleted.");
  refreshCareers();
}

// the server's restore points of the career's save are its backups
QVariant Backend::careerBackups(const QString& id) {
  auto server = readJsonFile(profileFolder(id) + "/server.json");
  if (server.value("url").toString().isEmpty() || server.value("token").toString().isEmpty()) return QVariantList();
  platform::HttpRequest request;
  request.url = (server.value("url").toString() + "/" + state_.toMap()["gameVersion"].toString() + "/save/restore-points").toStdString();
  request.headers = {{"Authorization", "Bearer " + server.value("token").toString().toStdString()}};
  std::string why;
  auto reply = platform::http(request, why);
  QVariantList out;
  if (!reply || reply->status != 200) return out;
  auto points = QJsonDocument::fromJson(QByteArray(reinterpret_cast<const char*>(reply->body.data()),
                                                   static_cast<qsizetype>(reply->body.size()))).array();
  for (const auto& p : points) {
    auto o = p.toObject();
    out.append(QVariantMap{{"id", QString::number(o.value("revision").toInteger())},
                           {"created", o.value("saved").toString()},
                           {"kind", "auto"},
                           {"note", "revision " + QString::number(o.value("revision").toInteger())},
                           {"size", o.value("size").toInteger()}});
  }
  auto meta = readJsonFile(profileFolder(id) + "/profile.json");
  meta["backups"] = static_cast<int>(out.size());
  writeJsonFile(profileFolder(id) + "/profile.json", meta);
  return out;
}

void Backend::backupCareer(const QString& id, const QString& note) {
  (void)note;
  auto server = readJsonFile(profileFolder(id) + "/server.json");
  if (server.value("token").toString().isEmpty()) {
    emit notify("error", "Backups are the server's restore points: sign this career in to a server first.");
    return;
  }
  setBusy("Saving to the server");
  inBackground(
      [this, id, server] {
        saves::SaveSync sync(profileFolder(id).toStdString(),
                             {server.value("url").toString().toStdString(), state_.toMap()["gameVersion"].toString().toStdString(),
                              server.value("token").toString().toStdString(), {}, {}},
                             &platform::http, [](const std::string&) {});
        return sync.upload();
      },
      [this](saves::SaveSync::Upload result) {
        setBusy("");
        using U = saves::SaveSync::Upload;
        emit notify(result == U::Done || result == U::Unchanged ? "ok" : "error",
                    result == U::Done        ? "Saved on the server: a new restore point."
                    : result == U::Unchanged ? "Nothing changed since the last restore point."
                    : result == U::Stale     ? "The server has a newer save (played elsewhere)."
                                             : "The server could not be reached.");
        refreshCareers();
      });
}

void Backend::restoreBackup(const QString& id, const QString& backup) {
  auto server = readJsonFile(profileFolder(id) + "/server.json");
  platform::HttpRequest request;
  request.method = "POST";
  request.url = (server.value("url").toString() + "/" + state_.toMap()["gameVersion"].toString() + "/save/restore-points/" +
                 backup + "/restore").toStdString();
  request.headers = {{"Authorization", "Bearer " + server.value("token").toString().toStdString()}};
  std::string why;
  auto reply = platform::http(request, why);
  if (reply && reply->status == 200) {
    QFile::remove(profileFolder(id) + "/save.json");  // the server's revision is put in place at the next start
    emit notify("ok", "Restored on the server. It is in place the next time you play.");
  } else {
    emit notify("error", "The server did not restore it.");
  }
}

void Backend::deleteBackup(const QString&, const QString&) {
  emit notify("info", "Restore points are kept by the server; its admin removes them.");
}

void Backend::exportCareer(const QString& id) {
  auto file = QFileDialog::getSaveFileName(nullptr, "Export career", QDir::homePath() + "/" + id + ".rr3save",
                                           "RR3 saves (*.rr3save)");
  if (file.isEmpty()) return;
  saves::Files files;
  auto root = profileFolder(id);
  QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
  while (it.hasNext()) {
    auto path = it.next();
    auto rel = QDir(root).relativeFilePath(path).toStdString();
    if (!saves::isProgress(rel)) continue;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) continue;
    auto bytes = f.readAll();
    files[rel] = saves::Bytes(bytes.begin(), bytes.end());
  }
  auto block = saves::pack(files);
  QFile out(file);
  if (out.open(QIODevice::WriteOnly)) {
    out.write(reinterpret_cast<const char*>(block.data()), static_cast<qint64>(block.size()));
    emit notify("ok", "Exported to " + file + ".");
  }
}

void Backend::importCareer() {
  auto file = QFileDialog::getOpenFileName(nullptr, "Import career", QDir::homePath(), "RR3 saves (*.rr3save)");
  if (file.isEmpty()) return;
  QFile in(file);
  if (!in.open(QIODevice::ReadOnly)) return;
  auto bytes = in.readAll();
  auto files = saves::unpack(saves::Bytes(bytes.begin(), bytes.end()));
  if (!files) {
    emit notify("error", "That file is not an exported career.");
    return;
  }
  auto id = QFileInfo(file).completeBaseName();
  id.replace(QRegularExpression("[^A-Za-z0-9_-]+"), "-");
  while (QDir(profileFolder(id)).exists()) id += "-2";
  std::string why;
  store_.create(id.toStdString(), "", why);
  for (const auto& [rel, content] : *files) {
    auto path = profileFolder(id) + "/" + QString::fromStdString(rel);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile out(path);
    if (out.open(QIODevice::WriteOnly)) out.write(reinterpret_cast<const char*>(content.data()), static_cast<qint64>(content.size()));
  }
  emit notify("ok", "Imported as '" + id + "'.");
  refreshCareers();
  emit selectCareer(id);
}

QVariant Backend::careerFiles(const QString& id) {
  QVariantList out;
  auto root = profileFolder(id);
  QDirIterator it(root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
  while (it.hasNext()) {
    auto path = it.next();
    auto rel = QDir(root).relativeFilePath(path);
    QString group = "Other";
    QString desc = "Game file";
    if (rel.startsWith("overlay/doc/") || saves::isProgress(rel.toStdString())) {
      group = "Progress";
      desc = "Saved by the game";
    }
    if (rel.contains("/CC_Data/")) {
      group = "Online sync cache";
      desc = "CloudCell sync data the game keeps";
    }
    if (rel.contains("/customisation/")) {
      group = "Liveries";
      desc = "Car paint jobs";
    }
    if (rel.endsWith(".2.dat.bak")) {
      group = "Game's own backups";
      desc = "The game's previous copy of a progress file";
    }
    if (rel.startsWith("internal/")) {
      group = "Device";
      desc = "Answers the game stored on this device";
    }
    if (rel == "server.json" || rel == "save.json" || rel == "profile.json") continue;  // the account's, not the game's
    out.append(QVariantMap{{"path", rel}, {"name", QFileInfo(path).fileName()}, {"shown", rel}, {"group", group},
                           {"desc", desc}, {"size", QFileInfo(path).size()}});
  }
  const QStringList order{"Progress", "Liveries", "Device", "Online sync cache", "Game's own backups", "Other"};
  std::sort(out.begin(), out.end(), [&order](const QVariant& a, const QVariant& b) {
    auto x = a.toMap();
    auto y = b.toMap();
    auto gx = order.indexOf(x["group"].toString());
    auto gy = order.indexOf(y["group"].toString());
    return gx != gy ? gx < gy : x["shown"].toString() < y["shown"].toString();
  });
  return out;
}

QVariant Backend::careerFile(const QString& id, const QString& path) {
  auto root = QDir(profileFolder(id)).canonicalPath();
  auto full = QFileInfo(root + "/" + path).canonicalFilePath();
  if (root.isEmpty() || !full.startsWith(root + "/") || path.contains("server.json")) {
    return QVariantMap{{"kind", "error"}, {"text", ""}, {"note", "That file is not part of this career."}};
  }
  QFile f(full);
  if (!f.open(QIODevice::ReadOnly)) return QVariantMap{{"kind", "error"}, {"text", ""}, {"note", "It cannot be read."}};
  auto data = f.read(4 << 20);
  auto json = QJsonDocument::fromJson(data);
  if (!json.isNull()) return QVariantMap{{"kind", "json"}, {"text", QString::fromUtf8(json.toJson(QJsonDocument::Indented))}, {"note", "JSON"}};
  auto text = QString::fromUtf8(data);
  bool printable = std::all_of(text.begin(), text.begin() + std::min<qsizetype>(4096, text.size()),
                               [](QChar c) { return c.isPrint() || c == '\n' || c == '\r' || c == '\t'; });
  if (printable && !data.contains('\0')) return QVariantMap{{"kind", "text"}, {"text", text}, {"note", "Text"}};
  QString hex;
  auto limit = std::min<qsizetype>(data.size(), 64 * 1024);
  for (qsizetype i = 0; i < limit; i += 16) {
    auto row = data.mid(i, 16);
    QString ascii;
    for (char c : row) ascii += (c >= 32 && c < 127) ? QChar(c) : QChar('.');
    hex += QString("%1: %2 %3\n").arg(i, 8, 16, QChar('0')).arg(QString(row.toHex(' ')), -48).arg(ascii);
  }
  return QVariantMap{{"kind", "hex"}, {"text", hex}, {"note", QString("Binary, %1 bytes (the game encrypts most of its files)").arg(data.size())}};
}

void Backend::openCareerFolder(const QString& id) { QDesktopServices::openUrl(QUrl::fromLocalFile(profileFolder(id))); }

// ---- sessions
QVariant Backend::sessionLog(const QString& id, const QString& kind) {
  if (id.contains('/') || id.contains("..")) return QVariantMap{{"lines", QStringList()}};
  auto folder = places_.logsFolder + "/sessions/" + id;
  if (kind == "network") return QVariantMap{{"rows", QVariantList()}, {"total", 0}};
  if (kind == "details") {
    QFile f(folder + "/session.json");
    return QVariantMap{{"text", f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString()}};
  }
  auto name = kind == "errors" ? "errors.log" : "console.log";
  QFile f(folder + "/" + name);
  QStringList lines;
  if (f.open(QIODevice::ReadOnly)) {
    constexpr qint64 kTail = 6 << 20;
    if (f.size() > kTail) f.seek(f.size() - kTail);
    lines = QString::fromUtf8(f.readAll()).split('\n');
    if (!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();
  }
  auto total = lines.size();
  if (lines.size() > 6000) lines = lines.mid(lines.size() - 6000);
  return QVariantMap{{"lines", lines}, {"total", total}};
}

QVariant Backend::sessionMetrics(const QString& id) {
  QFile f(places_.logsFolder + "/sessions/" + id + "/metrics.csv");
  QVariantList rows;
  if (!f.open(QIODevice::ReadOnly) || id.contains("..")) return rows;
  auto header = QString::fromUtf8(f.readLine()).trimmed().split(',');
  while (!f.atEnd()) {
    auto cells = QString::fromUtf8(f.readLine()).trimmed().split(',');
    QVariantMap row;
    for (int i = 0; i < header.size() && i < cells.size(); ++i) row[header[i]] = cells[i];
    rows.append(row);
  }
  return rows;
}

void Backend::deleteSession(const QString& id) {
  if (id.contains('/') || id.contains("..") || id.isEmpty()) return;
  QDir(places_.logsFolder + "/sessions/" + id).removeRecursively();
  refreshSessions();
}

void Backend::pruneSessions(int keep) {
  QDir dir(places_.logsFolder + "/sessions");
  auto names = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
  for (int i = 0; i + keep < names.size(); ++i) QDir(dir.filePath(names[i])).removeRecursively();
  refreshSessions();
}

void Backend::exportSession(const QString& id) {
  auto file = QFileDialog::getSaveFileName(nullptr, "Export session", QDir::homePath() + "/rr3-session-" + id + ".tar.gz",
                                           "Archives (*.tar.gz)");
  if (file.isEmpty()) return;
  auto code = QProcess::execute("tar", {"-czf", file, "-C", places_.logsFolder + "/sessions", id});
  emit notify(code == 0 ? "ok" : "error", code == 0 ? "Exported to " + file + "." : "The session could not be exported.");
}

void Backend::exportMetrics(const QString& id) {
  auto file = QFileDialog::getSaveFileName(nullptr, "Export metrics", QDir::homePath() + "/rr3-metrics-" + id + ".csv",
                                           "CSV (*.csv)");
  if (file.isEmpty()) return;
  QFile::remove(file);
  bool ok = QFile::copy(places_.logsFolder + "/sessions/" + id + "/metrics.csv", file);
  emit notify(ok ? "ok" : "error", ok ? "Exported to " + file + "." : "No metrics in this session.");
}

void Backend::openFolder(const QString& what, const QString& id) {
  QString path = what == "logs" || what == "sessions" ? places_.logsFolder + "/sessions"
                 : what == "session"                  ? places_.logsFolder + "/sessions/" + id
                 : what == "data"                     ? readJsonFile(places_.settingsFile).value("game_folder").toString()
                 : what == "config"                   ? QFileInfo(places_.settingsFile).absolutePath()
                                                      : places_.dataFolder;
  QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

// ---- events: the game's rounds and series, the schedule of an offline career (a server's career takes its
// server's schedule)
QVariant Backend::eventsList() {
  auto now = static_cast<double>(QDateTime::currentSecsSinceEpoch());
  QVariantMap empty{{"seasons", QVariantList()}, {"now", now * 1000}, {"special", QVariantList()},
                    {"timetrial", QVariantList()}, {"changed", 0}};
  auto folder = readJsonFile(places_.settingsFile).value("game_folder").toString();
  if (folder.isEmpty()) return empty;
  gamefiles::FolderGame game(folder.toStdString());
  auto library = game.apkEntry("lib/arm64-v8a/libRealRacing3.so");
  if (!library) return empty;
  std::string why;
  auto cipher = gamefiles::GameCipher::fromLibrary(*library, why);
  if (!cipher) return empty;
  auto read = [&](const QString& rel) {
    QFile f(folder + "/files/.depot/" + rel);
    gamefiles::Bytes bytes;
    if (f.open(QIODevice::ReadOnly)) {
      auto all = f.readAll();
      bytes.assign(all.begin(), all.end());
    }
    return cipher->apply(bytes);
  };
  auto planned = readJsonFile(profileFolder(readJsonFile(places_.settingsFile).value("profile").toString()) + "/events.json");
  auto roundChanges = planned.value("rounds").toObject();
  auto seriesChanges = planned.value("lts").toObject();
  auto status = [now](double start, double days) {
    if (start == 0) return QString("unknown");
    if (now < start) return QString("upcoming");
    return now < start + days * 86400 ? QString("active") : QString("ended");
  };
  // championships, newest first, each with its rounds
  QList<QPair<QString, QVariantMap>> seasons;
  for (const auto& r : gamefiles::championshipRounds(read("data/championships.bin.nct"))) {
    auto id = QString::fromStdString(r.id);
    auto change = roundChanges.value(id).toObject();
    double start = change.isEmpty() ? static_cast<double>(r.start) : change.value("start").toDouble();
    double days = change.isEmpty() ? r.days : change.value("days").toDouble();
    auto seasonId = QString::fromStdString(r.season);
    if (seasons.isEmpty() || seasons.last().first != seasonId) {
      seasons.append({seasonId, QVariantMap{{"id", seasonId}, {"year", QString::fromStdString(r.year)}, {"rounds", QVariantList()},
                                            {"active", false}}});
    }
    auto& season = seasons.last().second;
    auto st = status(start, days);
    auto rounds = season["rounds"].toList();
    QString name = id;
    name.replace('_', ' ');
    rounds.append(QVariantMap{{"id", id}, {"number", r.number}, {"name", name}, {"start", start * 1000},
                              {"end", (start + days * 86400) * 1000}, {"days", days}, {"status", st},
                              {"changed", !change.isEmpty()}, {"originalStart", static_cast<double>(r.start) * 1000},
                              {"originalDays", r.days}});
    season["rounds"] = rounds;
    if (st == "active") season["active"] = true;
  }
  QVariantList seasonList;
  for (auto it = seasons.rbegin(); it != seasons.rend(); ++it) seasonList.append(it->second);
  // limited time series: special events and time trials, newest first
  QVariantList special;
  QVariantList timetrial;
  auto series = gamefiles::limitedSeries(read("data/events.dat.nct"));
  for (auto it = series.rbegin(); it != series.rend(); ++it) {
    const auto& r = *it;
    auto key = QString::number(r.stream);
    auto change = seriesChanges.value(key).toObject();
    double originalDays = (static_cast<double>(r.end) - r.start) / 86400.0;
    double start = change.isEmpty() ? r.start : change.value("start").toDouble();
    double days = change.isEmpty() ? originalDays : change.value("days").toDouble();
    QString kind = r.kind == 0 ? "Special event" : r.kind == 1 ? "Community event" : r.kind == 2 ? "Weekly time trial" : "Series";
    QVariantMap item{{"id", key}, {"title", kind + " " + key}, {"kind", kind}, {"round", ""},
                     {"start", start * 1000}, {"end", (start + days * 86400) * 1000}, {"days", std::round(days * 10) / 10},
                     {"status", status(start, days)}, {"changed", !change.isEmpty()},
                     {"originalStart", static_cast<double>(r.start) * 1000}, {"originalDays", std::round(originalDays * 10) / 10},
                     {"weekly", r.kind == 2}};
    (r.kind == 2 ? timetrial : special).append(item);
  }
  return QVariantMap{{"seasons", seasonList}, {"now", now * 1000}, {"changed", roundChanges.size() + seriesChanges.size()},
                     {"special", special}, {"timetrial", timetrial}};
}

bool Backend::scheduleRound(const QString& round, double startMs, double days) {
  auto file = profileFolder(readJsonFile(places_.settingsFile).value("profile").toString()) + "/events.json";
  auto planned = readJsonFile(file);
  auto rounds = planned.value("rounds").toObject();
  rounds[round] = QJsonObject{{"start", startMs / 1000.0}, {"days", days}};
  planned["rounds"] = rounds;
  writeJsonFile(file, planned);
  emit notify("ok", round + " runs from " + QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(startMs)).toString("d MMM yyyy") +
                        " for " + QString::number(days) + " days.");
  return true;
}

bool Backend::scheduleSeries(const QString& stream, double startMs, double days) {
  auto file = profileFolder(readJsonFile(places_.settingsFile).value("profile").toString()) + "/events.json";
  auto planned = readJsonFile(file);
  auto lts = planned.value("lts").toObject();
  lts[stream] = QJsonObject{{"start", startMs / 1000.0}, {"days", days}};
  planned["lts"] = lts;
  writeJsonFile(file, planned);
  emit notify("ok", "Series " + stream + " scheduled.");
  return true;
}

void Backend::resetRound(const QString& round) {
  auto file = profileFolder(readJsonFile(places_.settingsFile).value("profile").toString()) + "/events.json";
  auto planned = readJsonFile(file);
  auto rounds = planned.value("rounds").toObject();
  auto lts = planned.value("lts").toObject();
  if (round.isEmpty()) {
    rounds = {};
    lts = {};
  }
  rounds.remove(round);
  lts.remove(round);
  planned["rounds"] = rounds;
  planned["lts"] = lts;
  writeJsonFile(file, planned);
  emit notify("ok", "Back to the game's own dates.");
}

// ---- the server's settings live in RR3-server (its admin dashboard)
bool Backend::saveServer(const QVariant&) {
  emit notify("info", "The server's settings are changed on its admin dashboard.");
  return false;
}
QVariant Backend::serverPreview(const QVariant&) { return QVariantMap(); }
QVariant Backend::giftsInfo() { return QVariantMap{{"players", QVariantList()}}; }
bool Backend::giveGift(const QString&, int, int, int, const QString&) {
  emit notify("info", "Gifts are sent from the server's admin dashboard.");
  return false;
}

// ---- help
QVariant Backend::docTopics() {
  QVariantList out;
  for (const auto& t : readTopics(places_.docsPrefix)) out.append(QVariantMap{{"id", t.id}, {"title", t.title}, {"group", groupOf(t.id)}});
  return out;
}

QVariant Backend::docTopic(const QString& id, const QVariant& colorsValue, const QString& term) {
  auto all = readTopics(places_.docsPrefix);
  if (all.isEmpty()) return QVariantMap();
  auto colors = colorsValue.toMap();
  QMap<QString, QString> titles;
  QStringList ids;
  for (const auto& t : all) {
    titles[t.title.toLower()] = t.id;
    ids.append(t.id);
  }
  auto k = std::max<qsizetype>(0, ids.indexOf(id));
  const auto& t = all[k];
  QVariantList blocks;
  QVariantList outline;
  int hits = 0;
  auto lower = term.toLower();
  auto parsed = parse(t.lines);
  for (int i = 0; i < parsed.size(); ++i) {
    auto b = parsed[i].toMap();
    auto type = b["type"].toString();
    bool hit = false;
    if (type == "p" || type == "h2" || type == "h3" || type == "callout") {
      b["html"] = inlineHtml(b["text"].toString(), colors, term, titles, t.id);
      hit = !term.isEmpty() && plain(b["text"].toString()).toLower().contains(lower);
    } else if (type == "ul" || type == "ol") {
      QStringList html;
      for (const auto& item : b["items"].toStringList()) {
        html.append(inlineHtml(item, colors, term, titles, t.id));
        hit = hit || (!term.isEmpty() && plain(item).toLower().contains(lower));
      }
      b["html_items"] = html;
    } else if (type == "table") {
      QVariantList rows;
      for (const auto& r : b["rows"].toList()) {
        QStringList cells;
        for (const auto& cell : r.toStringList()) {
          cells.append(inlineHtml(cell, colors, term, titles, t.id));
          hit = hit || (!term.isEmpty() && plain(cell).toLower().contains(lower));
        }
        rows.append(cells);
      }
      b["html_rows"] = rows;
    } else if (type == "code") {
      hit = !term.isEmpty() && b["text"].toString().toLower().contains(lower);
    }
    b["hit"] = hit;
    hits += hit ? 1 : 0;
    if (type == "h2") outline.append(QVariantMap{{"text", plain(b["text"].toString())}, {"index", i}});
    blocks.append(b);
  }
  auto neighbour = [&](qsizetype j) -> QVariant {
    if (j < 0 || j >= all.size()) return {};
    return QVariantMap{{"id", all[j].id}, {"title", all[j].title}};
  };
  return QVariantMap{{"id", t.id},         {"title", t.title}, {"group", groupOf(t.id)}, {"blocks", blocks},
                     {"outline", outline}, {"hits", hits},     {"prev", neighbour(k - 1)}, {"next", neighbour(k + 1)}};
}

QVariant Backend::docSearch(const QString& query) {
  auto q = query.trimmed().toLower();
  QVariantList results;
  if (q.size() < 2) return results;
  for (const auto& t : readTopics(places_.docsPrefix)) {
    QString section;
    bool titleHit = t.title.toLower().contains(q);
    if (titleHit) {
      results.append(QVariantMap{{"id", t.id}, {"title", t.title}, {"group", groupOf(t.id)}, {"section", ""},
                                 {"snippet", ""}, {"index", 0}, {"score", 100}});
    }
    auto parsed = parse(t.lines);
    for (int i = 0; i < parsed.size(); ++i) {
      auto b = parsed[i].toMap();
      auto type = b["type"].toString();
      if (type == "h2" || type == "h3") section = plain(b["text"].toString());
      QStringList texts;
      if (b.contains("text")) texts.append(b["text"].toString());
      texts += b["items"].toStringList();
      for (const auto& r : b["rows"].toList()) texts += r.toStringList();
      for (const auto& raw : texts) {
        auto p = plain(raw).replace('\n', ' ');
        auto at = p.toLower().indexOf(q);
        if (at < 0) continue;
        auto start = std::max<qsizetype>(0, at - 60);
        auto snippet = (start > 0 ? QString("…") : QString()) + p.mid(start, at - start + q.size() + 90) +
                       (at + q.size() + 90 < p.size() ? "…" : "");
        int score = (type == "h2" || type == "h3" ? 60 : 20) + (titleHit ? 10 : 0);
        results.append(QVariantMap{{"id", t.id}, {"title", t.title}, {"group", groupOf(t.id)},
                                   {"section", type == "h2" || type == "h3" ? plain(b["text"].toString()) : section},
                                   {"snippet", snippet}, {"index", i}, {"score", score}});
        break;
      }
    }
  }
  std::stable_sort(results.begin(), results.end(),
                   [](const QVariant& a, const QVariant& b) { return a.toMap()["score"].toInt() > b.toMap()["score"].toInt(); });
  QVariantList out;
  QSet<QString> seen;
  for (const auto& r : results) {
    auto m = r.toMap();
    auto key = m["id"].toString() + "|" + m["section"].toString() + "|" + m["snippet"].toString().left(40);
    if (seen.contains(key)) continue;
    seen.insert(key);
    out.append(m);
    if (out.size() >= 40) break;
  }
  return out;
}

void Backend::highlight(QObject* textEdit, const QString& mode, const QVariant& colors, const QString& term) {
  auto* document = textEdit == nullptr ? nullptr : textEdit->property("textDocument").value<QQuickTextDocument*>();
  if (document == nullptr || document->textDocument() == nullptr) return;
  for (auto* old : document->textDocument()->findChildren<QObject*>(QString(), Qt::FindDirectChildrenOnly)) {
    if (dynamic_cast<Highlighter*>(old) != nullptr) delete old;
  }
  new Highlighter(document->textDocument(), mode, colors.toMap(), term);
}

void Backend::copyText(const QString& text) { QGuiApplication::clipboard()->setText(text); }

}  // namespace rr3::launcher
