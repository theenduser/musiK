#ifndef STATUSBARLABEL_H
#define STATUSBARLABEL_H

#include "track.h"

#include <QObject>
#include <QLabel>
#include <QStatusBar>
#include <QPoint>

class StatusBarLabel : public QLabel {
  Q_OBJECT
public:
  explicit StatusBarLabel(QWidget *parent = nullptr);

  QSize minimumSizeHint() const override;

  // The selected track, while nothing plays.
  void showTrack(const Track &track);

public slots:
  void on_playerStopped();
  void on_playerStarted(const Track &track);
  void on_playerPaused(const Track &track);
  void on_streamFailed(const QString &station, const QString &message);
  void on_progress(const Track &track, int current_seconds);

signals:
  void doubleclicked();
  void showPlaybackLog();

protected:
  void mouseDoubleClickEvent(QMouseEvent *event) override;
  void paintEvent(QPaintEvent *event) override;

private slots:
  void on_contextMenu(const QPoint &pos);

private:
  void showText(const QString &text);
  QString trackInfo(const Track &t) const;

  QString _state;
  QString _failure; // why the last station didn't play, until the next track starts
  quint16 _bits_per_sample = 0;
  QString trackTitle() const;
};

#endif // STATUSBARLABEL_H
