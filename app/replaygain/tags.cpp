#include "replaygain/tags.h"

#include <fileref.h>
#include <opusfile.h>
#include <tag.h>
#include <tpropertymap.h>
#include <tstringlist.h>

#include <QFile>

#include <string>

namespace ReplayGain {
  namespace {
    const char kTrackGain[] = "REPLAYGAIN_TRACK_GAIN";
    const char kTrackPeak[] = "REPLAYGAIN_TRACK_PEAK";
    const char kAlbumGain[] = "REPLAYGAIN_ALBUM_GAIN";
    const char kAlbumPeak[] = "REPLAYGAIN_ALBUM_PEAK";
    const char kR128TrackGain[] = "R128_TRACK_GAIN";
    const char kR128AlbumGain[] = "R128_ALBUM_GAIN";

    using NativeName = QByteArray;
    NativeName nativeName(const QString &path) { return QFile::encodeName(path); }
    const char *nativePtr(const NativeName &n) { return n.constData(); }

    QString toQString(const TagLib::String &s) {
      return QString::fromStdString(s.to8Bit(true));
    }

    QString lookup(const TagLib::PropertyMap &props, const char *key) {
      const TagLib::String wanted(key);
      const auto direct = props.find(wanted);
      if (direct != props.end() && !direct->second.isEmpty()) {
        return toQString(direct->second.front());
      }
      for (auto it = props.begin(); it != props.end(); ++it) {
        if (it->first.upper() == wanted && !it->second.isEmpty()) {
          return toQString(it->second.front());
        }
      }
      return QString();
    }

    bool parseGainDb(const QString &raw, double *out) {
      QString s = raw.trimmed();
      if (s.endsWith(QLatin1String("dB"), Qt::CaseInsensitive)) {
        s.chop(2);
        s = s.trimmed();
      }
      bool ok = false;
      const double v = s.toDouble(&ok);
      if (!ok || !std::isfinite(v)) {
        return false;
      }
      *out = v;
      return true;
    }

    bool parsePeak(const QString &raw, double *out) {
      bool ok = false;
      const double v = raw.trimmed().toDouble(&ok);
      if (!ok || !std::isfinite(v) || v <= 0.0) {
        return false;
      }
      *out = v;
      return true;
    }

    bool parseR128(const QString &raw, double *out) {
      bool ok = false;
      const int q = raw.trimmed().toInt(&ok);
      if (!ok) {
        return false;
      }
      *out = dbFromR128(q);
      return true;
    }
  }

  Gain fromProperties(const TagLib::PropertyMap &props, bool opus) {
    Gain g;

    if (opus) {
      g.has_track = parseR128(lookup(props, kR128TrackGain), &g.track_db);
      g.has_album = parseR128(lookup(props, kR128AlbumGain), &g.album_db);
    }
    if (!g.has_track) {
      g.has_track = parseGainDb(lookup(props, kTrackGain), &g.track_db);
    }
    if (!g.has_album) {
      g.has_album = parseGainDb(lookup(props, kAlbumGain), &g.album_db);
    }

    parsePeak(lookup(props, kTrackPeak), &g.track_peak);
    parsePeak(lookup(props, kAlbumPeak), &g.album_peak);

    return g;
  }

  Gain readTags(const QString &path) {
    const NativeName name = nativeName(path);
    TagLib::FileRef f(nativePtr(name), false);
    if (f.isNull() || !f.tag()) {
      return Gain();
    }
    const bool opus = dynamic_cast<TagLib::Ogg::Opus::File *>(f.file()) != nullptr;
    return fromProperties(f.tag()->properties(), opus);
  }
}
