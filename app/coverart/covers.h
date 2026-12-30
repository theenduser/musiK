#ifndef PLAYLIST_COVERS_H
#define PLAYLIST_COVERS_H

#include "coverart/embedded.h"
#include "coverart/foldercover.h"
#include "coverart/online/cache.h"

#include <QObject>
#include <QString>
#include <QHash>

namespace CoverArt {
  class Covers {
  public:
    static Covers &instance();

    // Built-in sources first, then any previously downloaded cover. Misses are deliberately not cached: that is
    // what lets a later download, or a cover file dropped into the directory, be picked up by the next call.
    QString get(const QString& filepath, const QString &artist, const QString &album);

    // The cover image lying in the directory itself (not embedded, not downloaded), empty if there is none.
    static QString folderImage(const QString &dir);

  private:
    Covers() = default;

    QString keyByFilepath(const QString& filepath) const;

    QHash <QString, QString> cache;
    CoverArt::Embedded embedded_covers;
  };
}

#endif // PLAYLIST_COVERS_H
