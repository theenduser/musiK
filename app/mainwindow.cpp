#include "mainwindow.h"
#include "ui_mainwindow.h"
#include "coverart/covers.h"
#include "coverart/coverartwidget.h"
#include "coverart/online/downloader.h"
#include "lyrics/lyricswidget.h"
#include "playlist_ui/trackinfodialog.h"
#include "icons.h"
#include "musikapplication.h"
#include "asynctasks.h"
#include "textelide.h"

#include <QDebug>
#include <QApplication>
#include <QStyle>
#include <QEvent>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QHash>
#include <QHBoxLayout>
#include <QTimer>
#include <QDockWidget>
#include <QToolBar>
#include <QAction>
#include <QFileInfo>
#include <QFontDatabase>
#include <QComboBox>
#include <QAbstractItemView>
#include <QScreen>

#include "settings_ui/settingsdialog.h"
#ifdef ENABLE_GAPLESS
  #include "equalizer_ui/equalizerdialog.h"
  #include "replaygain/scanworker.h"
  #include "replaygain_ui/replaygaindialog.h"
  #include "playlist/loader.h"
  #include <QtConcurrent>
#endif

namespace {
  constexpr int kWindowTitleTrackLimit = 96;

}

#if defined(ENABLE_UPDATE_CHECK)
  #include "update_check/updatechecker.h"
#endif

#if defined(ENABLE_CRASH_HANDLER)
  #include "crash_handler.h"
  #include "crash_report/crashreport.h"
  #include "feedback_ui/feedbacksender.h"
  #include "feedback_ui/feedbackform.h"
  #include "sysinfo.h"
  #include <QFile>
#endif

MainWindow::MainWindow(const QStringList &args, IPC::Instance *instance, Config::Local &local_c, Config::Global &global_c, QWidget *parent) :
  QMainWindow(parent),
  ui(new Ui::MainWindow),
  local_conf(local_c),
  global_conf(global_c),
  trayicon(nullptr),
  banner(new SlidingBanner(this)),
  modus_operandi(local_c, banner)
  {
#if defined(MPRIS_ENABLE)
  mpris = nullptr;
#endif
  ui->setupUi(this);
  ui->verticalLayout->insertWidget(1, banner);
  // flat, KDE-style buttons that only show a frame on hover/press (transport buttons keep their look)
  for (QToolButton *b : { ui->menuButton, ui->toolButtonLibraries, ui->toolButtonLibrarySort }) {
    b->setAutoRaise(true);
  }
  QIcon app_icon;
  for (const QString &size : {"16x16", "22x22", "24x24", "32x32", "48x48", "64x64", "256x256"})
    app_icon.addFile(":/app/resources/icons/" + size + "/musik.png");
  setWindowIcon(QIcon::fromTheme(QString::fromLatin1(ICON_NAME), app_icon));

  tasks = new BackgroundTasks(this);
  ui->toolButtonTasks->setTasks(tasks);

  library = new DirectoryUi::Controller(ui->treeView, ui->treeViewSearch, ui->comboBoxLibraries, ui->toolButtonLibraries, ui->toolButtonLibrarySort, local_conf, global_conf, modus_operandi, this);
  playlists = new PlaylistsUi::Controller(ui->listView, ui->listViewSearch, local_conf, tasks, modus_operandi, this);
  playlist = new PlaylistUi::Controller(ui->tableView, ui->tableViewSearch, tasks, local_conf, global_conf, modus_operandi, this);

  ui->toolButtonLibrarySort->setIcon(Icons::get(Icons::Icon::Sort));
  ui->toolButtonLibraries->setIcon(Icons::get(Icons::Icon::Settings));
  ui->toolButtonLibraries->setToolButtonStyle(Qt::ToolButtonIconOnly);

  ui->stopButton->setIcon(Icons::get(Icons::Icon::Stop));
  ui->playButton->setIcon(Icons::get(Icons::Icon::Play));
  ui->pauseButton->setIcon(Icons::get(Icons::Icon::Pause));
  ui->nextButton->setIcon(Icons::get(Icons::Icon::Next));
  ui->prevButton->setIcon(Icons::get(Icons::Icon::Prev));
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
  pc.time = ui->timeLabel;
  ui->timeLabel->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  int gapless_mb = global_conf.gaplessCacheSizeMb();
  if (gapless_mb <= 0) {
    gapless_mb = 100;
  }
  player = new Playback::Controller(pc, streamBuffer(), QByteArray(), gapless_mb, modus_operandi, this);
  player->setWaveformEnabled(!global_conf.waveformDisabled());

  connect(library, &DirectoryUi::Controller::createNewPlaylist, playlists, &PlaylistsUi::Controller::on_createPlaylist);
  connect(library, &DirectoryUi::Controller::appendToCurrentPlaylist, playlist, &PlaylistUi::Controller::on_appendToPlaylist);
  connect(library, &DirectoryUi::Controller::createNewPlaylistFromTracks, playlists, &PlaylistsUi::Controller::on_createPlaylistFromTracks);
  connect(library, &DirectoryUi::Controller::appendTracksToCurrentPlaylist, playlist, &PlaylistUi::Controller::on_appendTracks);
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
  setupDockWidgets();
  setupUiSettings();

  setupPlaybackDispatch();
#ifdef ENABLE_MPD_SUPPORT
  setupMpdOrder();
#endif
  setupStatusBar();
  setupTrayIcon();
  setupOrderButtons();
  setupBottomBar();
  setupFilters();
  setupPlayPauseButton();
  setupResume();
  setupFollowCursorButton();
  setupStopAfterCurrentButton();
  setupMainMenu();
  setupShortcuts();
#ifdef Q_OS_MACOS
  setupMacMenuBar();
  setupMacMediaControls();
  setupMacDockMenu();
  setupMacDockIcon();
#endif
#ifdef SMTC_ENABLE
  setupWindowsMediaControls();
#endif
#ifdef Q_OS_WIN
  setupWindowsTaskbar();
#endif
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

  CoverArt::Covers::instance(modus_operandi);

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
#if defined(ENABLE_CRASH_HANDLER)
  setupCrashReporter();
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
#ifdef Q_OS_WIN
  // Clicking the tray icon deactivates the app on Windows, so isActiveWindow() is never true here.
  const bool hideable = !isHidden() && !isMinimized();
#else
  const bool hideable = !isHidden() && !isMinimized() && isActiveWindow();
#endif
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
    stream_buffer = 262144;
    global_conf.saveStreamBufferSize(stream_buffer);
  }
  return stream_buffer;
}

void MainWindow::setupUiSettings() {
  restoreGeometry(local_conf.windowGeomentry());
  // pre-size so restoreState() fits now; Qt drops its deferred state 150 ms after show
  if (isMaximized()) {
#if (QT_VERSION >= QT_VERSION_CHECK(5, 14, 0))
    resize(screen()->availableGeometry().size());
#else
    resize(QGuiApplication::primaryScreen()->availableGeometry().size());
#endif
  }
  restoreState(local_conf.windowState());

  connect(ui->splitter, &QSplitter::splitterMoved, this, [=](int pos, int index) {
    Q_UNUSED(pos)
    Q_UNUSED(index)
    QList<int> list;
    list.append(ui->splitter->sizes().at(0));
    list.append(ui->splitter->sizes().at(1));
    list.append(ui->splitter->sizes().at(2));
    local_conf.saveSplitterSizes(list);
  });

  auto splitter_sizes = local_conf.splitterSizes();
  if (splitter_sizes.size() >= 3) {
    ui->splitter->setSizes(splitter_sizes);
  }
}

void MainWindow::closeEvent(QCloseEvent *event) {
#ifdef Q_OS_MACOS
  // Native Mac idiom for a media player: the red button / Cmd-W hides the window and playback keeps going; only Cmd-Q (requestQuit) really quits.
  if (!quitting) {
    hide();
    event->ignore();
    return;
  }
#else
  if (!quitting && trayicon != nullptr && global_conf.trayIconEnabled() && global_conf.minimizeToTray()) {
    hide();
    event->ignore();
    return;
  }
#endif
  // remember what was playing (or paused) so the next start can pick it up again
  if (!player->isStopped() && !progress_path.isEmpty()) {
    local_conf.saveResumeTrackPath(progress_path);
    local_conf.saveResumeTrackSeconds(progress_seconds);
  } else {
    local_conf.saveResumeTrackPath(QString());
    local_conf.saveResumeTrackSeconds(0);
  }
  if (modus_operandi.get() != ModusOperandi::MODUS_MPD || global_conf.mpdStopPlayerOnClose()) {
    player->stop();
  }
#ifdef ENABLE_GAPLESS
  replay_gain->cancelScan();
#endif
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
#ifdef Q_OS_MACOS
  // quitOnLastWindowClosed is off on macOS (see main.cpp) so closing windows no longer ends the event loop — quit explicitly.
  qApp->quit();
#endif
}

#ifdef Q_OS_MACOS
void MainWindow::onAppActivated() {
  // Dock click while window is hidden: restore it. Also fires on Cmd-Tab — harmless because the window is then already visible.
  if (isHidden()) {
    setWindowState(windowState() & ~Qt::WindowMinimized);
    show();
    raise();
    activateWindow();
  }
}
#endif

void MainWindow::setupOrderButtons() {
  // Two toggle buttons: neither pressed = play the playlist in order and loop (the default),
  // "random" = shuffle, "no loop" = play through once and stop. Pressing a pressed button again goes back to the default.
  ui->orderRandomButton->setIcon(Icons::get(Icons::Icon::OrderRandom));
  ui->orderRandomButton->setToolTip(tr("Shuffle"));
  ui->orderNoLoopButton->setIcon(Icons::get(Icons::Icon::OrderNoLoop));
  ui->orderNoLoopButton->setToolTip(tr("Normal"));
  order_group = new QButtonGroup(this);
  order_group->setExclusive(false);
  order_group->addButton(ui->orderRandomButton, static_cast<int>(Playlist::Playlist::Random));
  order_group->addButton(ui->orderNoLoopButton, static_cast<int>(Playlist::Playlist::SequentialNoLoop));
  for (QAbstractButton *b : order_group->buttons()) {
    b->setCheckable(true);
  }
  for (QToolButton *b : { ui->orderRandomButton, ui->orderNoLoopButton }) {
    b->setIconSize(QSize(24, 24));
    b->setToolButtonStyle(Qt::ToolButtonIconOnly);
  }
  connect(playlists, &PlaylistsUi::Controller::selected, this, [=](const std::shared_ptr<Playlist::Playlist> playlist) {
    showPlaylistOrder(playlist);
  });
  connect(order_group, &QButtonGroup::idClicked, this, [=](int id) {
    auto current_playlist = playlists->playlistByTrackUid(dispatch->state().selectedTrack());
    if (current_playlist == nullptr) {
      return;
    }
    const bool now_on = order_group->button(id)->isChecked();
    const auto order = now_on ? static_cast<Playlist::Playlist::PlaylistRandom>(id) : Playlist::Playlist::Sequential;
    const bool was_repeat_one = dispatch->repeatOne();
    current_playlist->setRandom(order);
    playlists->on_playlistChanged(current_playlist);
    showPlaylistOrder(current_playlist);
#if defined(MPRIS_ENABLE)
    if (mpris) {
      mpris->on_shuffleChanged(order == Playlist::Playlist::Random);
    }
#endif
#ifdef ENABLE_MPD_SUPPORT
    if (mpd_order != nullptr) {
      mpd_order->onOrderChanged();
    }
#endif
    applyRepeatOneChange(was_repeat_one);
  });
#if defined(MPRIS_ENABLE)
  if (mpris) {
    mpris->on_shuffleChanged(global_conf.playbackOrder() == "random");
  }
#endif
}

void MainWindow::setupBottomBar() {
  // the library dropdown and its settings live in the main menu now; the widgets stay (hidden)
  // because the library tree is driven through them
  ui->comboBoxLibraries->hide();
  ui->toolButtonLibraries->hide();

  const QList<QToolButton *> buttons = { ui->toolButtonLibrarySort, ui->orderNoLoopButton, ui->orderRandomButton };
  for (QToolButton *button : buttons) {
    button->setIconSize(QSize(16, 16));
  }

  // The status bar has three columns: the library sort button on the left, the playback text in the middle and
  // the order buttons on the right. The left and right columns get the same width, so the text is always centered.
  auto *left = new QWidget(this);
  auto *left_layout = new QHBoxLayout(left);
  left_layout->setContentsMargins(0, 0, 0, 0);
  left_layout->addWidget(ui->toolButtonLibrarySort);
  left_layout->addStretch(1);

  // middle column: technical info | ReplayGain (the bar only shows while both are there)
  status_separator = new QLabel(QStringLiteral("|"), this);
  status_separator->hide();
  auto *center = new QWidget(this);
  auto *center_layout = new QHBoxLayout(center);
  center_layout->setContentsMargins(0, 0, 0, 0);
  center_layout->addWidget(status_label);
  center_layout->addWidget(status_separator);
  status_label->installEventFilter(this);
#ifdef ENABLE_GAPLESS
  center_layout->addWidget(status_label_replaygain);
  status_label_replaygain->installEventFilter(this);
#endif

  auto *right = new QWidget(this);
  auto *right_layout = new QHBoxLayout(right);
  right_layout->setContentsMargins(0, 0, 0, 0);
  right_layout->addStretch(1);
  right_layout->addWidget(ui->orderNoLoopButton);
  right_layout->addWidget(ui->orderRandomButton);

  left->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  right->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);

  auto *bar = new QWidget(this);
  auto *bar_layout = new QHBoxLayout(bar);
  bar_layout->setContentsMargins(8, 0, 8, 0);
  bar_layout->addWidget(left, 1);
  bar_layout->addWidget(center, 0);
  bar_layout->addWidget(right, 1);
  ui->statusbar->addWidget(bar, 1);

  // keep everything a little way off the window border
  ui->centralwidget->layout()->setContentsMargins(8, 6, 8, 4);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
#ifdef ENABLE_GAPLESS
  const bool toggled = event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent;
  if (toggled && (watched == status_label || watched == status_label_replaygain)) {
    status_separator->setVisible(!status_label->isHidden() && !status_label_replaygain->isHidden());
  }
#endif
  return QMainWindow::eventFilter(watched, event);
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

void MainWindow::showSelectedWaveform() {
  auto selected_playlist = playlists->playlistByTrackUid(dispatch->state().selectedTrack());
  if (selected_playlist != nullptr) {
    player->previewWaveform(selected_playlist->trackBy(dispatch->state().selectedTrack()));
  }
}

void MainWindow::setupPlayPauseButton() {
  // one button for Play and Pause: Pause takes Play's place while a track is playing
  ui->pauseButton->hide();
  // the progress bar and the time only show while a track is loaded; the stretch keeps the buttons on the right
  ui->horizontalLayout->setStretchFactor(ui->seekBar, 1);
  ui->horizontalLayout->insertStretch(1, 0);
  ui->seekBar->hide();
  ui->timeLabel->hide();
  connect(player, &Playback::Controller::started, this, [=]() {
    ui->playButton->hide();
    ui->pauseButton->show();
    ui->seekBar->show();
    ui->timeLabel->show();
  });
  // while stopped the bar shows the selected track's waveform, and only when there is one
  connect(player, &Playback::Controller::stopped, ui->seekBar, &QWidget::hide);
  connect(player, &Playback::Controller::stopped, this, &MainWindow::showSelectedWaveform);
  connect(ui->seekBar, &Playback::Seekbar::peaksChanged, this, [=](bool present) {
    if (player->isStopped()) {
      ui->seekBar->setVisible(present);
    }
  });
  connect(player, &Playback::Controller::stopped, ui->timeLabel, &QLabel::hide);
  const auto show_play = [=]() {
    ui->pauseButton->hide();
    ui->playButton->show();
  };
  connect(player, &Playback::Controller::paused, this, show_play);
  connect(player, &Playback::Controller::stopped, this, show_play);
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
      QTimer::singleShot(300, this, [=]() {
        player->seek(seconds);
      });
    }
    resume_path.clear();
  });
}

void MainWindow::showPlaylistOrder(const std::shared_ptr<Playlist::Playlist> &playlist) {
  if (playlist == nullptr || order_group == nullptr) {
    return;
  }
  auto order = playlist->random();
  if (order == Playlist::Playlist::None) {
    // no explicit order on this playlist: show the saved default order
    const QString name = global_conf.playbackOrder();
    if (name == "random") {
      order = Playlist::Playlist::Random;
    } else if (name == "sequential (no loop)") {
      order = Playlist::Playlist::SequentialNoLoop;
    } else {
      order = Playlist::Playlist::Sequential;
    }
  }
  ui->orderRandomButton->setChecked(order == Playlist::Playlist::Random);
  ui->orderNoLoopButton->setChecked(order == Playlist::Playlist::SequentialNoLoop);
}

void MainWindow::applyRepeatOneChange(bool was_repeat_one) {
  const bool repeat_one = dispatch->repeatOne();
  if (repeat_one == was_repeat_one) {
    return;
  }
  if (repeat_one) {
    dispatch->on_repeatOneEnabled();
  } else {
    dispatch->on_repeatOneDisabled();
  }
#ifdef ENABLE_MPD_SUPPORT
  if (mpd_order != nullptr && modus_operandi.get() == ModusOperandi::MODUS_MPD) {
    mpd_order->updateByTrackUid(player->currentTrack().uid());
  }
#endif
}

#if defined(MPRIS_ENABLE)
void MainWindow::setupMpris() {
  mpris = new Mpris(player, global_conf, this);
  connect(mpris, &Mpris::quit, this, &MainWindow::requestQuit);
  connect(mpris, &Mpris::shuffleChanged, this, [=](bool val) {
    global_conf.savePlaybackOrder(val ? "random" : "sequential");
    global_conf.sync();
    showPlaylistOrder(playlists->playlistByTrackUid(dispatch->state().selectedTrack()));
  });
}
#endif

#ifdef Q_OS_MACOS
void MainWindow::setupMacMediaControls() {
  mac_media = new MacMediaControls(player, this);
}

void MainWindow::setupMacDockMenu() {
  mac_dock = new MacDockMenu(player, this);
}

void MainWindow::setupMacDockIcon() {
  mac_dock_icon = new MacDockIcon(global_conf, this);
  connect(player, &Playback::Controller::started, mac_dock_icon, &MacDockIcon::start);
  connect(player, &Playback::Controller::paused, mac_dock_icon, &MacDockIcon::pause);
  connect(player, &Playback::Controller::stopped, mac_dock_icon, &MacDockIcon::stop);
}
#endif

#ifdef SMTC_ENABLE
void MainWindow::setupWindowsMediaControls() {
  win_media = new WindowsMediaControls(player, this, this);
}
#endif

#ifdef Q_OS_WIN
void MainWindow::setupWindowsTaskbar() {
  win_taskbar = new WindowsTaskbar(player, this, this);
  connect(static_cast<MusikApplication *>(qApp), &MusikApplication::paletteChanged, win_taskbar, &WindowsTaskbar::refresh);
}
#endif

QAction *MainWindow::createToggleAction(const QString &text, Icons::Icon icon, QToolButton *button) {
  auto *action = new QAction(Icons::get(icon), text, this);
  action->setCheckable(true);
  action->setIconVisibleInMenu(false);
  button->setDefaultAction(action);
  button->setToolButtonStyle(Qt::ToolButtonIconOnly);
  return action;
}

void MainWindow::setupFollowCursorButton() {
  follow_cursor_action = createToggleAction(tr("Playback follows cursor"), Icons::Icon::FollowCursor, ui->followCursorButton);
  ui->followCursorButton->hide();
  follow_cursor_action->setChecked(global_conf.playbackFollowCursor());
  connect(follow_cursor_action, &QAction::toggled, this, [=](bool on) {
    global_conf.savePlaybackFollowCursor(on);
    global_conf.sync();
  });
}

void MainWindow::setupStopAfterCurrentButton() {
  stop_after_current_action = new QAction(tr("Stop after current track"), this);
  stop_after_current_action->setCheckable(true);
  connect(stop_after_current_action, &QAction::toggled, dispatch, &Playback::Dispatch::setStopAfterCurrent);
  // right-click on Stop offers "stop after current track"; Stop looks pressed while it is on
  ui->stopButton->setToolTip(tr("Stop") + QStringLiteral("\n") + tr("Right-click: stop after current track"));
  ui->stopButton->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(ui->stopButton, &QWidget::customContextMenuRequested, this, [=](const QPoint &pos) {
    QMenu menu;
    menu.addAction(stop_after_current_action);
    menu.exec(ui->stopButton->mapToGlobal(pos));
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
#ifdef ENABLE_MPD_SUPPORT
    if (mpd_order != nullptr && modus_operandi.get() == ModusOperandi::MODUS_MPD) {
      mpd_order->updateByTrackUid(player->currentTrack().uid());
    }
#endif
  });
}

void MainWindow::setupControlsToolBar() {
  controls_toolbar = new QToolBar(this);
  controls_toolbar->setObjectName("controlsToolBar");
  controls_toolbar->setFloatable(false);
  controls_toolbar->setAllowedAreas(Qt::TopToolBarArea | Qt::BottomToolBarArea);
  controls_toolbar->setMovable(local_conf.toolbarMovable());
  controls_toolbar->addWidget(ui->topControls);
  addToolBar(Qt::TopToolBarArea, controls_toolbar);
#ifdef Q_OS_MACOS
  setUnifiedTitleAndToolBarOnMac(true);
#endif

  lock_toolbar_action = new QAction(tr("Lock toolbar"), this);
  lock_toolbar_action->setCheckable(true);
  lock_toolbar_action->setChecked(!local_conf.toolbarMovable());
  connect(lock_toolbar_action, &QAction::toggled, this, [this](bool locked) {
    controls_toolbar->setMovable(!locked);
    local_conf.saveToolbarMovable(!locked);
    local_conf.sync();
  });
}

QMenu *MainWindow::createPopupMenu() {
  return nullptr;
}

void MainWindow::setupDockWidgets() {
  setDockNestingEnabled(true);

  cover_widget = new CoverArt::Widget(this);
  cover_dock = new QDockWidget(tr("Album cover"), this);
  cover_dock->setObjectName("coverArtDock");
  cover_dock->setWidget(cover_widget);
  addDockWidget(Qt::RightDockWidgetArea, cover_dock);

  lyrics_widget = new Lyrics::Widget(global_conf, this);
  lyrics_dock = new QDockWidget(tr("Lyrics"), this);
  lyrics_dock->setObjectName("lyricsDock");
  lyrics_dock->setWidget(lyrics_widget);
  addDockWidget(Qt::RightDockWidgetArea, lyrics_dock);

  splitDockWidget(cover_dock, lyrics_dock, Qt::Vertical);

  // first run: hidden; later, restoreState() restores visibility
  cover_dock->hide();
  lyrics_dock->hide();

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

  connect(player, &Playback::Controller::started, lyrics_widget, &Lyrics::Widget::setTrack);
  connect(player, &Playback::Controller::trackChanged, lyrics_widget, &Lyrics::Widget::setTrack);
  connect(player, &Playback::Controller::stopped, lyrics_widget, &Lyrics::Widget::clear);

  connect(cover_widget, &CoverArt::Widget::trackInfoRequested, this, &MainWindow::openTrackInfo);
  connect(lyrics_widget, &Lyrics::Widget::trackInfoRequested, this, &MainWindow::openTrackInfo);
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

  main_menu = new MainMenu(ui->menuButton, global_conf, local_conf, modus_operandi);
  main_menu->setViewActions({ cover_dock->toggleViewAction(), lyrics_dock->toggleViewAction(), lock_toolbar_action });
  main_menu->setPlaybackActions({ stop_after_current_action });
  main_menu->setLibraryControls(ui->comboBoxLibraries, ui->toolButtonLibraries);
  connect(main_menu, &MainMenu::exit, this, &MainWindow::requestQuit);
  connect(main_menu, &MainMenu::openSettings, this, &MainWindow::openSettings);
}

void MainWindow::openSettings() {
  SettingsDialog dlg(global_conf, local_conf, shortcuts, this);
  connect(&dlg, &SettingsDialog::trayIconToggled, this, &MainWindow::setupTrayIcon);
  connect(&dlg, &SettingsDialog::waveformToggled, player, &Playback::Controller::setWaveformEnabled);
  connect(&dlg, &SettingsDialog::colorSchemeChanged, static_cast<MusikApplication *>(qApp), &MusikApplication::applyColorScheme);
#ifdef ENABLE_GAPLESS
  connect(&dlg, &SettingsDialog::crossfadeChanged, this, &MainWindow::applyCrossfade);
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
    dispatch->state().resetFolowedCursor();
    showSelectedWaveform();
#ifdef ENABLE_MPD_SUPPORT
    if (mpd_order != nullptr) {
      mpd_order->onTrackSelected(track);
    }
#endif
  });

  connect(playlist, &PlaylistUi::Controller::cursorRestored, this, [=](const Track &track) {
    dispatch->state().setSelected(track.uid());
    dispatch->state().setFollowedCursor();
    showSelectedWaveform();
  });

  connect(player, &Playback::Controller::started, dispatch, &Playback::Dispatch::on_started);
  connect(player, &Playback::Controller::stopped, dispatch, &Playback::Dispatch::on_stopped);
  connect(playlist, &PlaylistUi::Controller::changed, dispatch, &Playback::Dispatch::on_playlistContentChanged);
  connect(playlists, &PlaylistsUi::Controller::removed, dispatch, &Playback::Dispatch::on_playlistContentChanged);

  connect(player, &Playback::Controller::prevRequested, dispatch, &Playback::Dispatch::on_prevRequested);
  connect(player, &Playback::Controller::nextRequested, dispatch, &Playback::Dispatch::on_nextRequested);
  connect(player, &Playback::Controller::trackFinished, dispatch, &Playback::Dispatch::on_trackFinished);
  connect(player, &Playback::Controller::aboutToFinish, dispatch, &Playback::Dispatch::on_aboutToFinish);
  connect(dispatch, &Playback::Dispatch::prepareNext, player, &Playback::Controller::prepareNextTrack);
  connect(player, &Playback::Controller::startRequested, dispatch, &Playback::Dispatch::on_startRequested);
  connect(player, &Playback::Controller::trackChangedQuery, dispatch, &Playback::Dispatch::on_trackChangedQuery);
  connect(dispatch, &Playback::Dispatch::trackChangedQueryComplete, player, &Playback::Controller::trackChangedQueryComplete);
  connect(dispatch, &Playback::Dispatch::play, player, &Playback::Controller::play);
  connect(dispatch, &Playback::Dispatch::stop, player, &Playback::Controller::stop);
  connect(dispatch, &Playback::Dispatch::unloadPlaylistView, playlist, &PlaylistUi::Controller::on_unload);

  connect(playlists, &PlaylistsUi::Controller::doubleclicked, dispatch, &Playback::Dispatch::on_startFromPlaylistRequested);

  connect(dispatch, &Playback::Dispatch::noTrackToStart, this, [=]() {
    autoplay_created_playlist = library->createPlaylistFromSelection();
  });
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
  connect(player, &Playback::Controller::streamFill, status_label, &StatusBarLabel::on_streamBufferFill);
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
  ui->statusbar->addWidget(new QWidget(this), 1);
  status_label_update = new QLabel(this);
  status_label_update->setTextFormat(Qt::RichText);
  status_label_update->setTextInteractionFlags(Qt::TextBrowserInteraction);
  status_label_update->setOpenExternalLinks(true);
  status_label_update->hide();
  ui->statusbar->addWidget(status_label_update, 0);
  ui->statusbar->addWidget(new QWidget(this), 1);
#endif

#ifdef ENABLE_GAPLESS
  status_label_replaygain = new QLabel(this);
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

#if defined(ENABLE_CRASH_HANDLER)
void MainWindow::setupCrashReporter() {
  const QString path = QString::fromStdString(musik::crash_log_path());
  if (path.isEmpty()) {
    return;
  }
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return;
  }
  const CrashEntry entry = lastCrash(QString::fromUtf8(file.readAll()));
  file.close();

  if (!entry.valid || entry.id == local_conf.lastReportedCrash()) {
    return;
  }

  const QString consent = local_conf.crashReportConsent();
  if (consent == QStringLiteral("disabled")) {
    return;
  }

  if (consent == QStringLiteral("enabled")) {
    crash_sender = new FeedbackSender(this);
    const QString id = entry.id;
    connect(crash_sender, &FeedbackSender::finished, this, [this, id](bool ok, const QString &) {
      if (ok) {
        local_conf.saveLastReportedCrash(id);
        local_conf.sync();
      }
    });
    crash_sender->submit(entry.text, QStringLiteral("auto-crash-report"), SysInfo::get().join(" | "));
    return;
  }

  QTimer::singleShot(0, this, [this, entry]() {
    auto *form = new FeedbackForm(local_conf, this);
    form->setAttribute(Qt::WA_DeleteOnClose);
    form->setCrashReport(entry.text, entry.id);
    form->exec();
  });
}
#endif

void MainWindow::setupShortcuts() {
  shortcuts = new Shortcuts(global_conf, local_conf, this);

  connect(shortcuts, &Shortcuts::quit, this, &MainWindow::requestQuit);
  connect(shortcuts, &Shortcuts::focusLibrary, this, [=]() {
    ui->treeView->setFocus(Qt::ShortcutFocusReason);
  });
  connect(shortcuts, &Shortcuts::focusPlaylists, this, [=]() {
    ui->listView->setFocus(Qt::ShortcutFocusReason);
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
  // Ctrl+F: open the filter of the pane that has the focus (the playlists pane has none)
  connect(shortcuts, &Shortcuts::filterActivePane, this, [=]() {
    QWidget *focused = QApplication::focusWidget();
    if (focused != nullptr && ui->listView->isAncestorOf(focused)) {
      return;
    }
    if (focused != nullptr && (focused == ui->treeView || ui->treeView->isAncestorOf(focused) || focused == ui->comboBoxLibraries)) {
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
    setWindowTitle(Text::elide(track.shortText(), kWindowTitleTrackLimit));
  });
  connect(player, &Playback::Controller::stopped, this, [=]() {
    setWindowTitle(app_name);
  });
}

void MainWindow::setupPlaybackLog() {
  playback_log = new PlaybackLogUi::Controller(local_conf, global_conf, this);
  connect(main_menu, &MainMenu::openPlaybackLog, playback_log, &PlaybackLogUi::Controller::showWindow);
  connect(player, &Playback::Controller::started, playback_log, &PlaybackLogUi::Controller::append);
  connect(player, &Playback::Controller::trackChanged, playback_log, &PlaybackLogUi::Controller::append);

  connect(playback_log, &PlaybackLogUi::Controller::jumpToTrack, this, [=](quint64 track_uid) {
    auto plst = playlists->playlistByTrackUid(track_uid);
    if (plst != nullptr) {
      playlists->on_jumpTo(plst);
      playlist->on_scrollTo(plst->trackBy(track_uid));
    }
  });

  connect(shortcuts, &Shortcuts::openPlabackLog, playback_log, &PlaybackLogUi::Controller::showWindow);
  connect(status_label, &StatusBarLabel::showPlaybackLog, playback_log, &PlaybackLogUi::Controller::showWindow);
  connect(player, &Playback::Controller::monotonicPlaybackTimerIncrement, playback_log, &PlaybackLogUi::Controller::on_monotonicPlaybackTimeIncrement);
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
  replay_gain->setScanWorker(QCoreApplication::applicationFilePath(),
                             {ReplayGain::scanWorkerFlag()});

  player->setReplayGainResolver([this](const Track &t) { return replay_gain->gainDbFor(t); });
  connect(replay_gain, &ReplayGain::Manager::gainsChanged, this, [this]() {
    player->refreshReplayGain();
    updateReplayGainStatus();
  });
  connect(replay_gain, &ReplayGain::Manager::settingsChanged, this,
          &MainWindow::updateReplayGainStatus);

  connect(player, &Playback::Controller::started, this, [this](const Track &track) {
    playing_track = track;
    updateReplayGainStatus();
  });
  connect(player, &Playback::Controller::stopped, this, [this]() {
    playing_track = Track();
    updateReplayGainStatus();
  });

  connect(replay_gain, &ReplayGain::Manager::progress, this, [this](int done, int total, const QString &) {
    if (rg_task == 0) {
      rg_task = tasks->begin(tr("ReplayGain scan"), true);
    }
    tasks->setProgress(rg_task, QFileInfo(replay_gain->progressPath()).fileName(), done, total);
  });
  connect(replay_gain, &ReplayGain::Manager::scanFinished, this, [this]() {
    tasks->end(rg_task);
    rg_task = 0;
  });
  connect(tasks, &BackgroundTasks::activated, this, [this](quint64 id) {
    if (id == rg_task) {
      openReplayGainDialog();
    }
  });

  rg_status_menu = new ReplayGainUi::StatusMenu(*replay_gain, global_conf, this);
  connect(rg_status_menu, &ReplayGainUi::StatusMenu::openDialog, this,
          &MainWindow::openReplayGainDialog);
  connect(status_label_replaygain, &QLabel::customContextMenuRequested, this,
          [this](const QPoint &pos) {
            rg_status_menu->popup(status_label_replaygain->mapToGlobal(pos));
          });

  connect(shortcuts, &Shortcuts::openReplayGain, this, &MainWindow::openReplayGainDialog);
  connect(main_menu, &MainMenu::openReplayGain, shortcuts, &Shortcuts::openReplayGain);

  connect(&modus_operandi, &ModusOperandi::changed, this, &MainWindow::updateReplayGainStatus);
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
  const bool available = modus_operandi.get() == ModusOperandi::MODUS_LOCALFS;
  status_label_replaygain->setVisible(available && playing_track.isValid()); // nothing to show while stopped
  if (available) {
    status_label_replaygain->setText(replay_gain->statusText(playing_track));
  }
}

void MainWindow::openReplayGainDialog() {
  QString reason;
  const bool applies = modus_operandi.get() == ModusOperandi::MODUS_LOCALFS;
  if (modus_operandi.get() == ModusOperandi::MODUS_MPD) {
    reason = tr("Gains are not applied in mpd mode — mpd has its own replay_gain setting. "
                "Analysing and tagging still work.");
  }

  if (!rg_dialog) {
    rg_dialog = new ReplayGainUi::ReplayGainDialog(*replay_gain, global_conf, applies, reason);
    rg_dialog->setAttribute(Qt::WA_DeleteOnClose);
    rg_dialog->setModal(false);
    rg_dialog->setWindowIcon(windowIcon());
  }
  rg_dialog->setPlaylistTracks(playlist->currentTracks());
  rg_dialog->setSelectedTracks(playlist->selectedTracks());
  rg_dialog->setLibraryPaths(local_conf.libraryPaths());
  rg_dialog->show();
  rg_dialog->raise();
  rg_dialog->activateWindow();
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

#ifdef ENABLE_MPD_SUPPORT
void MainWindow::setupMpdOrder() {
  mpd_order = new Playback::Mpd::PlaybackOrder(global_conf, modus_operandi.mpd_client, playlists, dispatch, this);
  connect(player, &Playback::Controller::started, mpd_order, &Playback::Mpd::PlaybackOrder::updateByTrack);
}
#endif

void MainWindow::preloadPlaylist(const QStringList &args) {
  if (modus_operandi.get() != ModusOperandi::MODUS_LOCALFS) {
    return;
  }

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

#ifdef Q_OS_MACOS
void MainWindow::setupMacMenuBar() {
  mac_menubar = new MacMenuBar(this, global_conf, local_conf, shortcuts, player, modus_operandi, sort_menu,
                               cover_dock->toggleViewAction(), lyrics_dock->toggleViewAction(), lock_toolbar_action, follow_cursor_action, stop_after_current_action);
}
#endif
