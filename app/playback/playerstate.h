#ifndef PLAYERSTATE_H
#define PLAYERSTATE_H

#include <QtGlobal>

namespace Playback {
  class PlayerState {
  public:
    explicit PlayerState();

    void setSelected(quint64 track_uid);
    void setPlaying(quint64 track_uid);

    quint64 playingTrack() const;
    quint64 selectedTrack() const;

    void resetPlaying();

  private:
    quint64 playing_track_uid = 0;
    quint64 selected_track_uid = 0;
  };
}

#endif // PLAYERSTATE_H
