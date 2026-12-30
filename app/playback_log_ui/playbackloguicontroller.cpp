#include "playback_log_ui/playbackloguicontroller.h"
#include "playback_log_ui/playbacklogdialog.h"

namespace PlaybackLogUi {
  Controller::Controller(Config::Global &global_c, QObject *parent) : QObject(parent) {
    int size = 100;
    if (global_c.playbackLogSize() > 0) {
      size = global_c.playbackLogSize();
    }
    model = new PlaybackLogUi::Model(size, this);
  }

  void Controller::append(const Track &t) {
    QString text = t.formattedTitle();
    if (t.isStream()) { // only what the station plays, never the station itself
      text = t.streamMeta().nowPlaying();
      if (text.isEmpty()) {
        return;
      }
    }
    PlaybackLogUi::Item item(t.uid(), text);
    if (model->rowCount() > 0 && model->last().text == item.text && model->last().track_uid == item.track_uid) {
      return;
    }
    model->append(item);
  }

  void Controller::showWindow() {
    PlaybackLogDialog *dlg = new PlaybackLogDialog(model);
    dlg->setModal(false);
    connect(dlg, &PlaybackLogDialog::finished, dlg, &PlaybackLogDialog::deleteLater);
    connect(dlg, &PlaybackLogDialog::jumpToTrack, this, &Controller::jumpToTrack);
    dlg->show();
  }
}
