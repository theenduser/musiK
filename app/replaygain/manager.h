#ifndef REPLAYGAIN_MANAGER_H
#define REPLAYGAIN_MANAGER_H

#include "config/global.h"
#include "replaygain/resolver.h"
#include "track.h"

#include <QObject>

namespace ReplayGain {
  class Manager : public QObject {
    Q_OBJECT
  public:
    explicit Manager(Config::Global &global_conf, QObject *parent = nullptr);

    Settings settings() const { return settings_; }
    void setSettings(const Settings &s);
    // the Settings dialog saved new values
    void reload();

    Resolver &resolver() { return resolver_; }

    double gainDbFor(const Track &track) { return resolver_.gainDbFor(track); }

    // untranslated "ReplayGain: album -7.25 dB", empty when none applies
    QString appliedGainText(const Track &track);
    // the same, falling back to the bare mode so the status label always has something
    QString statusText(const Track &track);

  signals:
    void settingsChanged();
    void gainsChanged();

  private:
    void load();
    void persist();

    Config::Global &global_conf;
    Resolver resolver_;
    Settings settings_;
  };
}

#endif // REPLAYGAIN_MANAGER_H
