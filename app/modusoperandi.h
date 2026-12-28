#ifndef MODUSOPERANDI_H
#define MODUSOPERANDI_H

#include "config/local.h"
#include "singleinstanceguard.h"
#include "slidingbanner.h"

#include <QObject>

class ModusOperandi : public QObject, public SingleInstanceGuard<ModusOperandi> {
  Q_OBJECT

public:
  explicit ModusOperandi(Config::Local &local_cfg, SlidingBanner *banner, QObject *parent = nullptr);

  enum ActiveMode {
    MODUS_LOCALFS
  };
  Q_ENUM(ActiveMode)

  ActiveMode get() const;


public slots:
  void set(ActiveMode new_mode);
  void onLibraryPathChange(const QString &path);
  QString onLibraryPathChange(int idx);

signals:
  void changed(ActiveMode new_mode);

private:
  Config::Local &local_config;
  ActiveMode active;
};

#endif // MODUSOPERANDI_H
