#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "coverart/covers.h"
#include "coverart/coverartwidget.h"
#include "coverart/online/downloader.h"
#include "playlist_ui/trackinfodialog.h"
#include "icons.h"
#include "musikapplication.h"
#include "asynctasks.h"
#include "textelide.h"

#include <QDebug>
#include <QTabBar>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QStyle>
#include <QEvent>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QHash>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QTimer>
#include <QTime>
#include <QStyledItemDelegate>
#include <QToolBar>
#include <QAction>
#include <QFileInfo>
#include <QFontDatabase>
#include <QComboBox>
#include <QAbstractItemView>
#include <QScreen>
#include <QPainter>
#include <QPixmap>

#include "settings_ui/settingsdialog.h"
#ifdef ENABLE_GAPLESS
  #include "equalizer_ui/equalizerdialog.h"
  #include "playlist/loader.h"
  #include <QtConcurrent>
#endif

namespace {
  constexpr int kWindowTitleTrackLimit = 96;
  constexpr int kCoverWidth = 250;
  constexpr int kTransportSize = 36;

}

#if defined(ENABLE_UPDATE_CHECK)
  #include "update_check/updatechecker.h"
#endif

MainWindow::MainWindow(const QStringList &args, IPC::Instance *instance, Config::Local &local_c, Config::Global &global_c, QWidget *parent) :
  QMainWindow(parent),
  ui(new Ui::MainWindow),
  local_conf(local_c),
  global_conf(global_c),
  trayicon(nullptr)
  {
#if defined(MPRIS_ENABLE)
  mpris = nullptr;
#endif
  ui->setupUi(this);
  // flat, KDE-style buttons that only show a frame on hover/press (transport buttons keep their look)
  for (QToolButton *b : { ui->menuButton, ui->toolButtonLibrarySort }) {
    b->setAutoRaise(true);
  }
  const QIcon app_icon(QStringLiteral(":/app/resources/icons/musik.svg"));
  setWindowIcon(QIcon::fromTheme(QString::fromLatin1(ICON_NAME), app_icon));

  tasks = new BackgroundTasks(this);
  ui->toolButtonTasks->setTasks(tasks);

  auto *library_tabs = new QTabBar(this);
  library_tabs->setDocumentMode(true);
  library_tabs->setExpanding(false); // tabs as wide as their content: the radio icon sits right next to its label
  library_tabs->setElideMode(Qt::ElideRight);
  auto *library_row = new QHBoxLayout;
  library_row->setContentsMargins(0, 0, 0, 0);
  library_row->setSpacing(0);
  library_row->addWidget(library_tabs, 1);
  library_row->addWidget(ui->toolButtonLibrarySort);
  ui->verticalLayout->insertLayout(0, library_row);
  library = new DirectoryUi::Controller(ui->treeView, ui->treeViewSearch, library_tabs, ui->toolButtonLibrarySort, local_conf, global_conf, this);
  connect(library, &DirectoryUi::Controller::openSettings, this, &MainWindow::openSettings);
  playlist_tabs = new QTabBar(this);
  auto *playlist_row = new QHBoxLayout;
  playlist_row->setContentsMargins(0, 0, 0, 0);
  playlist_row->setSpacing(0);
  playlist_row->addWidget(playlist_tabs, 1);
  tab_transport = new QWidget(this); // the transport buttons sit here while the side bar is off
  tab_transport_layout = new QHBoxLayout(tab_transport);
  tab_transport_layout->setContentsMargins(8, 0, 0, 0);
  playlist_row->addWidget(tab_transport);
  ui->verticalLayout_3->insertLayout(0, playlist_row);
  playlists = new PlaylistsUi::Controller(playlist_tabs, local_conf, tasks, this);
  playlists->setMultiple(local_conf.playlistsEnabled());
  library->setMultiplePlaylists(local_conf.playlistsEnabled());
  playlist = new PlaylistUi::Controller(ui->tableView, ui->tableViewSearch, tasks, local_conf, global_conf, this);

  ui->toolButtonLibrarySort->setIcon(Icons::get(Icons::Icon::Sort));

  ui->stopButton->setIcon(Icons::get(Icons::Icon::Stop));
  ui->playButton->setIcon(Icons::get(Icons::Icon::Play));
  ui->pauseButton->setIcon(Icons::get(Icons::Icon::Play)); // while playing, Play looks pushed in and pauses when pressed again
  ui->pauseButton->setCheckable(true);
  ui->nextButton->setIcon(Icons::get(Icons::Icon::Next));
  ui->prevButton->setIcon(Icons::get(Icons::Icon::Reload)); // replays the current track
  ui->prevButton->setToolTip(tr("Replay"));
  for (QToolButton *b : { ui->stopButton, ui->playButton, ui->pauseButton, ui->nextButton, ui->prevButton }) {
    b->setIconSize(QSize(32, 32));
  }
  Playback::Controls pc;
  pc.next = ui->nextButton;
  pc.prev = ui->prevButton;
  pc.stop = ui->stopButton;
  pc.play = ui->playButton;
  pc.pause = ui->pauseButton;
  pc.seekbar = ui->seekBar;
  int gapless_mb = global_conf.gaplessCacheSizeMb();
  if (gapless_mb <= 0) {
    gapless_mb = 100;
  }
  player = new Playback::Controller(pc, streamBuffer(), QByteArray(), gapless_mb, this);

  connect(library, &DirectoryUi::Controller::createNewPlaylist, playlists, &PlaylistsUi::Controller::on_createPlaylist);
  connect(library, &DirectoryUi::Controller::appendToCurrentPlaylist, playlist, &PlaylistUi::Controller::on_appendToPlaylist);
  const auto play_folders = [=](const QList<QDir> &dirs) { // replacing the current playlist also plays it
    // coming from a station: the local playlist it replaced returns first, and is the one that gets replaced
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(playlists, &PlaylistsUi::Controller::selected, this, [=]() {
      disconnect(*conn);
      playlist->on_replaceAndPlay(dirs);
      playlists->renameCurrent(dirs);
    });
    if (!playlists->removeStationPlaylists(nullptr)) {
      disconnect(*conn);
      playlist->on_replaceAndPlay(dirs);
      playlists->renameCurrent(dirs);
    }
  };
  connect(library, &DirectoryUi::Controller::playFolders, this, play_folders);
  connect(library, &DirectoryUi::Controller::replaceCurrentPlaylist, this, play_folders);
  connect(playlist, &PlaylistUi::Controller::playRequested, this, [=](const std::shared_ptr<Playlist::Playlist> pl) {
    dispatch->on_startFromPlaylistRequested(pl);
  });
  connect(library, &DirectoryUi::Controller::entriesRemoved, this, [this](const QStringList &paths) {
    // files that were trashed or deleted leave every playlist; if the playing track was one of them, the next one takes over
    const quint64 playing = dispatch->state().playingTrack();
    for (const auto &pl : playlists->allPlaylists()) {
      QVector<Track> gone;
      bool playing_gone = false;
      for (const auto &track : pl->tracks()) {
        for (const auto &path : paths) {
          if (track.path() == path || track.path().startsWith(path + QLatin1Char('/'))) {
            gone << track;
            playing_gone = playing_gone || track.uid() == playing;
            break;
          }
        }
      }
      if (gone.isEmpty()) {
        continue;
      }
      if (playing_gone) {
        dispatch->playAfterRemoval(pl, gone); // first, so the removal does not find the playing track missing
      }
      if (pl == playlists->currentPlaylist()) {
        playlist->on_removeTracks(pl->uid(), gone);
      } else {
        for (const auto &track : std::as_const(gone)) {
          playlist->on_consume(pl, track);
        }
      }
    }
  });
  connect(library, &DirectoryUi::Controller::createNewPlaylistFromTracks, playlists, &PlaylistsUi::Controller::on_createPlaylistFromTracks);
  connect(library, &DirectoryUi::Controller::playTracksNow, this, [=](const QVector<Track> &tracks, const QString &name) {
    // make the playlist, and start it as soon as it is there
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(playlists, &PlaylistsUi::Controller::loaded, this, [=](const std::shared_ptr<Playlist::Playlist> pl) {
      disconnect(*conn);
      if (pl != nullptr && !pl->tracks().isEmpty()) { // Play after Stop must restart this station, not an earlier one
        dispatch->state().setSelected(pl->tracks().first().uid());
      }
      dispatch->on_startFromPlaylistRequested(pl);
      playlists->removeStationPlaylists(pl); // one station playlist at a time
    });
    const auto shown = playlists->currentPlaylist();
    if (shown == nullptr || shown->tracks().size() != 1 || !shown->tracks().first().isStream()) {
      local_selected = dispatch->state().selectedTrack();
      local_playlist = shown;
    }
    playlists->on_createPlaylistFromTracks(tracks, name.section(QStringLiteral(" \u2215 "), -1)); // the tab shows the station, not its folder
  });
  // a station that is stopped or fails to play: back to the local playlist, on the track it was on
  connect(player, &Playback::Controller::streamStopped, playlists, &PlaylistsUi::Controller::leaveStationRequested, Qt::QueuedConnection);
  connect(player, &Playback::Controller::streamFailed, playlists, &PlaylistsUi::Controller::leaveStationRequested, Qt::QueuedConnection);
  connect(playlists, &PlaylistsUi::Controller::leaveStationRequested, this, [=]() {
    const auto shown = playlists->currentPlaylist();
    if (shown == nullptr || shown->tracks().size() != 1 || !shown->tracks().first().isStream()) {
      return;
    }
    // with several playlists: the one that was open before the station, if it is still there
    std::shared_ptr<Playlist::Playlist> target;
    for (const auto &pl : playlists->allPlaylists()) {
      if (local_playlist != nullptr && pl->uid() == local_playlist->uid()) {
        target = pl;
      }
    }
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(playlists, &PlaylistsUi::Controller::selected, this, [=](const std::shared_ptr<Playlist::Playlist> pl) {
      if (target != nullptr && pl != nullptr && pl->uid() != target->uid()) {
        return; // the last playlist opens first, on the way to the target
      }
      disconnect(*conn);
      if (pl == nullptr || pl->tracks().isEmpty()) {
        return;
      }
      const int at = pl->trackIndex(local_selected);
      const Track track = pl->tracks().at(at < 0 ? 0 : at);
      dispatch->state().setSelected(track.uid());
      playlist->on_scrollTo(track);
    });
    if (playlists->removeStationPlaylists(nullptr)) {
      player->stop(); // the station's playlist is gone
      const auto now = playlists->currentPlaylist();
      if (target != nullptr && now != nullptr && now->uid() != target->uid()) {
        playlists->on_jumpTo(target);
      }
    } else {
      disconnect(*conn);
    }
  });
  connect(playlist, &PlaylistUi::Controller::createPlaylistRequested, playlists, &PlaylistsUi::Controller::on_createPlaylist);
  connect(playlist, &PlaylistUi::Controller::createPlaylistFromTracksRequested, playlists, &PlaylistsUi::Controller::on_createPlaylistFromTracks);
  connect(playlists, &PlaylistsUi::Controller::removeTracksRequested, playlist, &PlaylistUi::Controller::on_removeTracks);
  connect(playlists, &PlaylistsUi::Controller::tracksAppended, playlist, &PlaylistUi::Controller::on_tracksAppended);
  connect(playlists, &PlaylistsUi::Controller::selected, playlist, &PlaylistUi::Controller::on_load);
  connect(playlists, &PlaylistsUi::Controller::emptied, playlist, &PlaylistUi::Controller::on_unload);
  connect(playlist, &PlaylistUi::Controller::activated, player, &Playback::Controller::play);
  connect(player, &Playback::Controller::started, playlist, &PlaylistUi::Controller::on_start);
  connect(player, &Playback::Controller::paused, playlist, &PlaylistUi::Controller::on_pause);
  connect(player, &Playback::Controller::stopped, playlist, &PlaylistUi::Controller::on_stop);
  connect(player, &Playback::Controller::trackChanged, playlist, &PlaylistUi::Controller::on_trackMetaChanged);
  connect(playlist, &PlaylistUi::Controller::changed, playlists, &PlaylistsUi::Controller::on_playlistChanged);
  connect(player, &Playback::Controller::started, playlists, &PlaylistsUi::Controller::on_start);
  connect(player, &Playback::Controller::stopped, playlists, &PlaylistsUi::Controller::on_stop);

  setupControlsToolBar();
  setupCoverArt();
  setupUiSettings();

  setupPlaybackDispatch();
  setupStatusBar();
  setupTrayIcon();
  setupOrderButtons();
  setupBottomBar();
  setupFilters();
  setupPlayPauseButton();
  setupStreamLog();
  setupResume();
  setupStopAfterCurrentButton();
  setupMainMenu();
  setupShortcuts();
#if defined(MPRIS_ENABLE)
  setupMpris();
#endif
  setupWindowTitle();
  setupPlaybackLog();
  setupSleepLock();
#ifdef ENABLE_GAPLESS
  setupEqualizer();
  setupReplayGain();
  applyCrossfade();
#endif

  preloadPlaylist(args);

  connect(instance, &IPC::Instance::load_files_received, this, [=](const QStringList &lst) {
    preloadPlaylist(lst);
    setWindowState(windowState() & ~Qt::WindowMinimized);
    show();
    raise();
    activateWindow();
  });

#if defined(ENABLE_UPDATE_CHECK)
  setupUpdateChecker();
#endif
}

MainWindow::~MainWindow() {
  AsyncTasks::instance().drain();
  CoverArt::Online::Downloader::instance().shutdown();
  delete ui;
}

void MainWindow::toggleHidden() {
  if (!global_conf.minimizeToTray()) {
    showWindow();
    return;
  }
  const bool hideable = !isHidden() && !isMinimized() && isActiveWindow();
  if (hideable) {
    hide();
  } else {
    showWindow();
  }
}

void MainWindow::showWindow() {
  setWindowState(windowState() & ~Qt::WindowMinimized);
  show();
  raise();
  activateWindow();
}

int MainWindow::streamBuffer() {
  int stream_buffer = global_conf.streamBufferSize();
  if (stream_buffer == 0) {
    stream_buffer = 65536;
    global_conf.saveStreamBufferSize(stream_buffer);
  }
  return stream_buffer;
}

void MainWindow::setupUiSettings() {
  restoreGeometry(local_conf.windowGeomentry());
  // pre-size so restoreState() fits now; Qt drops its deferred state 150 ms after show
  if (isMaximized()) {
    resize(screen()->availableGeometry().size());
  }
  restoreState(local_conf.windowState());

  connect(ui->splitter, &QSplitter::splitterMoved, this, [=](int pos, int index) {
    Q_UNUSED(pos)
    Q_UNUSED(index)
    QList<int> list;
    list.append(ui->splitter->sizes().at(0));
    list.append(ui->splitter->sizes().at(1));
    local_conf.saveSplitterSizes(list);
  });

  auto splitter_sizes = local_conf.splitterSizes();
  if (splitter_sizes.size() == 2) { // older versions saved three sizes, with the playlists pane in between
    ui->splitter->setSizes(splitter_sizes);
  }
}

void MainWindow::closeEvent(QCloseEvent *event) {
  if (!quitting && trayicon != nullptr && global_conf.trayIconEnabled() && global_conf.minimizeToTray()) {
    hide();
    event->ignore();
    return;
  }
  // remember what was playing (or paused) so the next start can pick it up again
  if (!player->isStopped() && !progress_path.isEmpty()) {
    local_conf.saveResumeTrackPath(progress_path);
    local_conf.saveResumeTrackSeconds(progress_seconds);
  } else if (!(player->isStopped() && !resume_path.isEmpty())) { // nothing was played since the start: keep what was remembered
    // stopped (after "Stop after current", say): the next start picks up at the selected track
    QString path;
    const quint64 uid = dispatch->state().selectedTrack();
    const auto pl = playlists->playlistByTrackUid(uid);
    if (pl != nullptr && !pl->trackBy(uid).isStream()) {
      path = pl->trackBy(uid).path();
    }
    local_conf.saveResumeTrackPath(path);
    local_conf.saveResumeTrackSeconds(0);
  }
  player->stop();
  local_conf.saveWindowGeometry(saveGeometry());
  local_conf.saveWindowState(saveState());
  local_conf.sync();
  global_conf.sync();
  if (trayicon != nullptr) {
    trayicon->hide();
  }
  QMainWindow::closeEvent(event);
  qApp->closeAllWindows();
  qApp->quit();
}

void MainWindow::requestQuit() {
  quitting = true;
  close();
}


// A disc with a wedge missing, in the text colour of the current theme.
static QIcon consumeIcon(const QPalette &palette) {
  QPixmap pixmap(64, 64);
  pixmap.fill(Qt::transparent);
  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(QPen(palette.buttonText(), 5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  painter.setBrush(Qt::NoBrush);
  painter.drawPie(QRect(11, 11, 42, 42), 35 * 16, 290 * 16);
  return QIcon(pixmap);
}

void MainWindow::setupOrderButtons() {
  // Two buttons, one of them is always on: "Normal" plays the playlist through once and stops, "Shuffle" plays at random.
  ui->orderRandomButton->setIcon(Icons::get(Icons::Icon::OrderRandom));
  ui->orderRandomButton->setToolTip(tr("Shuffle"));
  ui->orderNoLoopButton->setIcon(Icons::get(Icons::Icon::OrderNoLoop));
  ui->orderNoLoopButton->setToolTip(tr("Normal"));
  order_group = new QButtonGroup(this);
  order_group->setExclusive(true);
  order_group->addButton(ui->orderRandomButton, static_cast<int>(Playlist::Playlist::Random));
  order_group->addButton(ui->orderNoLoopButton, static_cast<int>(Playlist::Playlist::SequentialNoLoop));
  for (QAbstractButton *b : order_group->buttons()) {
    b->setCheckable(true);
  }
  for (QToolButton *b : { ui->orderRandomButton, ui->orderNoLoopButton }) {
    b->setToolButtonStyle(Qt::ToolButtonIconOnly);
  }
  consume_button = new QToolButton(this);
  consume_button->setCheckable(true);
  consume_button->setIcon(consumeIcon(palette()));
  consume_button->setToolButtonStyle(Qt::ToolButtonIconOnly);
  consume_button->setToolTip(tr("Consume: remove tracks from the playlist once they have been played"));
  connect(consume_button, &QToolButton::clicked, this, [=](bool on) {
    auto current_playlist = playlists->currentPlaylist();
    if (current_playlist == nullptr) {
      consume_button->setChecked(false);
      return;
    }
    current_playlist->setConsume(on);
    playlists->on_playlistChanged(current_playlist);
  });
  connect(playlists, &PlaylistsUi::Controller::selected, this, [=](const std::shared_ptr<Playlist::Playlist> playlist) {
    showPlaylistOrder(playlist);
  });
  connect(order_group, &QButtonGroup::idClicked, this, [=](int id) {
    auto current_playlist = playlists->playlistByTrackUid(dispatch->state().selectedTrack());
    if (current_playlist == nullptr) {
      return;
    }
    const auto order = static_cast<Playlist::Playlist::PlaylistRandom>(id);
    current_playlist->setRandom(order);
    playlists->on_playlistChanged(current_playlist);
    showPlaylistOrder(current_playlist);
#if defined(MPRIS_ENABLE)
    if (mpris) {
      mpris->on_shuffleChanged(order == Playlist::Playlist::Random);
    }
#endif
  });
}

void MainWindow::setupBottomBar() {
  ui->toolButtonLibrarySort->setIconSize(QSize(16, 16));

  // Under the cover: what is playing, ReplayGain, the update notice and the order buttons.
  auto *column = static_cast<QBoxLayout *>(cover_pane->layout());
  info_box = new QWidget(cover_pane);
  auto *info = new QVBoxLayout(info_box);
  info_layout = info;
  info->setContentsMargins(0, 0, 0, 0);
  info->addStretch(1);
  info->addWidget(status_label);
#ifdef ENABLE_GAPLESS
  info_separator = new QLabel(QStringLiteral("|"), info_box);
  info_separator->hide(); // only in the bottom bar
  info->addWidget(info_separator);
  info->addWidget(status_label_replaygain);
#endif
#if defined(ENABLE_UPDATE_CHECK)
  info->addWidget(status_label_update);
#endif
  info->addStretch(1);
  column->addWidget(info_box);

  order_box = new QWidget(cover_pane);
  auto *order = new QHBoxLayout(order_box);
  order->setContentsMargins(0, 0, 0, 0);
  order->addStretch(1);
  for (QToolButton *b : { consume_button, ui->orderNoLoopButton, ui->orderRandomButton }) {
    b->setIconSize(QSize(22, 22));
    b->setAutoRaise(true);
    order->addWidget(b);
  }
  column->addStretch(1);
  column->addWidget(order_box);

  // Without the side bar: info and order buttons in a bar along the bottom.
  bottom_bar = new QWidget(this);
  auto *bar = new QHBoxLayout(bottom_bar);
  bar->setContentsMargins(0, 0, 0, 0);
  ui->verticalLayout_4->addWidget(bottom_bar);
  bottom_bar->hide();

  connect(cover_widget, &CoverArt::Widget::coverChanged, this, &MainWindow::placeInfo);
  placeInfo();

  // keep everything a little way off the window border
  ui->centralwidget->layout()->setContentsMargins(8, 6, 8, 8);
}

void MainWindow::placeInfo() {
  // With a cover the info sits in the middle of the room under it; without one it takes the cover's place.
  // In the bottom bar it just fills the bar.
  const bool cover = cover_widget->hasCover();
  cover_widget->setFixedHeight(cover ? kCoverWidth : 0);
  if (!side_bar) {
    info_box->setMinimumHeight(0);
    info_box->setMaximumHeight(QWIDGETSIZE_MAX);
    return;
  }
  info_box->setMinimumHeight(cover ? 0 : kCoverWidth);
  info_box->setMaximumHeight(cover ? QWIDGETSIZE_MAX : kCoverWidth);
  auto *column = static_cast<QBoxLayout *>(cover_pane->layout());
  column->setStretch(column->indexOf(info_box) - 1, cover ? 1 : 0);
}

void MainWindow::setSideBar(bool on) {
  side_bar = on;
  cover_pane->setVisible(on);
  bottom_bar->setVisible(!on);
  tab_transport->setVisible(!on);

  // info and order buttons: under the cover, or along the bottom
  auto *column = static_cast<QBoxLayout *>(cover_pane->layout());
  auto *bar = static_cast<QBoxLayout *>(bottom_bar->layout());
  for (QWidget *w : { info_box, order_box }) {
    column->removeWidget(w);
    bar->removeWidget(w);
  }
  if (on) {
    column->insertWidget(2, info_box);
    column->addWidget(order_box);
  } else {
    bar->addWidget(info_box, 1);
    bar->addWidget(order_box);
  }
  info_box->show();
  order_box->show();

  // transport buttons: top of the column, or beside the playlist tabs
  for (QToolButton *b : { ui->prevButton, ui->nextButton, ui->stopButton, ui->pauseButton, ui->playButton }) {
    side_transport_layout->removeWidget(b);
    tab_transport_layout->removeWidget(b);
    (on ? side_transport_layout : tab_transport_layout)->addWidget(b);
  }

  const Qt::Alignment align = on ? Qt::AlignCenter : (Qt::AlignLeft | Qt::AlignVCenter);
  // bottom bar: the info lines sit next to each other, left-aligned; in the column they stack, centered
  info_layout->setDirection(on ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
  info_layout->setStretch(0, on ? 1 : 0);
  status_label->setAlignment(align);
#ifdef ENABLE_GAPLESS
  status_label_replaygain->setAlignment(align);
  status_label_replaygain->setWordWrap(on);
#endif
#if defined(ENABLE_UPDATE_CHECK)
  status_label_update->setAlignment(align);
  status_label_update->setWordWrap(on);
#endif
#ifdef ENABLE_GAPLESS
  updateReplayGainStatus();
#endif
  placeInfo();
}

void MainWindow::setupFilters() {
  // the filter boxes stay hidden until asked for (Alt+1 library, Alt+3 tracks);
  // they hide again once they are empty and you leave them
  const QList<QLineEdit *> edits = { ui->treeViewSearch, ui->tableViewSearch };
  for (QLineEdit *edit : edits) {
    edit->setClearButtonEnabled(true);
    edit->hide();
  }
  connect(qApp, &QApplication::focusChanged, this, [=](QWidget *old, QWidget *) {
    for (QLineEdit *edit : edits) {
      if (old == edit && edit->text().isEmpty()) {
        edit->hide();
      }
    }
  });
}

void MainWindow::showFilter(QLineEdit *edit) {
  edit->show();
  edit->setFocus(Qt::ShortcutFocusReason);
  edit->selectAll();
}

void MainWindow::showSelectedTrack() {
  auto selected_playlist = playlists->playlistByTrackUid(dispatch->state().selectedTrack());
  const Track track = selected_playlist != nullptr ? selected_playlist->trackBy(dispatch->state().selectedTrack()) : Track();
  if (selected_playlist != nullptr) {
    player->previewWaveform(track);
    // while stopped, the cover shows the selected track too
    if (player->isStopped()) {
      cover_widget->setTrack(track);
    }
  }
  // and so does the info under it
  if (player->isStopped()) {
    status_label->showTrack(track);
#ifdef ENABLE_GAPLESS
    info_track = track;
    updateReplayGainStatus();
#endif
  }
}

void MainWindow::setupPlayPauseButton() {
  // one button for Play and Pause: Pause takes Play's place while a track is playing
  ui->pauseButton->hide();
  // the progress bar only shows while a track is loaded; the stretch keeps the menu button on the right
  ui->horizontalLayout->setStretchFactor(ui->seekBar, 1);
  ui->horizontalLayout->insertStretch(0, 0);
  ui->horizontalLayout->removeWidget(ui->menuButton);
  ui->horizontalLayout->addWidget(ui->menuButton);
  ui->seekBar->hide();
  connect(player, &Playback::Controller::started, this, [=](const Track &track) {
    ui->playButton->hide();
    ui->pauseButton->setChecked(true);
    ui->pauseButton->show();
    ui->seekBar->setVisible(!track.isStream()); // a stream has no position
  });
  connect(player, &Playback::Controller::trackChanged, this, [=](const Track &track) {
    if (track.isStream()) {
      library->learnStationBitrate(track.url(), track.bitrate());
    }
  });
  // while stopped the bar shows the selected track's waveform, and only when there is one
  connect(player, &Playback::Controller::stopped, ui->seekBar, &QWidget::hide);
  connect(player, &Playback::Controller::stopped, this, &MainWindow::showSelectedTrack);
  connect(ui->seekBar, &Playback::Seekbar::peaksChanged, this, [=](bool present) {
    if (player->isStopped()) {
      ui->seekBar->setVisible(present);
    }
  });
  const auto show_play = [=]() {
    ui->pauseButton->hide();
    ui->playButton->show();
  };
  connect(player, &Playback::Controller::paused, this, show_play);
  connect(player, &Playback::Controller::stopped, this, show_play);
}

namespace {
  // One row of the stream history: the time softened at the left, the title centered in italics, the newest row bold.
  class StreamLogDelegate : public QStyledItemDelegate {
  public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override {
      QSize size = QStyledItemDelegate::sizeHint(option, index);
      size.setHeight(option.fontMetrics.height() + 10);
      return size;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
      QStyleOptionViewItem opt = option;
      initStyleOption(&opt, index);
      opt.text.clear();
      QStyle *style = opt.widget ? opt.widget->style() : QApplication::style();
      style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

      QFont font = opt.font;
      font.setBold(index.row() == 0);
      font.setItalic(true);
      QFont time_font = opt.font; // the time stays upright
      time_font.setBold(index.row() == 0);
      const int indent = opt.rect.width() / 8;
      const QFontMetrics metrics(font);
      // both sides get the same room, so the title stays centered: the time at the left, the station at the right
      const int time_width = qMax(indent + QFontMetrics(time_font).horizontalAdvance(QStringLiteral("00:00")) + 16, opt.rect.width() / 4);
      QColor soft = opt.palette.color(QPalette::Text);
      soft.setAlpha(170);

      painter->save();
      painter->setFont(time_font);
      painter->setPen(soft);
      painter->drawText(opt.rect.adjusted(indent, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter,
                        index.data(Qt::UserRole + 1).toString());
      const QRect station_rect = opt.rect.adjusted(opt.rect.width() - time_width + 8, 0, -8, 0);
      painter->drawText(station_rect, Qt::AlignRight | Qt::AlignVCenter,
                        QFontMetrics(time_font).elidedText(index.data(Qt::UserRole + 2).toString(), Qt::ElideRight, station_rect.width()));
      painter->setFont(font);
      painter->setPen(opt.palette.color(QPalette::Text));
      const QRect text_rect = opt.rect.adjusted(time_width, 0, -time_width, 0);
      painter->drawText(text_rect, Qt::AlignHCenter | Qt::AlignVCenter,
                        metrics.elidedText(index.data(Qt::UserRole).toString(), Qt::ElideRight, text_rect.width()));
      painter->restore();
    }
  };
}

// While a stream plays, a list of what the station has played shares the playlist area.
// It stays, also when playback stops, until a local file starts.
void MainWindow::setupStreamLog() {
  stream_log = new QListWidget(this);
  stream_log->setSelectionMode(QAbstractItemView::NoSelection);
  stream_log->setFocusPolicy(Qt::NoFocus);
  stream_log->setTextElideMode(Qt::ElideRight);
  stream_log->setItemDelegate(new StreamLogDelegate(stream_log));
  stream_log->hide();
  stream_log->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(stream_log, &QWidget::customContextMenuRequested, this, [=](const QPoint &pos) {
    const auto *item = stream_log->itemAt(pos);
    if (item == nullptr) {
      return;
    }
    const QString song = item->data(Qt::UserRole).toString();
    const QString query = QString::fromLatin1(QUrl::toPercentEncoding(song));
    QMenu menu;
    menu.addAction(tr("Copy title"), this, [=]() { QApplication::clipboard()->setText(song); });
    menu.addAction(tr("Search online"), this, [=]() { QDesktopServices::openUrl(QUrl(QStringLiteral("https://duckduckgo.com/?q=") + query)); });
    menu.addAction(tr("Search in Spotify"), this, [=]() { QDesktopServices::openUrl(QUrl(QStringLiteral("https://open.spotify.com/search/") + query)); });
    menu.exec(stream_log->viewport()->mapToGlobal(pos));
  });
  auto *layout = static_cast<QBoxLayout *>(ui->tableView->parentWidget()->layout());
  layout->insertWidget(layout->indexOf(ui->tableView) + 1, stream_log, 3);
  layout->setStretchFactor(ui->tableView, 1);

  const auto show_log = [=](bool on) {
    if (on == stream_log_shown) {
      return;
    }
    stream_log_shown = on;
    stream_log->setVisible(on);
    ui->tableView->setVisible(!on); // a station has no use for the playlist: the log takes the room
  };

  // a local playlist (a new one, or another tab) brings the playlist back, so its tracks can be played
  connect(playlists, &PlaylistsUi::Controller::selected, this, [=](const std::shared_ptr<Playlist::Playlist> pl) {
    if (pl != nullptr && !pl->tracks().isEmpty() && !pl->tracks().first().isStream()) {
      show_log(false);
    }
  });

  connect(player, &Playback::Controller::started, this, [=](const Track &track) {
    if (!track.isStream()) {
      show_log(false);
      return;
    }
    show_log(true);
    refillStreamLog();
  });
}

// The list under the playlist shows the playback log, newest first.
void MainWindow::refillStreamLog() {
  if (playback_log == nullptr) {
    return;
  }
  const auto *log = playback_log->logModel();
  stream_log->clear();
  for (int i = 0; i < log->rowCount(); i++) {
    const auto entry = log->itemAt(log->index(i, 0));
    const QString time = entry.time.toLocalTime().toString(QStringLiteral("HH:mm"));
    auto *item = new QListWidgetItem(time + QStringLiteral("  ") + entry.text);
    item->setData(Qt::UserRole, entry.text);
    item->setData(Qt::UserRole + 1, time);
    item->setData(Qt::UserRole + 2, entry.station);
    item->setToolTip(entry.station.isEmpty() ? entry.text : entry.text + QStringLiteral("\n") + entry.station);
    stream_log->addItem(item);
  }
}

void MainWindow::setupResume() {
  // keep track of the playing position so it can be saved when the window closes
  connect(player, &Playback::Controller::progress, this, [=](const Track &track, int seconds) {
    progress_path = track.path();
    progress_seconds = seconds;
  });

  // there is always a selected track: when nothing is selected yet, take the first one of the loaded playlist.
  // The delay lets the remembered track below be selected first.
  connect(playlists, &PlaylistsUi::Controller::selected, this, [=](const std::shared_ptr<Playlist::Playlist> pl) {
    QTimer::singleShot(50, this, [=]() {
      if (pl != nullptr && dispatch->state().selectedTrack() == 0 && !pl->tracks().isEmpty()) {
        playlist->on_scrollTo(pl->tracks().first());
      }
    });
  });

  resume_path = local_conf.resumeTrackPath();
  resume_seconds = local_conf.resumeTrackSeconds();
  if (resume_path.isEmpty()) {
    return;
  }

  // once the playlists are loaded, select the remembered track so Play starts it
  auto conn = std::make_shared<QMetaObject::Connection>();
  *conn = connect(playlists, &PlaylistsUi::Controller::selected, this, [=](const std::shared_ptr<Playlist::Playlist> pl) {
    disconnect(*conn);
    if (pl != nullptr) {
      for (const Track &t : pl->tracks()) {
        if (t.path() == resume_path) {
          resume_armed = true;
          QTimer::singleShot(0, this, [=]() {
            playlist->on_scrollTo(t);
            // show where the track was left; Play then starts it and jumps to that position
            QTimer::singleShot(400, this, [=]() {
              ui->seekBar->setMaximum(static_cast<int>(t.duration() / 1000));
              ui->seekBar->setValue(resume_seconds);
            });
          });
          return;
        }
      }
    }
    resume_path.clear();
  });

  // when the remembered track is started, jump to the remembered position
  connect(player, &Playback::Controller::started, this, [=](const Track &track) {
    if (!resume_armed) {
      return;
    }
    resume_armed = false;
    if (track.path() == resume_path && resume_seconds > 0) {
      const int seconds = resume_seconds;
      ui->seekBar->setValue(seconds);
      // jump as soon as the engine reports its first position, and keep the bar at the saved position
      // until the engine has caught up with it (it reports the old position until then)
      auto hold = std::make_shared<QMetaObject::Connection>();
      auto sought = std::make_shared<bool>(false);
      *hold = connect(player, &Playback::Controller::progress, this, [=](const Track &, int position) {
        if (!*sought) {
          *sought = true;
          player->seek(seconds);
        }
        if (position < seconds - 1) { // the engine still sends a stale position now and then
          ui->seekBar->setValue(seconds);
        }
      });
      QTimer::singleShot(1500, this, [=]() {
        if (progress_seconds < seconds - 1) {
          player->seek(seconds); // the first jump did not take
        }
      });
      QTimer::singleShot(2000, this, [=]() {
        disconnect(*hold);
      });
    }
    resume_path.clear();
  });
}

void MainWindow::showPlaylistOrder(const std::shared_ptr<Playlist::Playlist> &playlist) {
  if (playlist == nullptr || order_group == nullptr) {
    return;
  }
  consume_button->setChecked(playlist->consume());
  const bool shuffle = playlist->random() == Playlist::Playlist::Random;
  ui->orderRandomButton->setChecked(shuffle);
  ui->orderNoLoopButton->setChecked(!shuffle);
}

#if defined(MPRIS_ENABLE)
void MainWindow::setupMpris() {
  mpris = new Mpris(player, global_conf, this);
  connect(mpris, &Mpris::quit, this, &MainWindow::requestQuit);
  connect(mpris, &Mpris::shuffleChanged, this, [=](bool val) {
    auto selected = playlists->playlistByTrackUid(dispatch->state().selectedTrack());
    if (selected != nullptr) {
      selected->setRandom(val ? Playlist::Playlist::Random : Playlist::Playlist::SequentialNoLoop);
      playlists->on_playlistChanged(selected);
      showPlaylistOrder(selected);
    }
  });

  auto *taskbar = new TaskbarProgress(this);
  connect(player, &Playback::Controller::progress, taskbar, [=](const Track &track, int seconds) {
    taskbar->setPosition(seconds, track.duration());
  });
  connect(player, &Playback::Controller::stopped, taskbar, &TaskbarProgress::hide);
  connect(qApp, &QCoreApplication::aboutToQuit, taskbar, &TaskbarProgress::hide);
}
#endif

void MainWindow::setupStopAfterCurrentButton() {
  stop_after_current_action = new QAction(tr("Stop after current track"), this);
  stop_after_current_action->setCheckable(true);
  connect(stop_after_current_action, &QAction::toggled, dispatch, &Playback::Dispatch::setStopAfterCurrent);
  // right-click on Stop switches "stop after current track" on or off; Stop looks pressed while it is on
  ui->stopButton->setToolTip(tr("Stop") + QStringLiteral("\n") + tr("Right-click: stop after current track"));
  ui->stopButton->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(ui->stopButton, &QWidget::customContextMenuRequested, this, [=]() {
    stop_after_current_action->toggle();
  });
  // while "stop after current track" is on, Stop looks pressed (like the order buttons); a left click must not latch it
  ui->stopButton->setCheckable(true);
  connect(ui->stopButton, &QToolButton::toggled, this, [=]() {
    if (ui->stopButton->isChecked() != stop_after_current_action->isChecked()) {
      ui->stopButton->setChecked(stop_after_current_action->isChecked());
    }
  });
  connect(stop_after_current_action, &QAction::toggled, ui->stopButton, &QToolButton::setChecked);
  connect(dispatch, &Playback::Dispatch::stopAfterCurrentChanged, this, [=](bool on) {
    stop_after_current_action->setChecked(on);
  });
}

void MainWindow::setupControlsToolBar() {
  controls_toolbar = new QToolBar(this);
  controls_toolbar->setObjectName("controlsToolBar");
  controls_toolbar->setFloatable(false);
  controls_toolbar->setAllowedAreas(Qt::TopToolBarArea | Qt::BottomToolBarArea);
  controls_toolbar->setMovable(false);
  controls_toolbar->addWidget(ui->topControls);
  addToolBar(Qt::TopToolBarArea, controls_toolbar);
}

QMenu *MainWindow::createPopupMenu() {
  return nullptr;
}

void MainWindow::setupCoverArt() {
  cover_widget = new CoverArt::Widget(this);

  // A column next to the panels rather than a dock: a dock draws its own outline and always runs the full height.
  // From the top: the transport buttons, the cover, then what setupBottomBar() adds (info, ReplayGain, order buttons).
  // alignTopWith() insets the column until its top and bottom meet the library tree and the track table.
  cover_pane = new QWidget(this);
  cover_pane->setFixedWidth(kCoverWidth);
  auto *cover_layout = new QVBoxLayout(cover_pane);
  cover_layout->setContentsMargins(0, 0, 0, 0);
  cover_widget->setFixedWidth(kCoverWidth); // the height is the width while there is a cover, see placeInfo()
  cover_layout->addWidget(cover_widget);
  cover_layout->addStretch(1);
  cover_widget->alignTopWith(ui->tableView);

  ui->verticalLayout_4->removeWidget(ui->splitter);
  auto *panels = new QHBoxLayout;
  panels->addWidget(ui->splitter, 1);
  panels->addWidget(cover_pane);
  ui->verticalLayout_4->addLayout(panels, 1);

  // Top right of the window, above the cover.
  auto *transport_slot = new QWidget(cover_pane);
  transport_slot->setGeometry(0, 0, kCoverWidth, kTransportSize);
  auto *transport = new QHBoxLayout(transport_slot);
  side_transport_layout = transport;
  transport->setContentsMargins(0, 0, 0, 0);
  transport->addStretch();
  for (QToolButton *b : { ui->prevButton, ui->nextButton, ui->stopButton, ui->pauseButton, ui->playButton }) {
    b->setAutoRaise(true);
    b->setFixedSize(kTransportSize, kTransportSize);
    transport->addWidget(b);
  }

  connect(player, &Playback::Controller::started, cover_widget, &CoverArt::Widget::setTrack);
  connect(player, &Playback::Controller::trackChanged, cover_widget, &CoverArt::Widget::setTrack);
  connect(player, &Playback::Controller::stopped, cover_widget, &CoverArt::Widget::clear);

  // The only trigger for online cover lookups: driving it from playback rather than from
  // Track::artCover() is what keeps "current track only" true no matter who reads a cover.
  CoverArt::Online::Downloader::instance().init(global_conf);
  connect(player, &Playback::Controller::started, &CoverArt::Online::Downloader::instance(),
          &CoverArt::Online::Downloader::request);
  connect(player, &Playback::Controller::trackChanged, &CoverArt::Online::Downloader::instance(),
          &CoverArt::Online::Downloader::request);

  connect(cover_widget, &CoverArt::Widget::trackInfoRequested, this, &MainWindow::openTrackInfo);
  connect(playlist, &PlaylistUi::Controller::trackInfoRequested, this, &MainWindow::openTrackInfo);
}

void MainWindow::openTrackInfo(const Track &track) {
  auto pl = playlists->playlistByTrackUid(track.uid());
  TrackInfoDialog *dlg = new TrackInfoDialog(track, global_conf, pl, this);
  dlg->setModal(false);
  connect(dlg, &TrackInfoDialog::finished, dlg, &TrackInfoDialog::deleteLater);
  connect(dlg, &TrackInfoDialog::tagEditorOpened, this, [this, pl](TagEditorDialog *editor) {
    connect(editor, &TagEditorDialog::saved, playlist, [this, pl](const QList<quint64> &uids) {
      playlist->on_tracksChanged(pl, uids);
    });
  });
#ifdef ENABLE_GAPLESS
  dlg->setReplayGain(replay_gain);
#endif
  dlg->show();
}

void MainWindow::setupMainMenu() {
  ui->menuButton->setIcon(Icons::get(Icons::Icon::Menu));
  ui->menuButton->setToolButtonStyle(Qt::ToolButtonIconOnly);

  main_menu = new MainMenu(ui->menuButton, global_conf, local_conf);
  auto *radio_action = new QAction(tr("Radio (streams)"), this);
  radio_action->setCheckable(true);
  radio_action->setChecked(local_conf.radioEnabled());
  connect(radio_action, &QAction::toggled, this, [this](bool on) {
    local_conf.saveRadioEnabled(on);
    local_conf.sync();
    library->refreshTabs();
  });
  auto *playlists_action = new QAction(tr("Multiple playlists"), this);
  playlists_action->setCheckable(true);
  playlists_action->setChecked(local_conf.playlistsEnabled());
  connect(playlists_action, &QAction::toggled, this, [this](bool on) {
    local_conf.savePlaylistsEnabled(on);
    local_conf.sync();
    playlists->setMultiple(on);
    library->setMultiplePlaylists(on);
  });
  auto *side_bar_action = new QAction(tr("Side bar (w/ cover)"), this);
  side_bar_action->setCheckable(true);
  side_bar_action->setChecked(!local_conf.statusBarMode());
  connect(side_bar_action, &QAction::toggled, this, [this](bool on) {
    local_conf.saveStatusBarMode(!on);
    local_conf.sync();
    setSideBar(on);
  });
  setSideBar(!local_conf.statusBarMode());
  main_menu->setViewActions({ side_bar_action, playlists_action, radio_action });
  connect(main_menu, &MainMenu::exit, this, &MainWindow::requestQuit);
  connect(main_menu, &MainMenu::openSettings, this, &MainWindow::openSettings);
}

void MainWindow::openSettings() {
  SettingsDialog dlg(global_conf, local_conf, shortcuts, this);
  connect(&dlg, &SettingsDialog::trayIconToggled, this, &MainWindow::setupTrayIcon);
  connect(&dlg, &SettingsDialog::libraryFoldersChanged, library, &DirectoryUi::Controller::refreshTabs);
  connect(&dlg, &SettingsDialog::colorSchemeChanged, static_cast<MusikApplication *>(qApp), &MusikApplication::applyColorScheme);
#ifdef ENABLE_GAPLESS
  connect(&dlg, &SettingsDialog::crossfadeChanged, this, &MainWindow::applyCrossfade);
  connect(&dlg, &SettingsDialog::replayGainChanged, replay_gain, &ReplayGain::Manager::reload);
#endif
  dlg.exec();
}

void MainWindow::setupTrayIcon() {
  if (trayicon != nullptr) {
    trayicon->hide();
    trayicon->deleteLater();
    trayicon = nullptr;
  }
  if (!global_conf.trayIconEnabled()) {
    return;
  }
  trayicon = new TrayIcon(this);
  connect(static_cast<MusikApplication *>(qApp), &MusikApplication::paletteChanged, trayicon, &TrayIcon::refreshIcons);
  connect(player, &Playback::Controller::started, trayicon, &TrayIcon::on_playerStarted);
  connect(player, &Playback::Controller::stopped, trayicon, &TrayIcon::on_playerStopped);
  connect(player, &Playback::Controller::paused, trayicon, &TrayIcon::on_playerPaused);
  connect(player, &Playback::Controller::progress, trayicon, &TrayIcon::on_playerProgress);

  connect(trayicon, &TrayIcon::startTriggered, player->controls().play, &QToolButton::click);
  connect(trayicon, &TrayIcon::pauseTriggered, player->controls().pause, &QToolButton::click);
  connect(trayicon, &TrayIcon::stopTriggered, player->controls().stop, &QToolButton::click);
  connect(trayicon, &TrayIcon::nextTriggered, player->controls().next, &QToolButton::click);
  connect(trayicon, &TrayIcon::prevTriggered, player->controls().prev, &QToolButton::click);

  connect(trayicon, &TrayIcon::clicked, this, &MainWindow::toggleHidden);
  connect(trayicon, &TrayIcon::showWindowTriggered, this, &MainWindow::showWindow);
  connect(trayicon, &TrayIcon::quitTriggered, this, &MainWindow::requestQuit);
}

void MainWindow::setupPlaybackDispatch() {
  dispatch = new Playback::Dispatch(global_conf, playlists);

  connect(playlist, &PlaylistUi::Controller::selected, this, [=](const Track &track) {
    dispatch->state().setSelected(track.uid());
    showSelectedTrack();
  });

  connect(playlist, &PlaylistUi::Controller::cursorRestored, this, [=](const Track &track) {
    dispatch->state().setSelected(track.uid());
    showSelectedTrack();
  });

  connect(player, &Playback::Controller::started, dispatch, &Playback::Dispatch::on_started);
  connect(player, &Playback::Controller::progress, dispatch, &Playback::Dispatch::on_progress);
  connect(player, &Playback::Controller::stopped, dispatch, &Playback::Dispatch::on_stopped);
  connect(playlist, &PlaylistUi::Controller::changed, dispatch, &Playback::Dispatch::on_playlistContentChanged);
  connect(playlist, &PlaylistUi::Controller::removing, this, [this](const std::shared_ptr<Playlist::Playlist> &pl, const QVector<Track> &gone) {
    // the playing track is removed from its playlist: the next one takes over
    const quint64 playing = dispatch->state().playingTrack();
    for (const auto &track : gone) {
      if (playing != 0 && track.uid() == playing) {
        dispatch->playAfterRemoval(pl, gone);
        return;
      }
    }
  });
  connect(playlists, &PlaylistsUi::Controller::removed, dispatch, &Playback::Dispatch::on_playlistContentChanged);

  connect(player, &Playback::Controller::prevRequested, dispatch, &Playback::Dispatch::on_prevRequested);
  connect(player, &Playback::Controller::nextRequested, dispatch, &Playback::Dispatch::on_nextRequested);
  connect(player, &Playback::Controller::trackFinished, dispatch, &Playback::Dispatch::on_trackFinished);
  connect(player, &Playback::Controller::aboutToFinish, dispatch, &Playback::Dispatch::on_aboutToFinish);
  connect(dispatch, &Playback::Dispatch::consumeRequested, playlist, &PlaylistUi::Controller::on_consume);
  connect(dispatch, &Playback::Dispatch::prepareNext, player, &Playback::Controller::prepareNextTrack);
  connect(player, &Playback::Controller::startRequested, dispatch, &Playback::Dispatch::on_startRequested);
  connect(player, &Playback::Controller::trackChangedQuery, dispatch, &Playback::Dispatch::on_trackChangedQuery);
  connect(dispatch, &Playback::Dispatch::trackChangedQueryComplete, player, &Playback::Controller::trackChangedQueryComplete);
  connect(dispatch, &Playback::Dispatch::play, player, &Playback::Controller::play);
  connect(dispatch, &Playback::Dispatch::stop, player, &Playback::Controller::stop);

  connect(playlists, &PlaylistsUi::Controller::doubleclicked, dispatch, &Playback::Dispatch::on_startFromPlaylistRequested);

  connect(dispatch, &Playback::Dispatch::noTrackToStart, this, [=]() {
    autoplay_created_playlist = library->createPlaylistFromSelection();
  });

  // previous and next only show when there is a track before or after the current one; their slots stay empty otherwise
  for (QToolButton *b : { ui->prevButton, ui->nextButton }) {
    QSizePolicy policy = b->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    b->setSizePolicy(policy);
  }
  const auto update_skip_buttons = [=]() {
    quint64 uid = dispatch->state().playingTrack();
    if (uid == 0) {
      uid = dispatch->state().selectedTrack();
    }
    const auto pl = playlists->playlistByTrackUid(uid);
    const bool several = pl != nullptr && pl->tracks().size() > 1;
    const bool shuffled = several && pl->random() == Playlist::Playlist::Random;
    ui->prevButton->setVisible(dispatch->state().playingTrack() != 0 && pl != nullptr && !pl->trackBy(uid).isStream());
    ui->nextButton->setVisible(several && (shuffled || pl->trackIndex(uid) < pl->tracks().size() - 1));
    ui->stopButton->setVisible(pl == nullptr || !pl->trackBy(uid).isStream()); // a station has no use for it: pause already stops it
  };
  connect(player, &Playback::Controller::started, this, update_skip_buttons);
  connect(player, &Playback::Controller::stopped, this, update_skip_buttons);
  connect(playlist, &PlaylistUi::Controller::selected, this, update_skip_buttons);
  connect(playlist, &PlaylistUi::Controller::cursorRestored, this, update_skip_buttons);
  connect(playlist, &PlaylistUi::Controller::changed, this, update_skip_buttons);
  connect(playlists, &PlaylistsUi::Controller::selected, this, update_skip_buttons);
  update_skip_buttons();
  connect(playlists, &PlaylistsUi::Controller::loaded, this, [=](const std::shared_ptr<Playlist::Playlist> pl) {
    if (!autoplay_created_playlist) {
      return;
    }
    autoplay_created_playlist = false;
    // loaded() is emitted before selected(), so the track view has not switched to pl yet
    QTimer::singleShot(0, this, [=]() { dispatch->on_startFromPlaylistRequested(pl); });
  });
}

void MainWindow::setupStatusBar() {
  status_label = new StatusBarLabel(this);
  connect(player, &Playback::Controller::started, status_label, &StatusBarLabel::on_playerStarted);
  connect(player, &Playback::Controller::stopped, status_label, &StatusBarLabel::on_playerStopped);
  connect(player, &Playback::Controller::paused, status_label, &StatusBarLabel::on_playerPaused);
  connect(player, &Playback::Controller::streamFailed, status_label, &StatusBarLabel::on_streamFailed);
  connect(player, &Playback::Controller::progress, status_label, &StatusBarLabel::on_progress);

  connect(status_label, &StatusBarLabel::doubleclicked, this, [=]() {
    auto current_track_uid = dispatch->state().playingTrack();
    auto current_playlist = playlists->playlistByTrackUid(current_track_uid);
    if (current_playlist != nullptr) {
      playlists->on_jumpTo(current_playlist);
      playlist->on_scrollTo(current_playlist->trackBy(current_track_uid));
    }
  });

#if defined(ENABLE_UPDATE_CHECK)
  status_label_update = new QLabel(this);
  status_label_update->setTextFormat(Qt::RichText);
  status_label_update->setTextInteractionFlags(Qt::TextBrowserInteraction);
  status_label_update->setOpenExternalLinks(true);
  status_label_update->setWordWrap(true);
  status_label_update->setAlignment(Qt::AlignCenter);
  status_label_update->hide();
#endif

#ifdef ENABLE_GAPLESS
  status_label_replaygain = new QLabel(this);
  status_label_replaygain->setWordWrap(true);
  status_label_replaygain->setAlignment(Qt::AlignCenter);
  status_label_replaygain->hide();
  status_label_replaygain->setContextMenuPolicy(Qt::CustomContextMenu);
#endif
}

#if defined(ENABLE_UPDATE_CHECK)
void MainWindow::setupUpdateChecker() {
  if (global_conf.disableAutoUpdateCheck()) {
    return;
  }
  update_checker = new UpdateChecker(this);
  connect(update_checker, &UpdateChecker::updateAvailable, this, [this](const QString &version, const QString &url) {
    status_label_update->setText(tr("Update available:") + QString(" <a href=\"%1\">v%2</a>").arg(url, version));
    status_label_update->show();
  });
  QTimer::singleShot(0, this, [this]() { update_checker->check(); });
}
#endif

void MainWindow::setupShortcuts() {
  shortcuts = new Shortcuts(global_conf, local_conf, this);

  connect(shortcuts, &Shortcuts::quit, this, &MainWindow::requestQuit);
  connect(shortcuts, &Shortcuts::focusLibrary, this, [=]() {
    ui->treeView->setFocus(Qt::ShortcutFocusReason);
  });
  connect(shortcuts, &Shortcuts::focusPlaylists, this, [=]() {
    playlist_tabs->setFocus(Qt::ShortcutFocusReason);
  });
  connect(shortcuts, &Shortcuts::focusPlaylist, this, [=]() {
    ui->tableView->setFocus(Qt::ShortcutFocusReason);
  });
  connect(shortcuts, &Shortcuts::focusFilterLibrary, this, [=]() {
    showFilter(ui->treeViewSearch);
  });
  connect(shortcuts, &Shortcuts::focusFilterPlaylist, this, [=]() {
    showFilter(ui->tableViewSearch);
  });
  // Ctrl+F: open the filter of the pane that has the focus
  connect(shortcuts, &Shortcuts::filterActivePane, this, [=]() {
    QWidget *focused = QApplication::focusWidget();
    if (focused != nullptr && (focused == ui->treeView || ui->treeView->isAncestorOf(focused))) {
      showFilter(ui->treeViewSearch);
    } else {
      showFilter(ui->tableViewSearch);
    }
  });

  connect(shortcuts, &Shortcuts::play, this, [&]() {
    if (player->isStopped()) {
      player->controls().play->click();
    }
  });
  connect(shortcuts, &Shortcuts::stop, player->controls().stop, &QToolButton::click);
  connect(shortcuts, &Shortcuts::pause, player->controls().pause, &QToolButton::click);
  connect(shortcuts, &Shortcuts::prev, player->controls().prev, &QToolButton::click);
  connect(shortcuts, &Shortcuts::next, player->controls().next, &QToolButton::click);

  connect(shortcuts, &Shortcuts::openMainMenu, main_menu, &MainMenu::on_open);

  connect(shortcuts, &Shortcuts::jumpToPLayingTrack, status_label, &StatusBarLabel::doubleclicked);

  connect(shortcuts, &Shortcuts::playPause, this, [=]() {
    if (player->state() == Playback::Controller::Playing) {
      player->controls().pause->click();
    } else {
      player->controls().play->click();
    }
  });
  connect(shortcuts, &Shortcuts::openSettings, this, &MainWindow::openSettings);
}

void MainWindow::setupWindowTitle() {
  // the title shows the app name while idle and just the track while playing or paused;
  // Qt appends the display name to every title, so clear it and set the titles ourselves
  const QString app_name = qApp->applicationDisplayName();
  qApp->setApplicationDisplayName(QString());
  setWindowTitle(app_name);
  connect(player, &Playback::Controller::started, this, [=](const Track &track) {
    auto title = Text::elide(track.shortText(), kWindowTitleTrackLimit);
    if (!track.isStream() && track.duration() > 0) {
      title += QStringLiteral(" (%1)").arg(track.formattedDuration());
    }
    setWindowTitle(title);
  });
  connect(player, &Playback::Controller::trackChanged, this, [=](const Track &track) {
    // a stream announces its songs while it plays
    if (track.isStream() && !player->isStopped() && !track.streamMeta().nowPlaying().isEmpty()) {
      setWindowTitle(Text::elide(track.streamMeta().nowPlaying() + QStringLiteral(" \u00b7 ") + track.stationName(), kWindowTitleTrackLimit));
    }
  });
  connect(player, &Playback::Controller::stopped, this, [=]() {
    setWindowTitle(app_name);
  });
}

void MainWindow::setupPlaybackLog() {
  playback_log = new PlaybackLogUi::Controller(global_conf, this);
  connect(main_menu, &MainMenu::openPlaybackLog, playback_log, &PlaybackLogUi::Controller::showWindow);
  connect(player, &Playback::Controller::started, playback_log, &PlaybackLogUi::Controller::append);
  connect(player, &Playback::Controller::trackChanged, playback_log, &PlaybackLogUi::Controller::append);
  connect(playback_log->logModel(), &PlaybackLogUi::Model::changed, this, &MainWindow::refillStreamLog);

  connect(playback_log, &PlaybackLogUi::Controller::jumpToTrack, this, [=](quint64 track_uid) {
    auto plst = playlists->playlistByTrackUid(track_uid);
    if (plst != nullptr) {
      playlists->on_jumpTo(plst);
      playlist->on_scrollTo(plst->trackBy(track_uid));
    }
  });

  connect(shortcuts, &Shortcuts::openPlabackLog, playback_log, &PlaybackLogUi::Controller::showWindow);
  connect(status_label, &StatusBarLabel::showPlaybackLog, playback_log, &PlaybackLogUi::Controller::showWindow);
}

void MainWindow::setupSleepLock() {
  if (!global_conf.inhibitSleepWhilePlaying()) {
    sleep_lock = nullptr;
    return;
  }

  sleep_lock = new SleepLock(this);
  connect(player, &Playback::Controller::started, this, [=](Track _track) {
    Q_UNUSED(_track);
    sleep_lock->activate(true);
  });
  connect(player, &Playback::Controller::paused, this, [=](Track _track) {
    Q_UNUSED(_track);
    sleep_lock->activate(false);
  });
  connect(player, &Playback::Controller::stopped, this, [=]() {
    sleep_lock->activate(false);
  });
}

#ifdef ENABLE_GAPLESS
void MainWindow::setupEqualizer() {
  // The engine owns device resolution, so it also decides which device the EQ is scoped
  // to: hotplug that drops the configured device re-scopes the EQ to the default.
  connect(player, &Playback::Controller::effectiveOutputDeviceChanged, this, &MainWindow::applyEqForDevice);
  applyEqForDevice(player->effectiveOutputDeviceId());

  connect(shortcuts, &Shortcuts::openEqualizer, this, &MainWindow::openEqualizerDialog);
  connect(main_menu, &MainMenu::openEqualizer, shortcuts, &Shortcuts::openEqualizer);
}

void MainWindow::openEqualizerDialog() {
  if (!eq_dialog) {
    eq_dialog = new EqualizerUi::EqualizerDialog(player, local_conf, this);
    eq_dialog->setModal(false);
  }
  eq_dialog->show();
  eq_dialog->raise();
  eq_dialog->activateWindow();
}

void MainWindow::setupReplayGain() {
  replay_gain = new ReplayGain::Manager(global_conf, this);

  player->setReplayGainResolver([this](const Track &t) { return replay_gain->gainDbFor(t); });
  connect(replay_gain, &ReplayGain::Manager::gainsChanged, this, [this]() {
    player->refreshReplayGain();
    updateReplayGainStatus();
  });
  connect(replay_gain, &ReplayGain::Manager::settingsChanged, this,
          &MainWindow::updateReplayGainStatus);

  connect(player, &Playback::Controller::started, this, [this](const Track &track) {
    info_track = track;
    updateReplayGainStatus();
  });

  rg_status_menu = new ReplayGainUi::StatusMenu(*replay_gain, global_conf, this);
  connect(status_label_replaygain, &QLabel::customContextMenuRequested, this,
          [this](const QPoint &pos) {
            rg_status_menu->popup(status_label_replaygain->mapToGlobal(pos));
          });

  updateReplayGainStatus();
}

void MainWindow::applyCrossfade() {
  Playback::Gapless::Crossfade::Settings settings;
  settings.seconds = global_conf.crossfadeSeconds();
  settings.skip_album = global_conf.crossfadeSkipAlbum();
  settings.mixramp = global_conf.mixRamp();
  settings.mixramp_db = global_conf.mixRampDb().value_or(settings.mixramp_db);
  player->setCrossfade(settings);
}

void MainWindow::updateReplayGainStatus() {
  status_label_replaygain->setVisible(info_track.isValid()); // nothing to show without a track
  info_separator->setVisible(!side_bar && info_track.isValid());
  if (info_track.isValid()) {
    status_label_replaygain->setText(replay_gain->statusText(info_track));
  }
}

void MainWindow::applyEqForDevice(const QByteArray &device_id) {
  const Eq::DeviceSettings settings = local_conf.eqDeviceSettings(device_id);
  Eq::EqProfile chosen = Eq::defaultGraphicProfile();
  const QList<Eq::EqProfile> profiles = local_conf.eqProfiles();
  for (const auto &p : profiles) {
    if (p.name == settings.profile) {
      chosen = p;
      break;
    }
  }
  player->setEqualizer(chosen, settings.enabled);
}
#endif


void MainWindow::preloadPlaylist(const QStringList &args) {
  QList<QDir> preload_files;
  for (const auto &i : std::as_const(args)) {
    preload_files << QDir(i);
  }
  if (preload_files.isEmpty()) {
    return;
  }

  cancelPreload();

  preload_deadline = new QTimer(this);
  preload_deadline->setSingleShot(true);
  connect(preload_deadline, &QTimer::timeout, this, &MainWindow::cancelPreload);
  preload_deadline->start(60000);

  preload_conn = connect(playlists, &PlaylistsUi::Controller::loaded, this, [this](const std::shared_ptr<Playlist::Playlist> item) {
    cancelPreload();
    if (item != nullptr && !item->tracks().isEmpty()) {
      emit playlist->activated(item->tracks().first());
    }
  });

  emit library->createNewPlaylist(preload_files, "");
}

void MainWindow::cancelPreload() {
  if (preload_conn) {
    disconnect(preload_conn);
    preload_conn = QMetaObject::Connection();
  }
  if (preload_deadline != nullptr) {
    preload_deadline->stop();
    preload_deadline->deleteLater();
    preload_deadline = nullptr;
  }
}

