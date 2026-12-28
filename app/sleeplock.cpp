#include "sleeplock.h"

#if defined(MUSIK_ENABLE_DBUS)
  #include <QDBusConnection>
  #include <QDBusMessage>
  #include <QDBusReply>
  #include <QDBusObjectPath>
  #include <QVariant>
#else
  #include <QStringList>
  #include <QApplication>
#endif


SleepLock::SleepLock(QObject *parent) : QObject(parent)
#if !defined(MUSIK_ENABLE_DBUS)
  , proc(parent)
#endif
{
#if !defined(MUSIK_ENABLE_DBUS)
  proc.setProgram("systemd-inhibit");
  QStringList args;
  args << "--what=sleep:idle";
  args << QString("--who=%1").arg(qApp->applicationName());
  args << "--mode=block";
  args << "--why=playing music";
  args << "cat";
  proc.setArguments(args);
#endif
}

void SleepLock::activate(bool state) {
#if defined(MUSIK_ENABLE_DBUS)
  if (state) {
    if (inhibit_handle.isEmpty()) {
      QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.portal.Inhibit"),
        QStringLiteral("Inhibit"));
      msg << QString()
          << uint(12) // suspend | idle
          << QVariantMap{ { QStringLiteral("reason"), QStringLiteral("playing music") } };
      QDBusReply<QDBusObjectPath> reply = QDBusConnection::sessionBus().call(msg);
      if (reply.isValid()) {
        inhibit_handle = reply.value().path();
      }
    }
  } else {
    if (!inhibit_handle.isEmpty()) {
      QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        inhibit_handle,
        QStringLiteral("org.freedesktop.portal.Request"),
        QStringLiteral("Close"));
      QDBusConnection::sessionBus().call(msg);
      inhibit_handle.clear();
    }
  }
#else
  try {
    if (state) {
      if (proc.state() == QProcess::NotRunning) {
        proc.start();
      }
    } else {
      proc.kill();
    }
  } catch (...) {
  }
#endif
}
