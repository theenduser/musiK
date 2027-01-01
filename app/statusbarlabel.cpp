#include "statusbarlabel.h"

#include <QDebug>
#include <QRegularExpression>
#include <QMenu>
#include <QAction>
#include <QClipboard>
#include <QApplication>
#include <QDesktopServices>
#include <QPainter>
#include <QStyle>

StatusBarLabel::StatusBarLabel(QWidget *parent) : QLabel(parent) {
  setAlignment(Qt::AlignCenter);
  on_playerStopped();
  setContextMenuPolicy(Qt::CustomContextMenu);
  connect(this, &QLabel::customContextMenuRequested, this, &StatusBarLabel::on_contextMenu);
}

void StatusBarLabel::on_playerStopped() {
  _state = tr("Stopped");
  showText(_failure); // nothing to say while nothing plays, unless a station just failed
}

void StatusBarLabel::on_streamFailed(const QString &station, const QString &message) {
  _failure = tr("Couldn't play %1: %2").arg(station, message);
  showText(_failure);
}

void StatusBarLabel::on_playerStarted(const Track &track) {
  _state.clear(); // playing is the default and needs no label
  _failure.clear();
  _bits_per_sample = track.isStream() ? 0 : Track::audioPropertiesOf(track.path()).bits_per_sample;
  auto t = _state + trackInfo(track);
  showText(t);
}

void StatusBarLabel::on_playerPaused(const Track &track) {
  _state.clear();
  auto t = _state + trackInfo(track);
  showText(t);
}

void StatusBarLabel::on_progress(const Track &track, int current_seconds) {
  Q_UNUSED(current_seconds)
  showText(_state + trackInfo(track));
}

void StatusBarLabel::showTrack(const Track &track) {
  if (!track.isValid()) {
    showText(QString());
    return;
  }
  _bits_per_sample = track.isStream() ? 0 : Track::audioPropertiesOf(track.path()).bits_per_sample;
  const QString state = _state;
  _state.clear(); // no "Stopped:" in front, this is just what the track is
  showText(trackInfo(track));
  _state = state;
}

QSize StatusBarLabel::minimumSizeHint() const {
  return QSize(qMin(fontMetrics().averageCharWidth() * 16, sizeHint().width()), QLabel::minimumSizeHint().height());
}

void StatusBarLabel::showText(const QString &text) {
  setText(text);
  setToolTip(text);
  setVisible(!text.isEmpty()); // an empty label would only take up room
}

void StatusBarLabel::paintEvent(QPaintEvent *event) {
  Q_UNUSED(event)
  QPainter painter(this);
  const auto rect = contentsRect();
  style()->drawItemText(&painter, rect, alignment(), palette(), isEnabled(),
                        fontMetrics().elidedText(text(), Qt::ElideRight, rect.width()), foregroundRole());
}

void StatusBarLabel::mouseDoubleClickEvent(QMouseEvent *event) {
  Q_UNUSED(event)
  emit doubleclicked();
  QLabel::mouseDoubleClickEvent(event);
}

void StatusBarLabel::on_contextMenu(const QPoint &pos) {
  QMenu menu;
  QAction copy_name(tr("Copy"));
  connect(&copy_name, &QAction::triggered, this, [=]() {
     qApp->clipboard()->setText(trackTitle());
  });
  QAction show_log(tr("Show playback log"));
  connect(&show_log, &QAction::triggered, this, &StatusBarLabel::showPlaybackLog);
  QAction jump_to(tr("Jump to playing track"));
  connect(&jump_to, &QAction::triggered, this, &StatusBarLabel::doubleclicked);
  QAction search(tr("Search on web"));
  connect(&search, &QAction::triggered, this, [=]() {
    auto term = QString("https://duckduckgo.com/?q=%1").arg(QString(QUrl::toPercentEncoding(trackTitle())));
    QDesktopServices::openUrl(QUrl(term));
  });

  menu.addAction(&jump_to);
  menu.addSeparator();
  menu.addAction(&copy_name);
  menu.addAction(&search);
  menu.addAction(&show_log);
  menu.exec(mapToGlobal(pos));
}

QString StatusBarLabel::trackInfo(const Track &t) const {
  return (_state.isEmpty() ? QString() : QStringLiteral(": ")) + t.formattedAudioInfo(_bits_per_sample);
}

QString StatusBarLabel::trackTitle() const {
  return text().split("|").first().replace(_state + ": ", "");
}
