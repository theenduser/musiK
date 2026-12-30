#include "playbackloguimodel.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QStringList>
#include <QTextStream>

namespace PlaybackLogUi {
  Model::Model(Config::Local &local_c, int max_sz, QObject *parent) : QAbstractTableModel(parent), local_config(local_c), max_size(max_sz) {
    total_play_time = local_config.totalPlaybackTime();
    this_session_play_time = 0;
    load();
  }

  // The log is kept in a plain file, oldest line first: "yyyy-MM-dd HH:mm<TAB>text".
  QString Model::logPath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + "/playback_log.tsv";
  }

  void Model::load() {
    QFile file(logPath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
      return;
    }
    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);
    QList<Item> loaded;
    while (!in.atEnd()) {
      const QString line = in.readLine();
      const int tab = line.indexOf('\t');
      if (tab <= 0) {
        continue;
      }
      Item item(0, line.mid(tab + 1));
      const QString stamp = line.left(tab);
      item.time = QDateTime::fromString(stamp, "yyyy-MM-dd HH:mm").toUTC();
      if (!item.time.isValid()) { // an older file holds milliseconds
        item.time = QDateTime::fromMSecsSinceEpoch(stamp.toLongLong()).toUTC();
      }
      loaded.prepend(item); // newest first, like the list
      lines_on_disk++;
    }
    while (loaded.size() > max_size) {
      loaded.removeLast();
    }
    items = loaded;
  }

  void Model::rewrite() const {
    QFile file(logPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
      return;
    }
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    for (int i = items.size() - 1; i >= 0; i--) {
      out << items.at(i).time.toLocalTime().toString("yyyy-MM-dd HH:mm") << '\t' << QString(items.at(i).text).replace('\t', ' ').replace('\n', ' ') << '\n';
    }
  }

  int Model::rowCount(const QModelIndex &parent) const{
    if (parent.isValid()) {
      return 0;
    }
    return items.size();
  }

  int Model::columnCount(const QModelIndex &parent) const {
    if (parent.isValid()) {
      return 0;
    }
    return 2;
  }

  QVariant Model::data(const QModelIndex &index, int role) const {
    QVariant none;

    if (!index.isValid()) {
      return none;
    }

    auto item = items.at(index.row());

    if (role == Qt::DisplayRole) {
      switch (index.column()) {
        case 0:
          return item.time.toLocalTime().toString("HH:mm:ss");
        case 1:
          return item.text;
        default:
          break;
      }
    }
    return none;
  }

  Item Model::last() const {
    return items.first();
  }

  Item Model::itemAt(const QModelIndex &index) const {
    return items.at(index.row());
  }

  void Model::append(const Item &item) {
    if (items.size() >= max_size) {
      const int last = items.size() - 1;
      beginRemoveRows(QModelIndex(), last, last);
      items.pop_back();
      endRemoveRows();
    }
    beginInsertRows(QModelIndex(), 0, 0);
    items.push_front(item);
    endInsertRows();

    if (++lines_on_disk > 2 * max_size) {
      rewrite(); // trims the file to what the list holds
      lines_on_disk = items.size();
    } else {
      QFile file(logPath());
      if (file.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream out(&file);
        out.setEncoding(QStringConverter::Utf8);
        out << item.time.toLocalTime().toString("yyyy-MM-dd HH:mm") << '\t' << QString(item.text).replace('\t', ' ').replace('\n', ' ') << '\n';
      }
    }

    emit changed();
  }

  void Model::incrementPlayTime(int by) {
    total_play_time += by;
    this_session_play_time += by;
    emit totalPlayTimeChanged(total_play_time);
    emit thisSessionPlayTimeChanged(this_session_play_time);
    local_config.saveTotalPlaybackTime(total_play_time);
  }
}
