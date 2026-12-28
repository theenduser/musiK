#include "directory_ui/directorysortmenu.h"

#include "icons.h"

#include <QMenu>
#include <QAction>

namespace DirectoryUi {
  SortMenu::SortMenu(QToolButton *butn) : QObject(butn), button(butn) {
    connect(button, &QToolButton::clicked, this, &SortMenu::on_open);
  }

  void SortMenu::on_open() {
    QMenu menu;
    connect(&menu, &QMenu::triggered, this, [=](QAction *action) {
      emit triggered(action->data().toString());
    });

    QAction by_name(Icons::get(Icons::Icon::SortAscending), tr("Name (A to Z)"));
    by_name.setData("Default");
    menu.addAction(&by_name);

    QAction date_newest(Icons::get(Icons::Icon::SortDescending), tr("Date modified, newest first"));
    date_newest.setData("-Date");
    menu.addAction(&date_newest);

    // the button sits in the status bar: open the menu above it, aligned to its left edge
    QPoint pos(button->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
    button->setDown(true); // keep the button looking pressed while its menu is open
    menu.exec(pos);
    button->setDown(false);
  }
}
