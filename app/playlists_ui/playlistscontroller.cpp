#include "playlistscontroller.h"
#include "playlist/playlist.h"
#include "playlistsmodel.h"
#include "playlist/loader.h"
#include "dropdirs.h"
#include "tracksmimedata.h"
#include "icons.h"

#include <QSet>
#include <QDebug>
#include <QLineEdit>
#include <QFuture>
#include <QMenu>
#include <QAction>
#include <QInputDialog>
#include <QAbstractItemModel>
#include <QtConcurrent>
#include <QMouseEvent>
#include <QDropEvent>
#include <QMimeData>

namespace PlaylistsUi {
  QString Controller::dirsLabel(const QList<QDir> &dirs) const {
    if (dirs.size() == 1) {
      return dirs.first().dirName();
    }
    return tr("%n item(s)", "", dirs.size());
  }

  Controller::Controller(QTabBar *t, Config::Local &conf, BackgroundTasks *_tasks, QObject *parent) :
    QObject(parent),
    tabs(t),
    tasks(_tasks) {

    proxy = new ProxyFilterModel(conf, this);
    load_task = tasks->begin(tr("Loading playlists"));
    connect(proxy, &ProxyFilterModel::asyncLoadFinished, this, [this]() {
      tasks->end(load_task);
      load_task = 0;
    });
    connect(proxy, &ProxyFilterModel::asyncLoadFinished, this, &Controller::load);
    connect(proxy, &ProxyFilterModel::createPlaylistAsyncFinished, this, &Controller::on_playlistLoadFinished);
    connect(proxy, &ProxyFilterModel::asyncTracksLoadFinished, this, &Controller::selected);

    tabs->setDocumentMode(true);
    tabs->setExpanding(false);
    tabs->setUsesScrollButtons(true);
    tabs->setElideMode(Qt::ElideRight);
    tabs->setMovable(true);
    tabs->setTabsClosable(true);
    connect(tabs, &QTabBar::tabCloseRequested, this, [=](int idx) { on_removeItem(proxy->index(idx, 0)); });
    tabs->setAcceptDrops(true);
    tabs->setContextMenuPolicy(Qt::CustomContextMenu);
    tabs->installEventFilter(this);

    connect(tabs, &QTabBar::currentChanged, this, [=](int idx) {
      if (idx >= 0) {
        on_itemActivated(proxy->index(idx, 0));
      }
    });
    connect(tabs, &QTabBar::tabMoved, this, [=](int from, int to) {
      moving = true;
      proxy->activeModel()->move(from, to);
      moving = false;
      proxy->activeModel()->saveCurrentPlaylistIndex(proxy->index(tabs->currentIndex(), 0));
    });

    // the tabs always mirror the list of playlists
    connect(proxy, &QAbstractItemModel::rowsInserted, this, &Controller::refreshTabs);
    connect(proxy, &QAbstractItemModel::rowsRemoved, this, &Controller::refreshTabs);
    connect(proxy, &QAbstractItemModel::rowsMoved, this, &Controller::refreshTabs);
    connect(proxy, &QAbstractItemModel::layoutChanged, this, &Controller::refreshTabs);
    connect(proxy, &QAbstractItemModel::dataChanged, this, &Controller::refreshTabs);
    connect(proxy, &QAbstractItemModel::modelReset, this, &Controller::refreshTabs);

    context_menu = new PlaylistsContextMenu(proxy, tabs, this);
    connect(context_menu, &PlaylistsContextMenu::removed, this, &Controller::on_removeItem);
    connect(tabs, &QTabBar::customContextMenuRequested, context_menu, &PlaylistsContextMenu::show);

    connect(context_menu, &PlaylistsContextMenu::playRequested, this, &Controller::on_itemDoubleClicked);
    connect(context_menu, &PlaylistsContextMenu::playlistChanged, this, &Controller::selected);
    connect(context_menu, &PlaylistsContextMenu::loadPlaylistFiles, this, &Controller::on_importPlayistFiles);
    connect(context_menu, &PlaylistsContextMenu::renamed, this, &Controller::refreshTabs);

  }

  void Controller::setMultiple(bool on) {
    multiple = on;
    tabs->setTabsClosable(on);
    tabs->setMovable(on);
    tabs->setContextMenuPolicy(on ? Qt::CustomContextMenu : Qt::NoContextMenu);
    refreshTabs();
  }

  void Controller::refreshTabs() {
    if (moving) {
      return;
    }
    const QSignalBlocker block(tabs);
    while (tabs->count() > 0) {
      tabs->removeTab(0);
    }
    const auto model = proxy->activeModel();
    if (!multiple) { // a single, static tab that only serves as a header
      const auto current_pl = model->itemAt(model->currentPlaylistIndex());
      bool named = current_pl != nullptr && !current_pl->name().isEmpty();
      if (named) { // several albums in one playlist: no single name fits
        QSet<QString> albums;
        for (const auto &t : current_pl->tracks()) {
          if (!t.album().isEmpty()) {
            albums.insert(t.album());
          }
        }
        named = albums.size() <= 1;
      }
      const int tab = tabs->addTab(named ? current_pl->name() : tr("Playlist"));
      if (named) {
        tabs->setTabToolTip(tab, current_pl->name());
        if (current_pl->tracks().size() == 1 && current_pl->tracks().first().isStream()) {
          tabs->setTabIcon(tab, Icons::get(Icons::Icon::Radio));
        }
      }
      return;
    }
    for (const auto &pl : model->itemList()) {
      const int tab = tabs->addTab(pl->name());
      tabs->setTabToolTip(tab, pl->name());
      if (pl->tracks().size() == 1 && pl->tracks().first().isStream()) {
        tabs->setTabIcon(tab, Icons::get(Icons::Icon::Radio)); // a station
      } else if (pl->uid() == model->highlightedUid()) {
        tabs->setTabIcon(tab, Icons::get(Icons::Icon::Play)); // the playlist that is playing
      }
    }
    const int current = model->currentPlaylistIndex().row();
    if (current >= 0 && current < tabs->count()) {
      tabs->setCurrentIndex(current);
    }
  }

  void Controller::load() {
    refreshTabs();
    if (proxy->activeModel()->listSize() > 0) {
      auto idx = proxy->activeModel()->currentPlaylistIndex();
      if (idx.isValid()) {
        auto item = proxy->activeModel()->itemAt(idx);
        if (item) {
          proxy->activeModel()->asyncTracksLoad(item);
        }
      }
    }
  }

  std::shared_ptr<Playlist::Playlist> Controller::playlistByTrackUid(quint64 track_uid) const {
    return proxy->activeModel()->itemByTrack(track_uid);
  }

  std::shared_ptr<Playlist::Playlist> Controller::currentPlaylist() const {
    return proxy->activeModel()->itemAt(proxy->activeModel()->currentPlaylistIndex());
  }

  QList<std::shared_ptr<Playlist::Playlist>> Controller::allPlaylists() const {
    return proxy->activeModel()->itemList();
  }

  int Controller::playlistsCount() const {
    return proxy->activeModel()->listSize();
  }

  bool Controller::eventFilter(QObject *obj, QEvent *event) {
    if (obj == tabs) {
      if (!multiple) {
        return QObject::eventFilter(obj, event);
      }
      if (handleDnd(event)) {
        return true;
      }
      if (event->type() == QEvent::MouseButtonDblClick || event->type() == QEvent::MouseButtonRelease) {
        auto *me = static_cast<QMouseEvent *>(event);
        const int tab = tabs->tabAt(me->pos());
        if (tab >= 0 && event->type() == QEvent::MouseButtonDblClick && me->button() == Qt::LeftButton) {
          on_itemDoubleClicked(proxy->index(tab, 0)); // double click: play
        } else if (tab >= 0 && event->type() == QEvent::MouseButtonRelease && me->button() == Qt::MiddleButton) {
          on_removeItem(proxy->index(tab, 0)); // middle click: remove
        }
      }
    }
    return QObject::eventFilter(obj, event);
  }

  bool Controller::handleDnd(QEvent *event) {
    const auto type = event->type();
    if (type != QEvent::DragEnter && type != QEvent::DragMove && type != QEvent::Drop) {
      return false;
    }
    auto *drop_event = static_cast<QDropEvent *>(event);
    const bool tracks = TracksMimeData::from(drop_event->mimeData()) != nullptr;
    if (!tracks && !drop_event->mimeData()->hasUrls()) {
      return false;
    }
    if (type == QEvent::Drop) {
      onDrop(drop_event);
    }
    if (tracks) {
      drop_event->setDropAction(Qt::CopyAction);
      drop_event->accept();
    } else {
      drop_event->acceptProposedAction();
    }
    return true;
  }

  void Controller::onDrop(QDropEvent *event) {
    const auto *tracks_mime = TracksMimeData::from(event->mimeData());
    const auto dirs = tracks_mime != nullptr ? QList<QDir>() : DropUtil::droppedDirs(event->mimeData());
    if (tracks_mime == nullptr && dirs.isEmpty()) {
      return;
    }

    const int tab = tabs->tabAt(DropUtil::dropPosition(event));
    const QPersistentModelIndex index = tab >= 0 ? QPersistentModelIndex(proxy->index(tab, 0)) : QPersistentModelIndex();
    std::shared_ptr<Playlist::Playlist> playlist;
    if (index.isValid()) {
      playlist = proxy->itemAt(index);
      if (!playlist) {
        return;
      }
      if (tracks_mime != nullptr && tracks_mime->sourcePlaylistUid() == playlist->uid()) { // appending tracks to their own playlist is a no-op
        playlist = nullptr;
      }
    }

    if (playlist) {
      QMenu menu(tabs);
      auto *create_action = menu.addAction(Icons::get(Icons::Icon::NewPlaylist), tr("Create new playlist"));
      auto *append_action = menu.addAction(Icons::get(Icons::Icon::AddToPlaylist), tr("Append to \"%1\"").arg(playlist->name()));
      auto *move_action = tracks_mime != nullptr && tracks_mime->sourcePlaylistUid() != 0
        ? menu.addAction(Icons::get(Icons::Icon::MoveToPlaylist), tr("Move to \"%1\"").arg(playlist->name()))
        : nullptr;
      auto *chosen = menu.exec(tabs->mapToGlobal(DropUtil::dropPosition(event)));
      if (chosen == nullptr) {
        return;
      }

      if (chosen == append_action || chosen == move_action) {
        if (tracks_mime != nullptr) {
          proxy->activeModel()->appendTracksToPlaylist(playlist, tracks_mime->tracks());
          on_playlistChanged(playlist);
          if (chosen == move_action) {
            emit removeTracksRequested(tracks_mime->sourcePlaylistUid(), tracks_mime->tracks());
          }
        } else {
          QStringList paths;
          for (const auto &dir : std::as_const(dirs)) {
            paths << dir.absolutePath();
          }
          if (index.isValid()) {
            importFilesInto(index, paths);
          }
        }
        if (index.isValid()) { // focus the tab that received the drop
          on_itemActivated(index);
        }
        emit tracksAppended(playlist);
        return;
      }
      if (chosen != create_action) {
        return;
      }
    }

    if (tracks_mime != nullptr) {
      bool ok = false;
      const QString name = QInputDialog::getText(tabs, tr("Create new playlist"), "", QLineEdit::Normal, tracks_mime->suggestedName(), &ok, Qt::Widget);
      if (!ok || name.isEmpty()) {
        return;
      }
      on_createPlaylistFromTracks(tracks_mime->tracks(), name);
      return;
    }

    on_createPlaylist(dirs, DropUtil::libraryRoot(event->mimeData(), dirs));
  }

  void Controller::on_removeItem(const QModelIndex &index) {
    if (!index.isValid()) {
      return;
    }
    const int row = index.row();
    const int current = tabs->currentIndex();

    proxy->activeModel()->remove(proxy->mapToSource(index));
    emit removed();

    const int remaining = proxy->rowCount();
    if (remaining == 0) {
      emit emptied();
      return;
    }
    if (row == current) {
      on_itemActivated(proxy->index(qMin(row, remaining - 1), 0));
      return;
    }
    proxy->activeModel()->saveCurrentPlaylistIndex(proxy->index(row < current ? current - 1 : current, 0));
    refreshTabs();
  }

  void Controller::on_itemDoubleClicked(const QModelIndex &index) {
    if (proxy->activeModel()->listSize() <= 0) {
      return;
    }
    auto item = proxy->itemAt(index);
    emit doubleclicked(item);
  }

  void Controller::on_importPlayistFiles(const QModelIndex &index, const QStringList &filespaths) {
    auto playlist = importFilesInto(index, filespaths);
    if (playlist) {
      emit selected(playlist);
    }
  }

  std::shared_ptr<Playlist::Playlist> Controller::importFilesInto(const QModelIndex &index, const QStringList &filespaths) {
    if (proxy->activeModel()->listSize() <= 0 || !index.isValid()) {
      return nullptr;
    }
    auto playlist = proxy->itemAt(index);

    QVector<Track> tracks;
    QStringList keys;
    for (const auto &it : std::as_const(filespaths)) {
      Playlist::Loader ldr(it);
      for (const auto &track : ldr.tracks()) {
        const auto key = track.url().toString() + QChar('@') + QString::number(track.begin());
        if (!keys.contains(key)) {
          tracks.append(track);
          keys << key;
        }
      }
    }
    proxy->activeModel()->appendTracksToPlaylist(playlist, tracks);
    on_playlistChanged(playlist);
    return playlist;
  }

  void Controller::on_start(const Track &t) {
    proxy->activeModel()->higlight(proxy->activeModel()->itemByTrack(t.uid()));
  }

  void Controller::on_stop() {
    proxy->activeModel()->higlight(nullptr);
  }

  void Controller::on_createPlaylist(const QList<QDir> &filepaths, const QString &libraryDir) {
    const QFuture<void> work = proxy->activeModel()->createPlaylistAsync(filepaths, libraryDir);
    tasks->track(work, tr("Creating playlist: %1").arg(dirsLabel(filepaths)));
  }

  void Controller::on_createPlaylistFromTracks(const QVector<Track> &tracks, const QString &name) {
    // Synchronous: no scan to wait on, so no task.
    proxy->activeModel()->createPlaylistFromTracks(tracks, name);
  }

  void Controller::on_jumpTo(const std::shared_ptr<Playlist::Playlist> playlist) {
    if (playlist == nullptr) {
      return;
    }

    on_itemActivated(proxy->mapFromSource(proxy->activeModel()->itemIndex(playlist)));
  }

  void Controller::renameCurrent(const QList<QDir> &dirs) {
    const auto pl = currentPlaylist();
    if (pl == nullptr || dirs.isEmpty()) {
      return;
    }
    QStringList names;
    for (const auto &dir : dirs) {
      names << proxy->activeModel()->playlistNameBy(dir);
    }
    pl->rename(names.join(", "));
    refreshTabs();
    proxy->activeModel()->persist();
  }

  void Controller::on_playlistChanged(const std::shared_ptr<Playlist::Playlist> pl) {
    Q_UNUSED(pl)
    proxy->activeModel()->persist();
  }

  void Controller::on_itemActivated(const QModelIndex &index) {
    if (proxy->activeModel()->listSize() <= 0) {
      return;
    }
    auto source_index = proxy->mapToSource(index);
    auto item = proxy->activeModel()->itemAt(source_index);
    proxy->activeModel()->saveCurrentPlaylistIndex(source_index);
    {
      const QSignalBlocker block(tabs);
      tabs->setCurrentIndex(index.row());
    }
    proxy->activeModel()->asyncTracksLoad(item);
  }

  // A station's playlist holds just that station. Only one is kept (`except`), so local playlists are never pushed out.
  // When the current playlist is one of the removed, the last remaining playlist takes its place and is loaded:
  // true then, and selected() follows.
  bool Controller::removeStationPlaylists(const std::shared_ptr<Playlist::Playlist> &except) {
    const auto model = proxy->activeModel();
    const auto current = model->itemAt(model->currentPlaylistIndex());
    bool current_removed = false;
    bool any_removed = false;
    for (const auto &pl : model->itemList()) {
      const bool station = pl->tracks().size() == 1 && pl->tracks().first().isStream();
      if (!station || model->listSize() == 1 || (except != nullptr && pl->uid() == except->uid())) {
        continue;
      }
      current_removed = current_removed || (current != nullptr && pl->uid() == current->uid());
      model->remove(model->itemIndex(pl));
      any_removed = true;
    }
    if (!any_removed) {
      return false;
    }
    emit removed();
    if (current_removed) {
      on_itemActivated(proxy->index(proxy->rowCount() - 1, 0));
      refreshTabs();
      return true;
    }
    if (current != nullptr) {
      model->saveCurrentPlaylistIndex(model->itemIndex(current));
    }
    refreshTabs();
    return false;
  }

  void Controller::on_playlistLoadFinished(std::shared_ptr<Playlist::Playlist> pl) {
    const auto index = proxy->append(pl);
    proxy->activeModel()->saveCurrentPlaylistIndex(index);
    refreshTabs();
    emit loaded(pl);
    emit selected(pl);
  }
}
