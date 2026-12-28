#include "move_to_trash.h"

#include <QFile>
#include <QtGlobal>

bool trashSupported() {
  return true;
}

bool moveToTrash(const QString &absolute_path) {
  return QFile::moveToTrash(absolute_path);
}
