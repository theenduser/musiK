#ifndef REPLAYGAIN_TAGS_H
#define REPLAYGAIN_TAGS_H

#include "replaygain/gain.h"

#include <QString>
#include <tpropertymap.h>

namespace ReplayGain {
  Gain fromProperties(const TagLib::PropertyMap &props, bool opus);

  Gain readTags(const QString &path);
}

#endif // REPLAYGAIN_TAGS_H
