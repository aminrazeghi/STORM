#include "ReadSTL.h"

#include "Logger.h"
#include "VtkViewport.h"
#include "cfdengine/CadOrientation.h"
#include "cfdengine/GeometryConverter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QtMath>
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

namespace {
// A URL from a file dialog: spaces and the like are percent-encoded
QString localPath(const QString &filename) { return filename.startsWith("file:") ? QUrl(filename).toLocalFile() : filename; }

GeometryConverter::StepOptions stepOptions(const QVariantMap &options) { return GeometryConverter::stepOptions(options); }
} // namespace

bool ReadSTL::isStep(const QString &filename) const {
  return stepSupported() && GeometryConverter::isStep(localPath(filename));
}

void ReadSTL::read(VtkViewport *viewport, const QString &filename, const QVariantMap &options) {
  if (!viewport || filename.isEmpty())
    return;

  const QString filePath = localPath(filename);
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
  GeometryConverter::StepOptions step = stepOptions(options);
  if (GeometryConverter::isStep(filePath)) {
    // Turned as it is read where its program's up is not z (SolidWorks, Inventor: y)
    const CadOrientation::Origin origin = CadOrientation::detect(filePath);
    if (CadOrientation::validAxis(origin.up) && origin.up != QLatin1String("+z")) {
      step.rotation = CadOrientation::turnToZ(origin.up);
      Logger::info(tr("%1 came from %2, whose up is %3: it is turned so it is up here too.")
                       .arg(source, origin.software, CadOrientation::describe(origin.up).section(QLatin1Char(' '), 0, 0)));
    }
  }
  if (GeometryConverter::isStep(filePath))
    Logger::info(tr("Converting %1 to STL, deviation %2, angle %3°…")
                     .arg(source,
                          step.linearDeflection > 0 ? tr("%1 mm").arg(step.linearDeflection * 1000)
                                                    : tr("%1% of its size").arg(step.relativeDeflection * 100),
                          QString::number(qRadiansToDegrees(step.angularDeflection), 'g', 3)));
  else
    Logger::info(tr("Converting %1 to STL…").arg(source));
  ++m_converting;
  emit convertingChanged();

  QPointer<ReadSTL> self(this);
  QPointer<VtkViewport> view(viewport);
  std::thread([self, view, filePath, stl, source, name, step] {
    const GeometryConverter::Result result = GeometryConverter::toStl(filePath, stl, step);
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
