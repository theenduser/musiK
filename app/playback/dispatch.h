#ifndef DISPATCH_H
#define DISPATCH_H

#include "config/global.h"
#include "playlists_ui/playlistscontroller.h"
#include "playback/playerstate.h"
#include "playback/randomtrail.h"
#include "playback/pendingnext.h"

#include <QObject>

namespace Playback {
  class Dispatch : public QObject {
    Q_OBJECT
  public:
    explicit Dispatch(Config::Global &conf, PlaylistsUi::Controller *playlists_ui);
    PlayerState &state();
    void playAfterRemoval(const std::shared_ptr<Playlist::Playlist> &plst, const QVector<Track> &gone);

  signals:
    void play(const Track &track);
    void stop();
    void unloadPlaylistView();
    void trackChangedQueryComplete(const Track &track);
    void prepareNext(const Track &track);
    void noTrackToStart();
    void consumeRequested(const std::shared_ptr<Playlist::Playlist> &playlist, const Track &track);
    void stopAfterCurrentChanged(bool on);

  public slots:
    void on_nextRequested(bool no_progress = false);
    void on_trackFinished();
    void setStopAfterCurrent(bool on);
    void on_aboutToFinish();
    void on_prevRequested();
    void on_startRequested();
    void on_startFromPlaylistRequested(const std::shared_ptr<Playlist::Playlist> plst);
    void on_trackChangedQuery(const QString &track_path, const QString &playlist_name_hint);
    void on_started(const Track &t);
    void on_progress(const Track &t, int seconds);
    void on_stopped();
    void on_playlistContentChanged();

  private:
    bool isRandomMode(const std::shared_ptr<Playlist::Playlist> &plst) const;
    void playTrack(const Track &t);
    void replayTrack(const Track &t);
    void consume(quint64 uid);
    Track computeNextTrack(bool &ok, bool &should_stop) const;

    Config::Global &global_conf;
    PlayerState player_state;
    PlaylistsUi::Controller *playlists;
    RandomTrail random_trail;
    PendingNext pending_next;
    int consecutive_skips = 0;
    int playing_seconds = 0; // how far the playing track has got
    quint64 about_to_finish_uid = 0; // playing track whose aboutToFinish was already received
    bool pending_random_mode = false; // random-mode flag captured when the pending pick was pre-committed
    bool stop_after_current = false;
    quint64 resume_uid = 0; // track to start when play is pressed after stop-after-current
    quint64 resume_selected_uid = 0; // selection at that moment; a changed selection wins
  };
}

#endif // DISPATCH_H
