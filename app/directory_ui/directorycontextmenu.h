#ifndef DIRECTORYCONTEXTMENU_H
#define DIRECTORYCONTEXTMENU_H

#include "directorymodel/proxy.h"
#include "config/global.h"
#include "track.h"
#include "playlist/playlist.h"

#include <QObject>
#include <QPoint>
#include <QTreeView>
#include <QLineEdit>
#include <memory>
#include <QAction>
#include <QDir>
#include <QStringList>
#include <QKeyEvent>

namespace DirectoryUi {
  class DirectoryContextMenu : public QObject {
    Q_OBJECT
  public:
    explicit DirectoryContextMenu(DirectoryModel::Proxy *model, QTreeView *view, QLineEdit *seacrh, Config::Global &global_cfg, QObject *parent = nullptr);

    bool handleKeyPress(const QKeyEvent *event);

    void addStation();
    void setMultiplePlaylists(bool on) { multiple_playlists = on; }

  public slots:
    void show(const QPoint &pos);

  signals:
    void createNewPlaylist(const QList<QDir> &filepaths);
    void appendToCurrentPlaylist(const QList<QDir> &filepaths);
    void replaceCurrentPlaylist(const QList<QDir> &filepaths);
    void playFolders(const QList<QDir> &filepaths);
    void playTracksNow(const QVector<Track> &tracks, const QString &name);
    void entriesRemoved(const QStringList &paths);

  private:
    void showRadioMenu(const QPoint &pos, const QModelIndex &index);
    void removeStations(const QModelIndexList &indexes);
    void editStation(const QModelIndex &index);
    QVector<::Radio::Station> savedStations() const;
    void saveStations(const QVector<::Radio::Station> &stations);
    QStringList selectedPaths() const;
    bool deletesPermanently() const;
    bool confirmPermanentDelete(const QStringList &paths) const;
    void renameEntry(const QString &path);
    void deleteEntries(const QStringList &paths, bool permanent);

    DirectoryModel::Proxy *model;
    QTreeView *view;
    QLineEdit *search;
    Config::Global &global_conf;
    bool multiple_playlists = true; // with a single playlist there is nothing to create
  };
}

#endif // DIRECTORYCONTEXTMENU_H
