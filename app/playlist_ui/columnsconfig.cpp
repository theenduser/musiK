#include "columnsconfig.h"

namespace PlaylistUi {
  ColumnsConfig::ColumnsConfig() {
    fields.append("track_number");
    fields.append("artist");
    fields.append("album");
    fields.append("title");
    fields.append("length");

    aligns.append(Qt::AlignVCenter);
    aligns.append(Qt::AlignVCenter | Qt::AlignHCenter);
    aligns.append(Qt::AlignVCenter | Qt::AlignHCenter);
    aligns.append(Qt::AlignVCenter | Qt::AlignHCenter);
    aligns.append(Qt::AlignVCenter | Qt::AlignRight);

    vaidate();
  }

  ColumnsConfig ColumnsConfig::deserialize(const Config::Value &v) {
    if (v.get<QList<Config::Value>>().isEmpty()) {
      return ColumnsConfig(); // nothing saved: the default columns
    }
    QVector<QString> fields;
    QVector<Qt::Alignment> aligns;

    for (const auto &i : v.get<QList<Config::Value>>()) {
      auto map = i.get<QMap<QString, Config::Value>>();

      fields << map["field"].get<QString>();
      aligns << alignFromName(map["align"].get<QString>());
    }

    ColumnsConfig result;
    result.setFields(fields);
    result.setAligns(aligns);
    result.vaidate();
    return result;
  }

  Config::Value ColumnsConfig::serialize() const {
    QList<Config::Value> r;
    for (int i = 0; i < fields.size(); i++) {
      QMap<QString, Config::Value> v;
      v["align"] = alignName(aligns.at(i));
      v["field"] = fields.at(i);
      r << v;
    }
    return r;
  }

  void ColumnsConfig::vaidate() {
    if (fields.size() == aligns.size()) {
      return;
    }
    throw "invalid columns config";
  }

  int ColumnsConfig::count() const {
    return fields.size();
  }

  QString ColumnsConfig::field(int col) const {
    return fields.at(col - 1);
  }

  Qt::Alignment ColumnsConfig::align(int col) const {
    return aligns.at(col - 1);
  }

  QString ColumnsConfig::alignName(Qt::Alignment a) {
    if ((a & Qt::AlignRight) == Qt::AlignRight) {
      return "right";
    }
    if ((a & Qt::AlignHCenter) == Qt::AlignHCenter) {
      return "center";
    }
    return "left";
  }

  Qt::Alignment ColumnsConfig::alignFromName(const QString &name) {
    if (name == "right") {
      return Qt::AlignVCenter | Qt::AlignRight;
    }
    if (name == "center") {
      return Qt::AlignVCenter | Qt::AlignHCenter;
    }
    return Qt::AlignVCenter;
  }

  QString ColumnsConfig::value(int col, const Track &track) const {
    auto fld = field(col);
    if (fld == "artist") {
      return track.artist();
    } else if (fld == "album_artist") {
      return track.album_artist();
    } else if (fld == "album") {
      return track.album();
    } else if (fld == "title") {
      return track.title();
    } else if (fld == "year" && track.year() > 0) {
      return QString::number(track.year());
    } else if (fld == "length" && track.duration() > 0) {
      return track.formattedDuration();
    } else if (fld == "path") {
      return track.path();
    } else if (fld == "url") {
      return track.url().toDisplayString();
    } else if (fld == "bitrate") {
      return QString::number(track.bitrate());
    } else if (fld == "channels") {
      return QString::number(track.channels());
    } else if (fld == "sample_rate") {
      return QString::number(track.sample_rate());
    } else if (fld == "track_number") {
      return QString::number(track.track_number());
    } else if (fld == "disc_number") {
      return track.disc_number();
    } else if (fld == "format") {
      return track.format();
    } else if (fld == "filename") {
      return track.filename();
    }
    return QString();
  }

  void ColumnsConfig::setFields(const QVector<QString> &arr) {
    fields.clear();
    for (const auto &i : std::as_const(arr)) {
      fields.append(i);
    }
  }

  void ColumnsConfig::setAligns(const QVector<Qt::Alignment> &arr) {
    aligns.clear();
    for (const auto &i : std::as_const(arr)) {
      aligns.append(i);
    }
  }
}
