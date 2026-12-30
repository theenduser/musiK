#include "taskbarprogress.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QVariantMap>

TaskbarProgress::TaskbarProgress(QObject *parent) :
    QObject(parent), uri(QStringLiteral("application://") + QGuiApplication::desktopFileName() + QStringLiteral(".desktop")) {
}

void TaskbarProgress::setPosition(int seconds, quint32 duration_ms) {
  if (duration_ms == 0) { // a stream: nothing to measure
    hide();
    return;
  }
  const int percent = qBound(0, static_cast<int>(seconds * 100000LL / duration_ms), 100);
  if (percent != last_percent) { // at most 100 messages per track
    last_percent = percent;
    send(true, percent / 100.0);
  }
}

void TaskbarProgress::hide() {
  if (last_percent >= 0) {
    last_percent = -1;
    send(false, 0);
  }
}

void TaskbarProgress::send(bool visible, double fraction) {
  QVariantMap properties;
  properties.insert(QStringLiteral("progress-visible"), visible);
  properties.insert(QStringLiteral("progress"), fraction);
  auto message = QDBusMessage::createSignal(QStringLiteral("/"), QStringLiteral("com.canonical.Unity.LauncherEntry"), QStringLiteral("Update"));
  message << uri << properties;
  QDBusConnection::sessionBus().send(message);
}
