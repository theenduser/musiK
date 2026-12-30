#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include "directory_ui/directorycontroller.h"
#include "playlists_ui/playlistscontroller.h"
#include "playlist_ui/playlistcontroller.h"
#include "playback/playbackcontroller.h"
#include "config/local.h"
#include "config/global.h"
#include "playback/dispatch.h"
#include "backgroundtasks.h"
#include "trayicon.h"
#include "volumecontrol.h"
#include "mainmenu.h"
#include "statusbarlabel.h"
#include "elidedlabel.h"
#include "shortcuts.h"
#include "playback_log_ui/playbackloguicontroller.h"
#include "ipc/instance.h"
#include "sleeplock.h"
#include "icons.h"
#ifdef ENABLE_DEVICES_MENU
  #include "audio_device_ui/outputdevicebutton.h"
#endif
#ifdef ENABLE_GAPLESS
  #include "replaygain/manager.h"
#endif
#include "coverart/coverartwidget.h"

#include <QAction>
#include <QHBoxLayout>
#include <QMainWindow>
#include <QMenu>
#include <QButtonGroup>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QTabBar>
#include <QtGlobal>

#if defined(MPRIS_ENABLE)
  #include "dbus/mpris.h"
  #include "dbus/taskbarprogress.h"
#endif





#ifdef ENABLE_GAPLESS
  #include "equalizer_ui/equalizerdialog.h"
  #include "replaygain_ui/replaygaindialog.h"
  #include "replaygain_ui/statusmenu.h"
#endif

#if defined(ENABLE_UPDATE_CHECK)
  #include "update_check/updatechecker.h"
#endif

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QMainWindow {
  Q_OBJECT

public:
  MainWindow(const QStringList &args, IPC::Instance *instance, Config::Local &local_c, Config::Global &global_c, QWidget *parent = nullptr);
  ~MainWindow() override;

public slots:
  void toggleHidden();
  void showWindow();
  void requestQuit();

private:
  Ui::MainWindow *ui = nullptr;
  DirectoryUi::Controller *library = nullptr;
  PlaylistsUi::Controller *playlists = nullptr;
  PlaylistUi::Controller *playlist = nullptr;
  Playback::Controller *player = nullptr;
  Playback::Dispatch *dispatch = nullptr;
  Config::Local &local_conf;
  Config::Global &global_conf;
  BackgroundTasks *tasks = nullptr;
  TrayIcon *trayicon = nullptr;
  MainMenu *main_menu = nullptr;
  StatusBarLabel *status_label = nullptr;
  ElidedLabel *stream_info = nullptr; // station, genre and now playing, where the seek bar sits for files
  QListWidget *stream_log = nullptr; // what the station played, in place of the playlist while a stream is on
  QString stream_log_station;
  bool stream_log_shown = false;
#if defined(ENABLE_UPDATE_CHECK)
  QLabel *status_label_update = nullptr;
  UpdateChecker *update_checker = nullptr;
#endif
#if defined(MPRIS_ENABLE)
  Mpris *mpris = nullptr;
#endif
  Shortcuts *shortcuts = nullptr;
#ifdef ENABLE_GAPLESS
  ReplayGain::Manager *replay_gain = nullptr;
  QLabel *status_label_replaygain = nullptr;
  QLabel *info_separator = nullptr; // the "|" between the audio info and ReplayGain in the bottom bar
  ReplayGainUi::StatusMenu *rg_status_menu = nullptr;
  Track info_track; // what the ReplayGain line is about: the playing track, or the selected one while stopped
  quint64 rg_task = 0;
#endif
  PlaybackLogUi::Controller *playback_log = nullptr;
#ifdef ENABLE_GAPLESS
  EqualizerUi::EqualizerDialog *eq_dialog = nullptr;
  QPointer<ReplayGainUi::ReplayGainDialog> rg_dialog;
#endif
  SleepLock *sleep_lock = nullptr;
  QToolBar *controls_toolbar = nullptr;
  QAction *stop_after_current_action = nullptr;
  QButtonGroup *order_group = nullptr;
  QToolButton *consume_button = nullptr;
  QTabBar *playlist_tabs = nullptr;
  QString progress_path;
  int progress_seconds = 0;
  QString resume_path;
  int resume_seconds = 0;
  bool resume_armed = false;
  QWidget *cover_pane = nullptr;
  QWidget *info_box = nullptr;
  QWidget *order_box = nullptr;
  QBoxLayout *info_layout = nullptr;
  QWidget *bottom_bar = nullptr;
  QWidget *tab_transport = nullptr;
  QBoxLayout *tab_transport_layout = nullptr;
  QBoxLayout *side_transport_layout = nullptr;
  bool side_bar = true;
  CoverArt::Widget *cover_widget = nullptr;
  bool quitting = false;
  bool autoplay_created_playlist = false;
  QMetaObject::Connection preload_conn;
  QTimer *preload_deadline = nullptr;

  int streamBuffer();
  void setupUiSettings();
  void setupOrderButtons();
  void setupResume();
  void setupBottomBar();
  void setupFilters();
  void setupPlayPauseButton();
  void setupStreamLog();
  void showSelectedTrack();
  void showFilter(QLineEdit *edit);
  void showPlaylistOrder(const std::shared_ptr<Playlist::Playlist> &playlist);
  void setupStopAfterCurrentButton();
  void setupControlsToolBar();
  void setupCoverArt();
  void placeInfo();
  void setSideBar(bool on);
  void openTrackInfo(const Track &track);
  void setupTrayIcon();
  void setupPlaybackDispatch();
  void setupStatusBar();
#if defined(ENABLE_UPDATE_CHECK)
  void setupUpdateChecker();
#endif
#if defined(MPRIS_ENABLE)
  void setupMpris();
#endif
  void setupShortcuts();
  void setupMainMenu();
  void openSettings();
  void setupWindowTitle();
  void setupPlaybackLog();
  void setupSleepLock();
#ifdef ENABLE_GAPLESS
  void setupEqualizer();
  void openEqualizerDialog();
  void applyEqForDevice(const QByteArray &device_id);
  void setupReplayGain();
  void openReplayGainDialog();
  void applyCrossfade();
  void updateReplayGainStatus();
#endif

  void preloadPlaylist(const QStringList &args);
  void cancelPreload();

protected:
  void closeEvent(QCloseEvent *event) override;
  QMenu *createPopupMenu() override;
};
#endif // MAINWINDOW_H
