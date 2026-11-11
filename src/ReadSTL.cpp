#include "ReadSTL.h"

#include "Logger.h"
#include "VtkViewport.h"
#include "cfdengine/GeometryConverter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QString>
#include <QUrl>

#include <thread>

ReadSTL::ReadSTL(QObject *parent) : QObject(parent) {}

bool ReadSTL::stepSupported() const { return GeometryConverter::stepSupported(); }

QStringList ReadSTL::nameFilters() const {
  if (stepSupported())
    return {tr("Geometry (*.stl *.STL *.obj *.OBJ *.step *.STEP *.stp *.STP)"), tr("STL (*.stl *.STL)"),
            tr("OBJ (*.obj *.OBJ)"), tr("STEP (*.step *.STEP *.stp *.STP)"), tr("All files (*)")};
  return {tr("Geometry (*.stl *.STL *.obj *.OBJ)"), tr("STL (*.stl *.STL)"), tr("OBJ (*.obj *.OBJ)"), tr("All files (*)")};
}

bool ReadSTL::unitsKnown(const QString &stlPath) const { return m_inMetres.contains(QFileInfo(stlPath).absoluteFilePath()); }

void ReadSTL::read(VtkViewport *viewport, const QString &filename) {
  if (!viewport || filename.isEmpty())
    return;

  // A URL from a file dialog: spaces and the like are percent-encoded
  const QString filePath = filename.startsWith("file:") ? QUrl(filename).toLocalFile() : filename;
  const QString name = QFileInfo(filePath).completeBaseName();
  if (!GeometryConverter::convertible(filePath)) {
    viewport->importStl(name, filePath);
    return;
  }

  // Into a folder of its own, under the name the project will give it
  const QString folder = m_converted.filePath(QString::number(++m_count));
  QDir().mkpath(folder);
  const QString stl = QDir(folder).filePath(name + QStringLiteral(".stl"));
  const QString source = QFileInfo(filePath).fileName();
  Logger::info(tr("Converting %1 to STL…").arg(source));
  ++m_converting;
  emit convertingChanged();

  QPointer<ReadSTL> self(this);
  QPointer<VtkViewport> view(viewport);
  std::thread([self, view, filePath, stl, source, name] {
    const GeometryConverter::Result result = GeometryConverter::toStl(filePath, stl);
    QMetaObject::invokeMethod(QCoreApplication::instance(), [self, view, result, stl, source, name] {
      if (!self)
        return;
      --self->m_converting;
      emit self->convertingChanged();
      for (const QString &warning : result.warnings)
        Logger::warning(QStringLiteral("%1: %2").arg(source, warning));
      if (!result.error.isEmpty()) {
        Logger::error(result.error);
        emit self->conversionFailed(result.error);
        return;
      }
      Logger::info(tr("%1 converted: %n triangle(s)", "", int(result.triangles)).arg(source)
                   + tr(", parts %1").arg(result.parts.join(QStringLiteral(", ")))
                   + (result.inMetres ? tr(", in metres from the file's units") : QString()));
      if (result.inMetres)
        self->m_inMetres.insert(QFileInfo(stl).absoluteFilePath());
      if (view)
        view->importStl(name, stl);
    });
  }).detach();
}
