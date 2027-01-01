#ifndef PLAYBACKLOGMODEL_H
#define PLAYBACKLOGMODEL_H

#include <QAbstractTableModel>
#include <QDateTime>
#include <QList>
#include <QDebug>

namespace PlaybackLogUi {
  class Item {
  public:
    explicit Item(quint64 track_uid, const QString &text) {
      this->track_uid = track_uid;
      this->text = text;
      this->time = QDateTime::currentDateTimeUtc();
    }
    QString text;
    quint64 track_uid;
    QDateTime time;
    QString station; // the radio station that played it
  };
}

namespace PlaybackLogUi {
  class Model : public QAbstractTableModel {
    Q_OBJECT
  public:
    explicit Model(int max_size, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    Item last() const;
    Item itemAt(const QModelIndex& index) const;

  signals:
    void changed();

  public slots:
    void append(const Item& item);

  private:
    static QString logPath();
    void load();
    void rewrite() const;

    int max_size;
    QList<Item> items;
    int lines_on_disk = 0;
  };
}

#endif // PLAYBACKLOGMODEL_H
