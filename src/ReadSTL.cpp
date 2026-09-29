#include "ReadSTL.h"
#include "VtkViewport.h"

#include <QFileInfo>
#include <QString>

void ReadSTL::read(VtkViewport *viewport, const QString &filename) {
  if (!viewport || filename.isEmpty())
    return;

  QString filePath = filename;
  if (filePath.startsWith("file://"))
    filePath = filePath.mid(7);

  viewport->importStl(QFileInfo(filePath).baseName(), filePath);
}
