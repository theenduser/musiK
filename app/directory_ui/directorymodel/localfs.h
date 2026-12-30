#ifndef DIRECTORYDATAMODELLOCAL_H
#define DIRECTORYDATAMODELLOCAL_H

#include <QFileSystemModel>
#include <QHash>
#include <QIcon>
#include <QString>

namespace DirectoryUi {
  namespace DirectoryModel {
    class Localfs : public QFileSystemModel {
      Q_OBJECT

    public:
      explicit Localfs(QObject *parent = nullptr);

      void loadAsync(const QString &path);
      QModelIndex rootIndex() const;
      bool rename(const QModelIndex &index, const QString &name);

      // QAbstractItemModel interface
      int columnCount(const QModelIndex &parent) const;
      // a folder that holds a cover image shows it as its icon
      QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    private:
      static QIcon coverIcon(const QString &dir);

      mutable QHash<QString, QIcon> cover_icons; // also holds the folders without a cover, so each is looked at once
    };
  }
}

#endif // DIRECTORYDATAMODELLOCAL_H
