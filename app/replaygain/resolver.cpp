#include "replaygain/resolver.h"

#include "replaygain/tags.h"

namespace ReplayGain {
  void Resolver::setSettings(const Settings &s) {
    settings_ = s;
  }

  QString Resolver::keyFor(const Track &track) {
    return track.path() + QLatin1Char('#') + QString::number(track.begin());
  }

  Resolved Resolver::resolve(const Track &track) {
    if (track.isStream() || track.path().isEmpty()) {
      return Resolved();
    }

    const QString key = keyFor(track);
    if (const Resolved *cached = cache.object(key)) {
      return *cached;
    }

    Resolved r;
    r.gain = track.replayGain();
    if (r.gain.isValid()) {
      r.source = Source::Cue;
    }
    if (!r.gain.isValid() && !track.isCue()) {
      // A cue container's tags describe the whole file, not one slice.
      r.gain = readTags(track.path());
      if (r.gain.isValid()) {
        r.source = Source::Tags;
      }
    }

    cache.insert(key, new Resolved(r));
    return r;
  }

  double Resolver::gainDbFor(const Track &track) {
    if (settings_.mode == Mode::Off) {
      return 0.0;
    }
    return effectiveGainDb(gainFor(track), settings_);
  }
}
