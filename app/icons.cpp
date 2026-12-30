#include "icons.h"

#include <QString>

namespace {
  // standard freedesktop icon names: the desktop's icon theme draws all of them
  QString themeName(Icons::Icon icon) {
    switch (icon) {
      case Icons::Icon::Play:          return QStringLiteral("media-playback-start");
      case Icons::Icon::Pause:         return QStringLiteral("media-playback-pause");
      case Icons::Icon::Stop:          return QStringLiteral("media-playback-stop");
      case Icons::Icon::Next:          return QStringLiteral("media-skip-forward");
      case Icons::Icon::Prev:          return QStringLiteral("media-skip-backward");
      case Icons::Icon::VolumeMuted:   return QStringLiteral("audio-volume-muted");
      case Icons::Icon::VolumeLow:     return QStringLiteral("audio-volume-low");
      case Icons::Icon::VolumeMedium:  return QStringLiteral("audio-volume-medium");
      case Icons::Icon::VolumeHigh:    return QStringLiteral("audio-volume-high");
      case Icons::Icon::Headphones:    return QStringLiteral("audio-headphones");
      case Icons::Icon::Settings:      return QStringLiteral("configure");
      case Icons::Icon::Menu:          return QStringLiteral("application-menu");
      case Icons::Icon::Sort:          return QStringLiteral("view-sort");
      case Icons::Icon::Trash:         return QStringLiteral("edit-delete");
      case Icons::Icon::Folder:        return QStringLiteral("folder");
      case Icons::Icon::FolderReveal:  return QStringLiteral("document-open-folder");
      case Icons::Icon::Reload:        return QStringLiteral("view-refresh");
      case Icons::Icon::Save:          return QStringLiteral("document-save");
      case Icons::Icon::Info:          return QStringLiteral("dialog-information");
      case Icons::Icon::Details:       return QStringLiteral("documentinfo");
      case Icons::Icon::About:         return QStringLiteral("help-about");
      case Icons::Icon::Cancel:        return QStringLiteral("dialog-cancel");
      case Icons::Icon::Copy:          return QStringLiteral("edit-copy");
      case Icons::Icon::Edit:          return QStringLiteral("document-edit");
      case Icons::Icon::OpenFile:      return QStringLiteral("document-open");
      case Icons::Icon::NewPlaylist:   return QStringLiteral("document-new");
      case Icons::Icon::AddToPlaylist: return QStringLiteral("media-playlist-append");
      case Icons::Icon::MoveToPlaylist:return QStringLiteral("transform-move");
      case Icons::Icon::Spinner:       return QStringLiteral("process-working");
      case Icons::Icon::Radio:         return QStringLiteral("audio-radio");
      case Icons::Icon::DynamicRange:  return QStringLiteral("view-statistics");
      case Icons::Icon::OrderRandom:   return QStringLiteral("media-playlist-shuffle");
      case Icons::Icon::OrderNoLoop:   return QStringLiteral("media-playlist-normal");
      case Icons::Icon::SortAscending: return QStringLiteral("view-sort-ascending");
      case Icons::Icon::SortDescending:return QStringLiteral("view-sort-descending");
      case Icons::Icon::Equalizer:     return QStringLiteral("view-media-equalizer");
      case Icons::Icon::PlaybackLog:   return QStringLiteral("view-history");
      case Icons::Icon::Quit:          return QStringLiteral("application-exit");
    }
    return QString();
  }
}

namespace Icons {
  QIcon get(Icon icon) {
    if (icon == Icon::Radio) {
      return QIcon(QStringLiteral(":/app/resources/icons/radio.svg"));
    }
    return QIcon::fromTheme(themeName(icon));
  }

  QPixmap pixmap(Icon icon, const QSize &size, QIcon::Mode mode) {
    return get(icon).pixmap(size, mode);
  }
}
