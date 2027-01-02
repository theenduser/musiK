#include "coverartwidget.h"

#include "coverart/online/downloader.h"
#include "icons.h"

#include <QEvent>
#include <QLayout>
#include <QResizeEvent>
#include <QShowEvent>
#include <QTimer>
#include <QMenu>
#include <QAction>
#include <QDesktopServices>
#include <QUrl>
#include <QFont>
#include <QPalette>

namespace CoverArt {
  Widget::Widget(QWidget *parent) : QLabel(parent) {
    setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    setWordWrap(true);
    setMinimumSize(80, 80);
    // muted, small placeholder text (not the cover pixmap)
    setForegroundRole(QPalette::PlaceholderText);
    QFont f = font();
    if (f.pointSizeF() > 0) {
      f.setPointSizeF(f.pointSizeF() * 0.85);
    }
    setFont(f);
    setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QWidget::customContextMenuRequested, this, &Widget::showContextMenu);
    auto &downloader = Online::Downloader::instance();
    connect(&downloader, &Online::Downloader::searchStarted, this, &Widget::onSearchStarted);
    connect(&downloader, &Online::Downloader::coverAvailable, this, &Widget::onCoverDownloaded);
    connect(&downloader, &Online::Downloader::searchFinished, this, &Widget::onSearchFinished);
    clear();
  }

  void Widget::setTrack(const Track &track) {
    _track = track;
    render_cover();
  }

  bool Widget::isCurrent(const QString &artist, const QString &album) const {
    return _track.isValid() && _track.artist() == artist && _track.album() == album;
  }

  void Widget::onSearchStarted(const QString &artist, const QString &album) {
    if (isCurrent(artist, album) && _cover_path.isEmpty()) {
      setText(tr("Searching cover art..."));
    }
  }

  void Widget::onCoverDownloaded(const QString &artist, const QString &album, const QString &path) {
    Q_UNUSED(path)
    if (isCurrent(artist, album)) {
      render_cover();
    }
  }

  void Widget::onSearchFinished(const QString &artist, const QString &album) {
    if (isCurrent(artist, album)) {
      render_cover();
    }
  }

  void Widget::render_cover() {
    const QString path = _track.artCover();
    QPixmap cover(path);
    if (path.isEmpty() || cover.isNull()) {
      _cover_path.clear();
      source = QPixmap();
      setPixmap(QPixmap()); // drop the previous cover, or it stays on screen under the text
      // request() may not have run yet, so ask rather than assume.
      const bool searching = Online::Downloader::instance().isSearching(_track.artist(), _track.album());
      setText(searching ? tr("Searching cover art...") : tr("No cover art"));
      emit coverChanged();
      return;
    }
    _cover_path = path;
    source = cover;
    render();
    emit coverChanged();
  }

  bool Widget::hasCover() const {
    return !source.isNull();
  }

  void Widget::clear() {
    _track = Track();
    _cover_path.clear();
    source = QPixmap();
    setText(tr("Nothing playing"));
    emit coverChanged();
  }

  void Widget::showContextMenu(const QPoint &pos) {
    if (!_track.isValid()) {
      return;
    }

    QMenu menu(this);

    QAction viewer(tr("Open in external viewer"), &menu);
    viewer.setIcon(Icons::get(Icons::Icon::FolderReveal));
    viewer.setEnabled(!_cover_path.isEmpty());
    connect(&viewer, &QAction::triggered, this, [this]() {
      if (!_cover_path.isEmpty()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(_cover_path));
      }
    });

    QAction info(tr("Track info"), &menu);
    info.setIcon(Icons::get(Icons::Icon::Info));
    connect(&info, &QAction::triggered, this, [this]() {
      emit trackInfoRequested(_track);
    });

    menu.addAction(&viewer);
    menu.addAction(&info);
    menu.exec(mapToGlobal(pos));
  }

  void Widget::alignTopWith(QWidget *anchor) {
    _anchor = anchor;
    // The panels settle after the first show (and whenever the window changes), so follow them.
    anchor->installEventFilter(this);
    if (parentWidget() != nullptr) {
      parentWidget()->installEventFilter(this);
    }
  }

  bool Widget::eventFilter(QObject *watched, QEvent *event) {
    const auto type = event->type();
    if (type == QEvent::Move || type == QEvent::Resize || type == QEvent::Show || type == QEvent::LayoutRequest) {
      QTimer::singleShot(0, this, &Widget::align);
    }
    return QLabel::eventFilter(watched, event);
  }

  void Widget::showEvent(QShowEvent *event) {
    QLabel::showEvent(event);
    // The layout may not have reached its final place yet.
    QTimer::singleShot(0, this, &Widget::align);
  }

  void Widget::align() {
    // The dock spans more than the panels beside it (it starts next to the tab row), so inset the
    // whole cover area until its top and bottom edges meet theirs.
    QWidget *area = parentWidget();
    if (!area || !area->layout()) {
      return;
    }
    int top = 0;
    int bottom = 0;
    if (_anchor && _anchor->window() == window()) {
      top = qMax(0, _anchor->mapTo(window(), QPoint(0, 0)).y() - area->mapTo(window(), QPoint(0, 0)).y());
      bottom = qMax(0, area->mapTo(window(), QPoint(0, area->height())).y()
                       - _anchor->mapTo(window(), QPoint(0, _anchor->height())).y());
    }
    const QMargins margins(0, top, 0, bottom);
    if (area->layout()->contentsMargins() != margins) {
      area->layout()->setContentsMargins(margins);
    }
  }

  void Widget::resizeEvent(QResizeEvent *event) {
    QLabel::resizeEvent(event);
    if (!source.isNull()) {
      render();
    }
  }

  void Widget::render() {
    if (source.isNull()) {
      return;
    }
    setPixmap(source.scaled(contentsRect().size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
  }
}
