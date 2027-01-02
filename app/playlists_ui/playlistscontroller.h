#ifndef PLAYLISTSVIEWMODEL_H
#define PLAYLISTSVIEWMODEL_H

#include "playlist/playlist.h"
#include "config/local.h"
#include "track.h"
#include "backgroundtasks.h"
#include "playlistsproxyfiltermodel.h"
#include "playlistscontextmenu.h"

#include <QObject>
#include <QTabBar>
#include <QString>
#include <QPoint>
#include <QDir>
#include <QDropEvent>
#include <QModelIndex>
#include <memory>

namespace PlaylistsUi {
  class Controller : public QObject {
    Q_OBJECT

  public:
    explicit Controller(QTabBar *tabs, Config::Local &conf, BackgroundTasks *_tasks, QObject *parent = nullptr);
    std::shared_ptr<Playlist::Playlist> playlistByTrackUid(quint64 track_uid) const;
    std::shared_ptr<Playlist::Playlist> playlistByName(const QString &name) const;
    std::shared_ptr<Playlist::Playlist> currentPlaylist() const;
    QList<std::shared_ptr<Playlist::Playlist>> allPlaylists() const;
    int playlistsCount() const;
    void setMultiple(bool on);
    bool removeStationPlaylists(const std::shared_ptr<Playlist::Playlist> &except);
    void renameCurrent(const QList<QDir> &dirs); // a replaced playlist is named after what it holds now

  public slots:
    void on_createPlaylist(const QList<QDir> &filepaths, const QString &libraryDir);
    void on_createPlaylistFromTracks(const QVector<Track> &tracks, const QString &name);
    void on_jumpTo(const std::shared_ptr<Playlist::Playlist> playlist);
    void on_playlistChanged(const std::shared_ptr<Playlist::Playlist> pl);
    void on_start(const Track &t);
    void on_stop();

  signals:
    void selected(const std::shared_ptr<Playlist::Playlist> item);
    void loaded(const std::shared_ptr<Playlist::Playlist> item);
    void emptied();
    void removed();
    void leaveStationRequested();
    void doubleclicked(const std::shared_ptr<Playlist::Playlist> item);
    void asyncLoadFinished();
    void removeTracksRequested(quint64 playlist_uid, const QVector<Track> &tracks);
    void tracksAppended(const std::shared_ptr<Playlist::Playlist> pl);

  private slots:
    void on_itemActivated(const QModelIndex &index);
    void on_playlistLoadFinished(std::shared_ptr<Playlist::Playlist> pl);
    void load();
    void refreshTabs();
    void on_removeItem(const QModelIndex &index);
    void on_itemDoubleClicked(const QModelIndex &index);
    void on_importPlayistFiles(const QModelIndex &index, const QStringList &filespaths);

  private:
    QTabBar *tabs;
    bool moving = false;
    bool multiple = true;
    BackgroundTasks *tasks;
    quint64 load_task = 0;
    ProxyFilterModel *proxy;
    PlaylistsContextMenu *context_menu;

    QString dirsLabel(const QList<QDir> &dirs) const;
    bool handleDnd(QEvent *event);
    void onDrop(QDropEvent *event);
    std::shared_ptr<Playlist::Playlist> importFilesInto(const QModelIndex &index, const QStringList &filespaths);

  protected:
    bool eventFilter(QObject *obj, QEvent *event) override;
  };
}

#endif // PLAYLISTSVIEWMODEL_H
