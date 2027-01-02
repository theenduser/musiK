#include "directorycontroller.h"
#include "directorysortmenu.h"
#include "icons.h"
#include "radiodelegate.h"
#include "radiolibrary.h"
#include "radio/catalog.h"

#include <QAction>
#include <QDebug>
#include <QMenu>
#include <QHeaderView>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QScrollBar>
#include <QDesktopServices>
#include <QApplication>
#include <QUrl>
#include <QTimer>
#include <QtGlobal>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QMessageBox>
#include <QStyledItemDelegate>

#include <algorithm>

namespace DirectoryUi {
  Controller::Controller(QTreeView *v, QLineEdit *s, QTabBar *_tabs, QToolButton *_libsort, Config::Local &local_cfg, Config::Global &global_cfg, QObject *parent) :
    QObject(parent),
    view(v),
    search(s),
    local_conf(local_cfg),
    global_conf(global_cfg),
    tabs(_tabs),
    libsort(_libsort)
    {
    Q_ASSERT(search);
    Q_ASSERT(view);

    view->setSelectionMode(QTreeView::ExtendedSelection);
    view->setDragDropMode(QTreeView::DragOnly);
    view->setDefaultDropAction(Qt::CopyAction);
    view->setIconSize(QSize(32, 32));

    restore_scroll_once = true;
    expanded_paths = local_conf.libraryExpandedPaths();
    scroll_timer = new QTimer(this);
    scroll_timer->setSingleShot(true);
    scroll_timer->setInterval(200);
    connect(scroll_timer, &QTimer::timeout, this, [=] {
      restore_scroll_once = false;
      view->verticalScrollBar()->setValue(local_conf.libraryViewScrollPosition());
    });

    model = new DirectoryModel::Proxy(global_conf, this);
    view->setItemDelegate(new RadioDelegate(this));

    connect(model, &DirectoryUi::DirectoryModel::Proxy::directoryLoaded, this, [=] {
      view->setModel(model);
      view->setRootIndex(model->rootIndex());
      view->setHeaderHidden(true);
      view->setContextMenuPolicy(Qt::CustomContextMenu);
    });

    // restore the expanded folders: whenever a folder has loaded, expand its saved subfolders (which makes them load in turn)
    connect(model, &DirectoryUi::DirectoryModel::Proxy::directoryLoaded, this, [=](const QString &dir) {
      const QString loaded = QDir::cleanPath(dir);
      if (model->isRadioActive()) {
        view->expandAll(); // radio folders always stay open
      }
      for (const QString &path : std::as_const(expanded_paths)) {
        if (QFileInfo(path).absolutePath() == loaded) {
          const auto index = model->indexOf(path);
          if (index.isValid()) {
            view->expand(index);
          }
        }
      }
      if (restore_scroll_once) {
        scroll_timer->start(); // restore the scroll position once the tree has stopped growing
      }
    });
    connect(view, &QTreeView::expanded, this, [=](const QModelIndex &index) {
      const QString path = model->filePath(index);
      if (!model->isRadioActive() && !expanded_paths.contains(path)) {
        expanded_paths << path;
        local_conf.saveLibraryExpandedPaths(expanded_paths);
      }
    });
    connect(view, &QTreeView::collapsed, this, [=](const QModelIndex &index) {
      if (!model->isRadioActive() && expanded_paths.removeAll(model->filePath(index)) > 0) {
        local_conf.saveLibraryExpandedPaths(expanded_paths);
      }
    });

    auto stored_paths = local_conf.libraryPaths();
    const int paths_before = stored_paths.size();
    stored_paths.erase(std::remove_if(stored_paths.begin(), stored_paths.end(),
                                      [](const QString &p) { return isRadioLibraryPath(p); }),
                       stored_paths.end());
    if (stored_paths.size() != paths_before) {
      local_conf.saveLibraryPaths(stored_paths);
      local_conf.sync();
    }

    refreshTabs();

    connect(tabs, &QTabBar::currentChanged, this, [=](int idx) {
      if (idx >= 0) {
        local_conf.saveCurrentLibraryPath(idx);
        reloadLibrary();
      }
    });

    tabs->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(tabs, &QTabBar::customContextMenuRequested, this, [=](const QPoint &pos) {
      const int tab = tabs->tabAt(pos);
      if (tab < 0) {
        return;
      }
      QMenu menu;
      if (tab >= folders().size()) {
        menu.addAction(Icons::get(Icons::Icon::Edit), tr("Add station..."), this, &Controller::addStation);
      } else {
        menu.addAction(Icons::get(Icons::Icon::Edit), tr("Music folders..."), this, &Controller::openSettings);
      }
      menu.exec(tabs->mapToGlobal(pos));
    });

    connect(search, &QLineEdit::textChanged, this, &DirectoryUi::Controller::on_search);

    search->setClearButtonEnabled(true);

    context_menu = new DirectoryContextMenu(model, view, search, global_conf, this);
    connect(context_menu, &DirectoryContextMenu::createNewPlaylist, this, &Controller::on_createNewPlaylist);
    connect(context_menu, &DirectoryContextMenu::appendToCurrentPlaylist, this, &Controller::appendToCurrentPlaylist);
    connect(context_menu, &DirectoryContextMenu::replaceCurrentPlaylist, this, &Controller::replaceCurrentPlaylist);
    connect(context_menu, &DirectoryContextMenu::playFolders, this, &Controller::playFolders);
    connect(context_menu, &DirectoryContextMenu::entriesRemoved, this, &Controller::entriesRemoved);
    connect(context_menu, &DirectoryContextMenu::playTracksNow, this, &Controller::playTracksNow);
    connect(view, &QTreeView::customContextMenuRequested, context_menu, &DirectoryContextMenu::show);

    view->viewport()->installEventFilter(this); // viewport for mouse events, doesn't work otherwise
    view->installEventFilter(this);

    connect(view->verticalScrollBar(), &QScrollBar::valueChanged, this, [=](int val) {
      if (!restore_scroll_once) { // wait until the saved position has been restored
        local_conf.saveLibraryViewScrollPosition(val);
      }
    });

    connect(view, &QTreeView::doubleClicked, this, &Controller::on_doubleclick);

    sort_menu = new DirectoryUi::SortMenu(libsort);
    connect(sort_menu, &DirectoryUi::SortMenu::triggered, model, &DirectoryUi::DirectoryModel::Proxy::sortBy);
  }

  void Controller::on_search(const QString &term) {
    if (term.isEmpty()) {
      QTimer::singleShot(20, this, [=]() {
        if (view->selectionModel() == nullptr) {
          return;
        }
        if (!view->selectionModel()->selectedRows().isEmpty()) {
          view->scrollTo(view->selectionModel()->selectedRows().first(), QAbstractItemView::PositionAtCenter);
        }
      });
    }
    model->filter(term);
    if (radioMode()) {
      view->expandAll();
    }
  }

  bool Controller::radioMode() const {
    return model->isRadioActive();
  }

  QStringList Controller::folders() const {
    QStringList result = local_conf.libraryPaths();
    return result.isEmpty() ? QStringList(QStandardPaths::writableLocation(QStandardPaths::MusicLocation)) : result;
  }

  void Controller::refreshTabs() {
    const QStringList paths = folders();
    const bool was_blocked = tabs->blockSignals(true);
    while (tabs->count() > 0) {
      tabs->removeTab(0);
    }
    for (const QString &path : paths) {
      const QString name = QDir(path).dirName(); // the folder's own name, also with a trailing slash
      const int tab = tabs->addTab(name.isEmpty() ? path : name);
      tabs->setTabToolTip(tab, path);
    }
    if (local_conf.radioEnabled()) {
      tabs->addTab(Icons::get(Icons::Icon::Radio), tr("Stations"));
    }
    tabs->setCurrentIndex(qBound(0, local_conf.currentLibraryPath(), tabs->count() - 1));
    tabs->blockSignals(was_blocked);
    reloadLibrary();
  }

  void Controller::reloadLibrary() {
    const QStringList paths = folders();
    const int idx = tabs->currentIndex();
    selectLibrary(idx >= 0 && idx < paths.size() ? paths[idx] : radioLibraryPath());
  }

  void Controller::selectLibrary(const QString &path) {
    const bool radio = isRadioLibraryPath(path);
    model->setRadioActive(radio);
    libsort->setEnabled(!radio);
    model->loadAsync(path);
  }

  void Controller::playStation(const QModelIndex &index) { // a station starts right away
    const auto tracks = model->tracksAt({index});
    if (!tracks.isEmpty()) {
      emit playTracksNow(tracks, model->displayName(index));
    }
  }

  void Controller::on_doubleclick(const QModelIndex &index) {
    if (!index.isValid()) {
      return;
    }
    if (radioMode()) {
      playStation(index);
      return;
    }
    auto filepath = model->filePath(index);
    QFileInfo fi(filepath);
    if (fi.exists() && fi.isFile()) {
      on_createNewPlaylist({ QDir(filepath) });
    }
  }

  bool Controller::eventFilter(QObject *obj, QEvent *event) {
    if (obj == view) {
      if (event->type() == QEvent::KeyPress && context_menu->handleKeyPress(static_cast<QKeyEvent *>(event))) {
        return true;
      }
      return QObject::eventFilter(obj, event);
    }
    if (event->type() == QEvent::MouseMove || event->type() == QEvent::MouseButtonPress) {
      QMouseEvent *me = dynamic_cast<QMouseEvent *>(event);
      if (me->button() == Qt::MiddleButton) {
        auto index = view->indexAt(me->pos());
        if (index.isValid()) {
          if (radioMode()) {
            playStation(index);
          } else {
            auto filepath = QDir(model->filePath(index));
            if (multiple_playlists) {
              emit replaceCurrentPlaylist({filepath});
            } else { // with a single playlist the choice is simply to play
              emit playFolders({filepath});
            }
          }
        }
      }
      if (me->button() == Qt::BackButton) {
        search->clear();
      }
    }

    return QObject::eventFilter(obj, event);
  }

  void Controller::setMultiplePlaylists(bool on) {
    multiple_playlists = on;
    context_menu->setMultiplePlaylists(on);
  }

  void Controller::learnStationBitrate(const QUrl &url, quint16 bitrate) {
    if (bitrate == 0) {
      return;
    }
    auto stations = global_conf.radioStations();
    if (stations.isEmpty()) { // the list on screen is the built-in one: keep the rest of it
      stations = ::Radio::Catalog::builtin();
    }
    bool changed = false;
    for (auto &s : stations) {
      if (QUrl(s.url) == url && s.bitrate != bitrate) {
        s.bitrate = bitrate;
        changed = true;
      }
    }
    if (!changed) {
      return;
    }
    global_conf.saveRadioStations(stations);
    global_conf.sync();
    if (radioMode()) {
      model->loadAsync(radioLibraryPath());
    }
  }

  void Controller::addStation() {
    context_menu->addStation();
  }

  bool Controller::createPlaylistFromSelection() {
    if (view->selectionModel() == nullptr) {
      return false;
    }
    const auto selected = view->selectionModel()->selectedRows();
    if (selected.isEmpty()) {
      return false;
    }

    if (radioMode()) {
      const auto tracks = model->tracksAt(selected);
      if (tracks.isEmpty()) {
        return false;
      }
      emit createNewPlaylistFromTracks(tracks, model->displayName(selected.first()));
      return true;
    }

    QList<QDir> dirs;
    for (const auto &i : selected) {
      dirs << QDir(model->filePath(i));
    }
    on_createNewPlaylist(dirs);
    return true;
  }

  void Controller::on_createNewPlaylist(const QList<QDir> &filepaths) {
    const QStringList paths = local_conf.libraryPaths();
    const int idx = tabs->currentIndex();
    emit createNewPlaylist(filepaths, idx >= 0 && idx < paths.size() ? paths[idx] : QString());
  }
}
