#ifndef SHUTDOWNLOCK_H
#define SHUTDOWNLOCK_H

#include <QObject>
#include <QString>

#if !defined(MUSIK_ENABLE_DBUS)
  #include <QProcess>
#endif


class SleepLock : public QObject {
  Q_OBJECT
public:
  explicit SleepLock(QObject *parent = nullptr);

public slots:
  void activate(bool state);

private:
#if defined(MUSIK_ENABLE_DBUS)
  QString inhibit_handle;
#else
  QProcess proc;
#endif
};

#endif // SHUTDOWNLOCK_H
