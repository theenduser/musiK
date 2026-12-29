#ifndef PLAYLISTSCONTEXTMENU_H
#define PLAYLISTSCONTEXTMENU_H

#include "playlistsmodel.h"
#include "playlistsproxyfiltermodel.h"
#include "playlist/playlist.h"

#include <QObject>
#include <QPoint>
#include <QTabBar>
#include <memory>
#include <QAction>
#include <QStringList>

namespace PlaylistsUi {
  class PlaylistsContextMenu : public QObject {
    Q_OBJECT
  public:
    explicit PlaylistsContextMenu(ProxyFilterModel *model, QTabBar *tabs, QObject *parent = nullptr);

  public slots:
    void show(const QPoint &pos);

    void on_rename(const QModelIndex &index);

  signals:
    void removed(const QModelIndex &index);
    void playRequested(const QModelIndex &index);
    void playlistChanged(const std::shared_ptr<Playlist::Playlist> pl);
    void loadPlaylistFiles(const QModelIndex &index, const QStringList &filepaths);
    void renamed();

  private:
    ProxyFilterModel *model;
    QTabBar *tabs;

  private slots:
    void on_savem3u(const QModelIndex &index);
    void on_reload(const QModelIndex &index);
  };
}

#endif // PLAYLISTSCONTEXTMENU_H
