#ifndef DIRECTORYTREEVIEWMODEL_H
#define DIRECTORYTREEVIEWMODEL_H

#include "directorymodel/proxy.h"
#include "config/local.h"
#include "config/global.h"
#include "directorycontextmenu.h"
#include "directorysortmenu.h"
#include "track.h"

#include <QObject>
#include <QTreeView>
#include <QPoint>
#include <QString>
#include <QDir>
#include <QEvent>
#include <QLineEdit>
#include <QTabBar>
#include <QToolButton>
#include <QTimer>
#include <QUrl>

namespace DirectoryUi {
  class Controller : public QObject {
    Q_OBJECT

  public:
    explicit Controller(QTreeView *view, QLineEdit *search, QTabBar *_tabs, QToolButton *libsort, Config::Local &local_cfg, Config::Global &global_cfg, QObject *parent = nullptr);
    // Returns true when a playlist creation was actually requested.
    bool createPlaylistFromSelection();
    // Builds one tab per music folder plus the Radio tab, and loads the selected one. Called again after the folders changed in Settings.
    void refreshTabs();
    void setMultiplePlaylists(bool on);
    // A playing stream reports its real bitrate: store it for the matching station when it differs.
    void learnStationBitrate(const QUrl &url, quint16 bitrate);

  signals:
    void openSettings();
    void createNewPlaylist(const QList<QDir> &filepaths, const QString &libraryDir);
    void appendToCurrentPlaylist(const QList<QDir> &filepaths);
    void replaceCurrentPlaylist(const QList<QDir> &filepaths);
    void playFolders(const QList<QDir> &filepaths);
    void entriesRemoved(const QStringList &paths);
    // Radio bypasses the QDir payload: QDir mangles a stream URL (it drops the trailing slash) and Playlist::Loader only scans the filesystem.
    void createNewPlaylistFromTracks(const QVector<Track> &tracks, const QString &name);
    void playTracksNow(const QVector<Track> &tracks, const QString &name);
    void appendTracksToCurrentPlaylist(const QVector<Track> &tracks);

  private slots:
    void on_search(const QString& term);
    void on_doubleclick(const QModelIndex &index);
    void on_createNewPlaylist(const QList<QDir> &filepaths);

  private:
    QTreeView *view;
    DirectoryModel::Proxy *model;
    QLineEdit *search;
    Config::Local &local_conf;
    Config::Global &global_conf;
    bool restore_scroll_once;
    QStringList expanded_paths;
    QTimer *scroll_timer = nullptr;
    DirectoryContextMenu *context_menu;
    bool multiple_playlists = true;
    DirectoryUi::SortMenu *sort_menu;
    QTabBar *tabs;
    QToolButton *libsort;

    void selectLibrary(const QString &path);
    // The music folders, or just ~/Music when none is set.
    QStringList folders() const;
    void reloadLibrary();
    void addStation();
    bool radioMode() const;
    void playStation(const QModelIndex &index);

  protected:
    bool eventFilter(QObject *obj, QEvent *event) override;
  };
}

#endif // DIRECTORYTREEVIEWMODEL_H
