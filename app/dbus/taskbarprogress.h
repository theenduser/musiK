#ifndef TASKBARPROGRESS_H
#define TASKBARPROGRESS_H

#include <QObject>
#include <QString>

// Playback progress on the task bar button (Plasma, and other desktops that know the Unity launcher API).
class TaskbarProgress : public QObject {
  Q_OBJECT
public:
  explicit TaskbarProgress(QObject *parent = nullptr);

public slots:
  void setPosition(int seconds, quint32 duration_ms);
  void hide();

private:
  void send(bool visible, double fraction);

  QString uri;
  int last_percent = -1;
};

#endif // TASKBARPROGRESS_H
