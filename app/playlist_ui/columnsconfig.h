#ifndef COLUMNSCONFIG_H
#define COLUMNSCONFIG_H

#include "track.h"
#include "config/value.h"

#include <QString>
#include <QVector>
#include <QDebug>

namespace PlaylistUi {
  class ColumnsConfig {
  public:
    static ColumnsConfig deserialize(const Config::Value &v);

    explicit ColumnsConfig();

    int count() const;
    QString field(int col) const;
    Qt::Alignment align(int col) const;
    static QString alignName(Qt::Alignment a);
    static Qt::Alignment alignFromName(const QString &name);

    QString value(int col, const Track& track) const;

    void setFields(const QVector<QString> &arr);
    void setAligns(const QVector<Qt::Alignment> &arr);

    Config::Value serialize() const;

    void vaidate();

  private:
    QVector<QString> fields;
    QVector<Qt::Alignment> aligns;
  };
}

#endif // COLUMNSCONFIG_H
