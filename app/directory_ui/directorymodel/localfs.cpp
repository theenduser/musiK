#include "localfs.h"
#include "coverart/covers.h"

#include <QDebug>
#include <QImageReader>
#include <QPixmap>

namespace DirectoryUi {
  namespace DirectoryModel {
    Localfs::Localfs(QObject *parent) : QFileSystemModel(parent) {
      setReadOnly(true);
      setNameFilterDisables(false);
      setFilter(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    }

    void Localfs::loadAsync(const QString &path) {
      if (QDir::cleanPath(rootPath()) != QDir::cleanPath(path)) {
        setRootPath(path);
      } else {
        emit directoryLoaded(path); // emit anyway to let view refresh
      }
    }

    QModelIndex Localfs::rootIndex() const {
      return index(rootPath());
    }

    bool Localfs::rename(const QModelIndex &index, const QString &name) {
      setReadOnly(false);
      const bool ok = setData(index, name, Qt::EditRole);
      setReadOnly(true);
      return ok;
    }

    int Localfs::columnCount(const QModelIndex &parent) const {
      Q_UNUSED(parent);
      return 1;
    }

    QVariant Localfs::data(const QModelIndex &index, int role) const {
      if (role == Qt::DecorationRole && isDir(index)) {
        const QString dir = filePath(index);
        auto it = cover_icons.constFind(dir);
        if (it == cover_icons.constEnd()) {
          it = cover_icons.insert(dir, coverIcon(dir));
        }
        if (!it->isNull()) {
          return *it;
        }
      }
      return QFileSystemModel::data(index, role);
    }

    QIcon Localfs::coverIcon(const QString &dir) {
      const QString file = CoverArt::Covers::folderImage(dir);
      if (file.isEmpty()) {
        return QIcon();
      }
      QImageReader reader(file);
      reader.setAutoTransform(true);
      const QSize size = reader.size();
      if (size.isValid()) {
        reader.setScaledSize(size.scaled(64, 64, Qt::KeepAspectRatio)); // decode small: much faster than scaling afterwards
      }
      const QImage image = reader.read();
      return image.isNull() ? QIcon() : QIcon(QPixmap::fromImage(image));
    }
  }
}



