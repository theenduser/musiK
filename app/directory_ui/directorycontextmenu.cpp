#include "directorycontextmenu.h"
#include "icons.h"
#include "move_to_trash.h"
#include "radio/catalog.h"
#include "radiostationdialog.h"
#include "radiolibrary.h"

#include <QMenu>
#include <QAction>
#include <QDesktopServices>
#include <QClipboard>
#include <QApplication>
#include <QUrl>
#include <QFileInfo>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace {
  QStringList outermostPaths(QStringList paths) {
    paths.removeDuplicates();
    QStringList result;
    for (const auto &path : std::as_const(paths)) {
      const bool nested = std::any_of(paths.cbegin(), paths.cend(), [&path](const QString &other) {
        return path.startsWith(other + '/');
      });
      if (!nested) {
        result << path;
      }
    }
    return result;
  }

  QStringList fileNames(const QStringList &paths) {
    QStringList result;
    for (const auto &path : paths) {
      result << QFileInfo(path).fileName();
    }
    return result;
  }

  QKeySequence renameKeys() {
    return QKeySequence(Qt::Key_F2);
  }

  QKeySequence deleteKeys() {
    return QKeySequence(Qt::Key_Delete);
  }

  QKeySequence permanentDeleteKeys() {
    return QKeySequence(Qt::SHIFT | Qt::Key_Delete);
  }

  QKeySequence pressedKeys(const QKeyEvent *event) {
    auto modifiers = event->modifiers();
    modifiers.setFlag(Qt::KeypadModifier, false);
    return QKeySequence(event->key() | static_cast<int>(modifiers));
  }
}

namespace DirectoryUi {
  DirectoryContextMenu::DirectoryContextMenu(DirectoryModel::Proxy *m, QTreeView *v, QLineEdit *s, Config::Global &global_cfg, QObject *parent) : QObject(parent), model(m), view(v), search(s), global_conf(global_cfg) {
    Q_ASSERT(model);
    Q_ASSERT(view);
    Q_ASSERT(search);
  }

  void DirectoryContextMenu::showRadioMenu(const QPoint &pos, const QModelIndex &index) {
    QModelIndexList selected = view->selectionModel()->selectedRows();
    if (!selected.contains(index)) {
      selected = QModelIndexList{index};
    }
    const auto tracks = model->tracksAt(selected);
    const auto homepage = index.data(DirectoryModel::RadioRole::Homepage).toString();

    QMenu menu;
    QAction clear_filter(tr("Clear filter"));
    clear_filter.setIcon(Icons::get(Icons::Icon::Cancel));
    QAction play(tr("Play"));
    play.setIcon(Icons::get(Icons::Icon::Play));
    QAction open_homepage(tr("Open station homepage"));
    open_homepage.setIcon(Icons::get(Icons::Icon::Info));
    QAction remove_stations(tr("Remove from list"));
    remove_stations.setIcon(Icons::get(Icons::Icon::Trash));
    QAction add_station(tr("Add station..."));
    add_station.setIcon(Icons::get(Icons::Icon::Edit));
    QAction edit_station(tr("Edit station..."));
    edit_station.setIcon(Icons::get(Icons::Icon::Edit));

    connect(&play, &QAction::triggered, this, [&]() {
      emit playTracksNow(tracks, model->displayName(index));
    });
    connect(&open_homepage, &QAction::triggered, this, [&]() {
      QDesktopServices::openUrl(QUrl(homepage));
    });
    connect(&remove_stations, &QAction::triggered, this, [&]() { removeStations(selected); });
    connect(&add_station, &QAction::triggered, this, [&]() { addStation(); });
    connect(&edit_station, &QAction::triggered, this, [&]() { editStation(index); });

    if (!search->text().isEmpty()) {
      connect(&clear_filter, &QAction::triggered, this, [&]() { search->clear(); });
      menu.addAction(&clear_filter);
      menu.addSeparator();
    }

    play.setEnabled(!tracks.isEmpty());
    menu.addAction(&play);
    if (!homepage.isEmpty()) {
      menu.addAction(&open_homepage);
    }
    menu.addSeparator();
    remove_stations.setEnabled(std::any_of(selected.begin(), selected.end(), [](const QModelIndex &i) {
      return i.data(DirectoryModel::RadioRole::IsStation).toBool();
    }));
    menu.addAction(&add_station);
    edit_station.setEnabled(index.data(DirectoryModel::RadioRole::IsStation).toBool());
    menu.addAction(&edit_station);
    menu.addAction(&remove_stations);
    menu.exec(view->viewport()->mapToGlobal(pos));
  }

  QVector<::Radio::Station> DirectoryContextMenu::savedStations() const {
    auto stations = global_conf.radioStations();
    if (stations.isEmpty()) { // the list on screen is the built-in one: keep the rest of it
      stations = ::Radio::Catalog::builtin();
    }
    return stations;
  }

  void DirectoryContextMenu::saveStations(const QVector<::Radio::Station> &stations) {
    global_conf.saveRadioStations(stations);
    global_conf.sync();
    model->loadAsync(radioLibraryPath());
  }

  void DirectoryContextMenu::addStation() {
    RadioStationDialog dlg(::Radio::Station{}, view);
    if (dlg.exec() != QDialog::Accepted) {
      return;
    }
    auto stations = savedStations();
    auto station = dlg.station();
    const auto taken = [&](const QString &id) {
      return std::any_of(stations.begin(), stations.end(), [&](const ::Radio::Station &s) { return s.id == id; });
    };
    while (taken(station.id)) {
      station.id = QStringLiteral("user-") + QUuid::createUuid().toString(QUuid::Id128);
    }
    stations << station;
    saveStations(stations);
  }

  void DirectoryContextMenu::editStation(const QModelIndex &index) {
    if (!index.data(DirectoryModel::RadioRole::IsStation).toBool()) {
      return;
    }
    const QString id = index.data(DirectoryModel::RadioRole::Path).toString().mid(radioLibraryPath().size());
    auto stations = savedStations();
    for (auto &s : stations) {
      if (s.id == id) {
        RadioStationDialog dlg(s, view);
        if (dlg.exec() != QDialog::Accepted) {
          return;
        }
        s = dlg.station();
        saveStations(stations);
        return;
      }
    }
  }

  void DirectoryContextMenu::removeStations(const QModelIndexList &indexes) {
    QStringList ids;
    for (const auto &i : indexes) {
      if (i.data(DirectoryModel::RadioRole::IsStation).toBool()) {
        ids << i.data(DirectoryModel::RadioRole::Path).toString().mid(radioLibraryPath().size());
      }
    }
    if (ids.isEmpty()) {
      return;
    }
    auto stations = global_conf.radioStations();
    if (stations.isEmpty()) { // the list on screen is the built-in one: keep the rest of it
      stations = ::Radio::Catalog::builtin();
    }
    stations.erase(std::remove_if(stations.begin(), stations.end(), [&](const ::Radio::Station &s) { return ids.contains(s.id); }), stations.end());
    global_conf.saveRadioStations(stations);
    global_conf.sync();
    model->loadAsync(radioLibraryPath());
  }

  void DirectoryContextMenu::show(const QPoint &pos) {
    auto index = view->indexAt(pos);
    if (!index.isValid()) {
      if (model->isRadioActive()) {
        QMenu menu;
        QAction add_station(Icons::get(Icons::Icon::Edit), tr("Add station..."));
        connect(&add_station, &QAction::triggered, this, [&]() { addStation(); });
        menu.addAction(&add_station);
        menu.exec(view->viewport()->mapToGlobal(pos));
      }
      return;
    }
    if (model->isRadioActive()) {
      showRadioMenu(pos, index);
      return;
    }
    const QStringList selected_paths = selectedPaths();
    QList<QDir> selected_dirs;
    for (const auto &path : selected_paths) {
      selected_dirs << QDir(path);
    }

    auto filepath = QDir(model->filePath(index));

    QMenu menu;
    QAction clear_filter(tr("Clear filter"));
    clear_filter.setIcon(Icons::get(Icons::Icon::Cancel));
    QAction create_playlist(tr("Create new playlist"));
    create_playlist.setIcon(Icons::get(Icons::Icon::NewPlaylist));

    QAction append_to_playlist(tr("Append to playlist"));
    append_to_playlist.setIcon(Icons::get(Icons::Icon::AddToPlaylist));
    QAction replace_playlist(multiple_playlists ? tr("Replace current playlist") : tr("Play"));
    replace_playlist.setIcon(Icons::get(multiple_playlists ? Icons::Icon::MoveToPlaylist : Icons::Icon::Play));
    QAction open_in_filemanager(tr("Open in file manager"));
    open_in_filemanager.setIcon(Icons::get(Icons::Icon::FolderReveal));
    QAction rename(tr("Rename…"));
    rename.setIcon(Icons::get(Icons::Icon::Edit));
    rename.setShortcut(renameKeys());
    QAction remove(deletesPermanently() ? tr("Delete permanently…") : tr("Move to trash"));
    remove.setIcon(Icons::get(Icons::Icon::Trash));
    remove.setShortcut(deleteKeys());

    connect(&create_playlist, &QAction::triggered, this, [&]() {
      emit createNewPlaylist(selected_dirs);
    });
    connect(&append_to_playlist, &QAction::triggered, this, [&]() {
      emit appendToCurrentPlaylist(selected_dirs);
    });
    connect(&replace_playlist, &QAction::triggered, this, [&]() {
      if (multiple_playlists) {
        emit replaceCurrentPlaylist(selected_dirs);
      } else { // with a single playlist the choice is simply to play
        emit playFolders(selected_dirs);
      }
    });
    connect(&open_in_filemanager, &QAction::triggered, [&]() {
      QDesktopServices::openUrl(QUrl::fromLocalFile(filepath.absolutePath()));
    });
    connect(&rename, &QAction::triggered, this, [&]() {
      renameEntry(selected_paths.first());
    });
    connect(&remove, &QAction::triggered, this, [&]() {
      deleteEntries(selected_paths, deletesPermanently());
    });
    if (!search->text().isEmpty()) {
      connect(&clear_filter, &QAction::triggered, this, [&]() {
        search->clear();
      });
      menu.addAction(&clear_filter);
      menu.addSeparator();
    }

    menu.addAction(&replace_playlist);
    if (multiple_playlists) {
      menu.addAction(&create_playlist);
    }
    menu.addAction(&append_to_playlist);
    if (model->fileOperationsAvailable() && !selected_paths.isEmpty()) {
      menu.addSeparator();
      if (selected_paths.size() == 1) {
        menu.addAction(&rename);
      }
      menu.addAction(&remove);
    }
    menu.addSeparator();
    menu.addAction(&open_in_filemanager);
    menu.exec(view->viewport()->mapToGlobal(pos));
  }

  bool DirectoryContextMenu::handleKeyPress(const QKeyEvent *event) {
    if (!model->fileOperationsAvailable()) {
      return false;
    }
    const QKeySequence keys = pressedKeys(event);
    if (keys == renameKeys()) {
      const QStringList paths = selectedPaths();
      if (paths.size() == 1) {
        renameEntry(paths.first());
      }
      return true;
    }
    if (keys == deleteKeys() || keys == permanentDeleteKeys()) {
      deleteEntries(selectedPaths(), keys == permanentDeleteKeys() || deletesPermanently());
      return true;
    }
    return false;
  }

  QStringList DirectoryContextMenu::selectedPaths() const {
    QStringList paths;
    for (const auto &i : view->selectionModel()->selectedRows()) {
      paths << model->filePath(i);
    }
    return paths;
  }

  bool DirectoryContextMenu::deletesPermanently() const {
    return !trashSupported() || global_conf.libraryDeletePermanently();
  }

  bool DirectoryContextMenu::confirmPermanentDelete(const QStringList &paths) const {
    const QStringList names = fileNames(paths);
    const QString question = names.size() == 1
      ? tr("Delete “%1” permanently?").arg(names.first())
      : tr("Delete %n items permanently?", nullptr, names.size());
    QMessageBox box(QMessageBox::Warning, tr("Delete permanently"), question, QMessageBox::NoButton, view);
    box.setInformativeText(tr("This cannot be undone."));
    if (names.size() > 1) {
      box.setDetailedText(names.join('\n'));
    }
    auto *confirm = box.addButton(tr("Delete"), QMessageBox::DestructiveRole);
    box.setDefaultButton(box.addButton(QMessageBox::Cancel));
    box.exec();
    return box.clickedButton() == confirm;
  }

  void DirectoryContextMenu::renameEntry(const QString &path) {
    const QFileInfo info(path);
    const QString old_name = info.fileName();
    bool ok = false;
    const QString name = QInputDialog::getText(view, tr("Rename"), tr("New name:"), QLineEdit::Normal, old_name, &ok).trimmed();
    if (!ok || name.isEmpty() || name == old_name) {
      return;
    }
    if (name.contains('/') || name.contains('\\')) {
      QMessageBox::warning(view, tr("Rename"), tr("A name cannot contain / or \\."));
      return;
    }
    const bool case_only = name.compare(old_name, Qt::CaseInsensitive) == 0;
    if (!case_only && QFileInfo::exists(info.dir().filePath(name))) {
      QMessageBox::warning(view, tr("Rename"), tr("“%1” already exists.").arg(name));
      return;
    }
    if (!model->renameFile(path, name)) {
      QMessageBox::warning(view, tr("Rename"), tr("Could not rename “%1”.").arg(old_name));
    }
  }

  void DirectoryContextMenu::deleteEntries(const QStringList &paths, bool permanent) {
    const QStringList targets = outermostPaths(paths);
    if (targets.isEmpty()) {
      return;
    }
    if (permanent && !confirmPermanentDelete(targets)) {
      return;
    }
    QStringList failed;
    QStringList removed;
    for (const auto &path : targets) {
      const bool ok = permanent ? model->removeFile(path) : moveToTrash(path);
      (ok ? removed : failed) << path;
    }
    if (!removed.isEmpty()) {
      emit entriesRemoved(removed);
    }
    if (failed.isEmpty()) {
      return;
    }
    const QString title = permanent ? tr("Delete permanently") : tr("Move to trash");
    const QString text = permanent ? tr("Could not delete:") : tr("Could not move to trash:");
    QMessageBox::warning(view, title, text + "\n\n" + fileNames(failed).join('\n'));
  }
}
