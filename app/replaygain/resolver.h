#ifndef REPLAYGAIN_RESOLVER_H
#define REPLAYGAIN_RESOLVER_H

#include "replaygain/gain.h"
#include "track.h"

#include <QCache>
#include <QString>

namespace ReplayGain {
  enum class Source { None, Tags, Cue };

  struct Resolved {
    Gain gain;
    Source source = Source::None;
  };

  class Resolver {
  public:
    void setSettings(const Settings &s);
    Settings settings() const { return settings_; }

    Resolved resolve(const Track &track);
    Gain gainFor(const Track &track) { return resolve(track).gain; }
    double gainDbFor(const Track &track);

  private:
    static QString keyFor(const Track &track);

    Settings settings_;
    // bounded: a library can hold more tracks than we are willing to remember
    QCache<QString, Resolved> cache{4096};
  };
}

#endif // REPLAYGAIN_RESOLVER_H
