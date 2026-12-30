#include "playlistsproxyfiltermodel.h"

namespace PlaylistsUi {
  ProxyFilterModel::ProxyFilterModel(Config::Local &conf, QObject *parent) : QSortFilterProxyModel(parent) {
    localfs = new PlaylistsUi::Model(conf, this);
    connect(localfs, &Model::asyncLoadFinished, this, &ProxyFilterModel::asyncLoadFinished);
    connect(localfs, &Model::createPlaylistAsyncFinished, this, &ProxyFilterModel::createPlaylistAsyncFinished);
    connect(localfs, &Model::asyncTracksLoadFinished, this, &ProxyFilterModel::asyncTracksLoadFinished);
    setSourceModel(localfs);
    localfs->loadAsync();
  }

  std::shared_ptr<Playlist::Playlist> ProxyFilterModel::itemAt(const QModelIndex &index) const {
    return activeModel()->itemAt(mapToSource(index));
  }

  bool ProxyFilterModel::persist() {
    return activeModel()->persist();
  }

  QModelIndex ProxyFilterModel::append(std::shared_ptr<Playlist::Playlist> pl) {
    return mapFromSource(activeModel()->append(pl));
  }

  Model *ProxyFilterModel::activeModel() const {
    return localfs;
  }
}
