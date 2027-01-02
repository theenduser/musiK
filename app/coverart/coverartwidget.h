#ifndef COVERART_WIDGET_H
#define COVERART_WIDGET_H

#include "track.h"

#include <QLabel>
#include <QPixmap>
#include <QPointer>
#include <QString>

namespace CoverArt {
  class Widget : public QLabel {
    Q_OBJECT
  public:
    explicit Widget(QWidget *parent = nullptr);

    // Keep the cover's top and bottom edges level with `anchor` (a panel next to the dock). The cover must sit in a parent with a layout.
    void alignTopWith(QWidget *anchor);

    // False while the track has no cover (nothing selected, or none found).
    bool hasCover() const;

  public slots:
    void setTrack(const Track &track);
    void clear();

  signals:
    void trackInfoRequested(const Track &track);
    void coverChanged();

  protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

  private slots:
    void showContextMenu(const QPoint &pos);
    void onSearchStarted(const QString &artist, const QString &album);
    void onCoverDownloaded(const QString &artist, const QString &album, const QString &path);
    void onSearchFinished(const QString &artist, const QString &album);

  private:
    void render();
    void align();
    void render_cover();
    bool isCurrent(const QString &artist, const QString &album) const;

    QPixmap source;
    QPointer<QWidget> _anchor;
    Track _track;
    QString _cover_path;
  };
}

#endif // COVERART_WIDGET_H
