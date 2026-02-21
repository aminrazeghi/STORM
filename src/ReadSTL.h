#ifndef READSTL_H
#define READSTL_H

#include "VtkViewport.h"
#include <QObject>
#include <string>

class ReadSTL : public QObject {
  Q_OBJECT
public:
  explicit ReadSTL(QObject *parent = nullptr) : QObject(parent) {}
  Q_INVOKABLE void read(VtkViewport *viewport, const QString &filename);
};

#endif
