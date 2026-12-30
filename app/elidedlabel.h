#ifndef ELIDEDLABEL_H
#define ELIDEDLABEL_H

#include <QLabel>
#include <QPainter>
#include <QStyle>

// A one-line label that cuts long text with "..." instead of widening the window.
class ElidedLabel : public QLabel {
public:
  explicit ElidedLabel(QWidget *parent = nullptr) : QLabel(parent) {
    setAlignment(Qt::AlignCenter);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  }

  QSize minimumSizeHint() const override {
    return QSize(0, QLabel::minimumSizeHint().height());
  }

protected:
  void paintEvent(QPaintEvent *) override {
    QPainter painter(this);
    const QRect rect = contentsRect();
    style()->drawItemText(&painter, rect, alignment(), palette(), isEnabled(),
                          fontMetrics().elidedText(text(), Qt::ElideRight, rect.width()), foregroundRole());
  }
};

#endif // ELIDEDLABEL_H
