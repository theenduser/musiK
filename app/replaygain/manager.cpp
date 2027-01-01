#include "replaygain/manager.h"

namespace ReplayGain {
  namespace {
    const char kModeTrack[] = "track";
    const char kModeAlbum[] = "album";

    QString appliedName(Applied applied) {
      switch (applied) {
        case Applied::Track: return QStringLiteral("Track");
        case Applied::Album: return QStringLiteral("Album");
        case Applied::Fallback: break;
      }
      return QStringLiteral("Fallback");
    }

    Mode modeFromToken(const QString &token) {
      if (token == QLatin1String(kModeTrack)) {
        return Mode::Track;
      }
      if (token == QLatin1String(kModeAlbum)) {
        return Mode::Album;
      }
      return Mode::Off;
    }

    QString tokenFromMode(Mode mode) {
      switch (mode) {
        case Mode::Track: return kModeTrack;
        case Mode::Album: return kModeAlbum;
        case Mode::Off: break;
      }
      return QString();
    }
  }

  Manager::Manager(Config::Global &global_c, QObject *parent) : QObject(parent), global_conf(global_c) {
    load();
  }

  void Manager::load() {
    settings_.mode = modeFromToken(global_conf.replayGainMode());
    settings_.preamp_db = global_conf.replayGainPreampDb();
    settings_.fallback_db = global_conf.replayGainFallbackDb();
    settings_.prevent_clipping = !global_conf.replayGainAllowClipping();
    settings_.dynamics_pct = std::clamp(global_conf.replayGainDynamicsPct(), 0, 100);
    resolver_.setSettings(settings_);
  }

  void Manager::persist() {
    global_conf.saveReplayGainMode(tokenFromMode(settings_.mode));
    global_conf.saveReplayGainPreampDb(settings_.preamp_db);
    global_conf.saveReplayGainFallbackDb(settings_.fallback_db);
    global_conf.saveReplayGainAllowClipping(!settings_.prevent_clipping);
    global_conf.saveReplayGainDynamicsPct(settings_.dynamics_pct);
  }

  void Manager::setSettings(const Settings &s) {
    settings_ = s;
    resolver_.setSettings(settings_);
    persist();
    emit settingsChanged();
    emit gainsChanged();
  }

  void Manager::reload() {
    load();
    emit settingsChanged();
    emit gainsChanged();
  }

  QString Manager::appliedGainText(const Track &track) {
    if (settings_.mode == Mode::Off || (!track.isStream() && track.path().isEmpty())) {
      return QString();
    }

    const Resolved resolved = resolver_.resolve(track);
    const Applied applied = appliedKind(resolved.gain, settings_);
    const QString db = QString::number(effectiveGainDb(resolved.gain, settings_), 'f', 2);
    QString text = applied == Applied::Fallback
        ? QStringLiteral("ReplayGain: Fallback (%1 dB)").arg(db)
        : QStringLiteral("ReplayGain: %1 %2 dB").arg(appliedName(applied), db);
    // "(tags)" says nothing the line does not already say
    if (resolved.source == Source::Cue) {
      text += QStringLiteral(" (cue)");
    }
    return text;
  }

  QString Manager::statusText(const Track &track) {
    if (settings_.mode == Mode::Off) {
      return QStringLiteral("ReplayGain: Off");
    }
    const QString applied = appliedGainText(track);
    return applied.isEmpty() ? QStringLiteral("ReplayGain: %1").arg(settings_.mode == Mode::Album ? QStringLiteral("Album") : QStringLiteral("Track"))
                             : applied;
  }
}
