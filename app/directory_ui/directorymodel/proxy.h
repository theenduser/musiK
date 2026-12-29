#ifndef DIRECTORYDATAMODELPROXY_H
#define DIRECTORYDATAMODELPROXY_H

#include "localfs.h"
#include "radio.h"
#include "config/global.h"
#include "track.h"

#include <QObject>
#include <QString>
#include <QAbstractItemModel>
#include <QMimeData>
#include <QModelIndexList>
#include <QSortFilterProxyModel>
#include <QVector>

namespace DirectoryUi {
  namespace DirectoryModel {
    class Proxy: public QSortFilterProxyModel {
      Q_OBJECT

    public:
      explicit Proxy(Config::Global &global_cfg, QObject *parent = nullptr);

      void loadAsync(const QString &path);

      QModelIndex rootIndex() const;
      QString filePath(const QModelIndex &index) const;
      QModelIndex indexOf(const QString &path) const;
      void filter(const QString &filter);

      QVector<Track> tracksAt(const QModelIndexList &indexes) const;
      QString displayName(const QModelIndex &index) const;
      bool isStation(const QModelIndex &index) const;

      bool fileOperationsAvailable() const;
      bool renameFile(const QString &path, const QString &name);
      bool removeFile(const QString &path);

      Qt::ItemFlags flags(const QModelIndex &index) const override;
      QMimeData *mimeData(const QModelIndexList &indexes) const override;
      Qt::DropActions supportedDragActions() const override;

      // Radio is a view state of the library tree: the tree shows the radio stations instead of the local files.
      void setRadioActive(bool active);
      bool isRadioActive() const { return radio_active; }

    signals:
      void directoryLoaded(const QString &path);

    public slots:
      void sortBy(const QString &direction);

    protected:
      bool filterAcceptsRow(int source_row, const QModelIndex &source_parent) const override;

    private:
      Localfs *localfs;
      Radio *radio;
      Config::Global &global_conf;
      QString filter_term;
      QString library_root;
      bool radio_active = false;
    };
  }
}

#endif // DIRECTORYDATAMODELPROXY_H
