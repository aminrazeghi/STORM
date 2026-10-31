#include "ReadSTL.h"
#include "VtkViewport.h"

#include <QFileInfo>
#include <QString>
#include <QUrl>

void ReadSTL::read(VtkViewport *viewport, const QString &filename) {
  if (!viewport || filename.isEmpty())
    return;

  // A URL from a file dialog: spaces and the like are percent-encoded
  const QString filePath = filename.startsWith("file:") ? QUrl(filename).toLocalFile() : filename;

  viewport->importStl(QFileInfo(filePath).completeBaseName(), filePath);
}
