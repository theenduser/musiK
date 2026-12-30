#include "mainmenu.h"
#include "about_ui/aboutdialog.h"
#include "icons.h"

#include <QDebug>
#include <QMenu>
#include <QAction>

MainMenu::MainMenu(QToolButton *btn, Config::Global &global_c, Config::Local &local_c) : QObject(btn), button(btn), global_conf(global_c), local_conf(local_c) {
  connect(button, &QToolButton::clicked, this, &MainMenu::on_open);
}

void MainMenu::setViewActions(const QList<QAction *> &actions) {
  view_actions = actions;
}

void MainMenu::on_open() {
  QMenu menu;

  QAction settings(Icons::get(Icons::Icon::Settings), tr("Settings"));
  QAction equalizer(Icons::get(Icons::Icon::Equalizer), tr("Equalizer"));
  QAction replaygain(Icons::get(Icons::Icon::VolumeHigh), tr("ReplayGain"));
  QAction lpog(Icons::get(Icons::Icon::PlaybackLog), tr("Playback log"));
  QAction about(Icons::get(Icons::Icon::About), tr("About musiK"));
  QAction quit(Icons::get(Icons::Icon::Quit), tr("Quit"));

  connect(&settings, &QAction::triggered, this, &MainMenu::openSettings);
  connect(&about, &QAction::triggered, [=]() {
    AboutDialog(global_conf, local_conf).exec();
  });
  connect(&quit, &QAction::triggered, this, &MainMenu::exit);
  connect(&lpog, &QAction::triggered, this, &MainMenu::openPlaybackLog);
#ifdef ENABLE_GAPLESS
  connect(&equalizer, &QAction::triggered, this, &MainMenu::openEqualizer);
  connect(&replaygain, &QAction::triggered, this, &MainMenu::openReplayGain);
#endif

  menu.addAction(&settings);
#ifdef ENABLE_GAPLESS
  menu.addAction(&equalizer);
  menu.addAction(&replaygain);
#endif
  if (!view_actions.isEmpty()) {
    menu.addSeparator();
    for (auto *action : std::as_const(view_actions)) {
      menu.addAction(action);
    }
  }
  menu.addSeparator();
  menu.addAction(&lpog);
  menu.addAction(&about);
  menu.addSeparator();
  menu.addAction(&quit);

  int menu_width = menu.sizeHint().width();
  int x = button->width() - menu_width;
  int y = button->height();
  QPoint pos(button->mapToGlobal(QPoint(x, y)));

  button->setDown(true); // keep the button looking pressed while its menu is open
  menu.exec(pos);
  button->setDown(false);
}
