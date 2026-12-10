#include "GeometryConverter.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>

#include <array>
#include <cmath>
#include <vector>

namespace GeometryConverter {

namespace {

QString suffix(const QString &path) { return QFileInfo(path).suffix().toLower(); }

using Point = std::array<double, 3>;

} // namespace

bool convertible(const QString &path) {
  const QString ext = suffix(path);
  return ext == QLatin1String("obj") || isStep(path);
}

bool isStep(const QString &path) {
  const QString ext = suffix(path);
  return ext == QLatin1String("step") || ext == QLatin1String("stp");
}

bool stepSupported() {
#ifdef STORM_HAS_OCCT
  return true;
#else
  return false;
#endif
}

Result toStl(const QString &source, const QString &stl, const StepOptions &options) {
  if (isStep(source))
    return stepToStl(source, stl, options);
  if (suffix(source) == QLatin1String("obj"))
    return objToStl(source, stl);
  Result result;
  result.error = QObject::tr("%1 is neither an OBJ nor a STEP file.").arg(QFileInfo(source).fileName());
  return result;
}

QString partName(const QString &wanted, QStringList &taken, const QString &fallback) {
  QString name = wanted.trimmed();
  name.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_]+")), QStringLiteral("_"));
  name.remove(QRegularExpression(QStringLiteral("^_+|_+$")));
  if (name.isEmpty())
    name = fallback;
  if (name.at(0).isDigit())
    name.prepend(QStringLiteral("part_"));
  QString unique = name;
  for (int n = 2; taken.contains(unique); ++n)
    unique = QStringLiteral("%1_%2").arg(name).arg(n);
  taken << unique;
  return unique;
}

// Writes triangles grouped by part as an ASCII STL, a solid of each name
namespace detail {
bool writeStl(const QString &path, const QStringList &names, const std::vector<std::vector<std::array<Point, 3>>> &parts,
              QString &error) {
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    error = QObject::tr("Cannot write %1: %2").arg(path, file.errorString());
    return false;
  }
  QTextStream out(&file);
  out.setRealNumberPrecision(9);
  // OpenCASCADE's tessellation leaves noise such as -2.1e-46 where a coordinate is 0:
  // below the smallest float, which VTK's STL reader rejects, refusing the whole file
  const auto clean = [](double x) { return std::abs(x) < 1e-30 ? 0.0 : x; };
  for (size_t p = 0; p < parts.size(); ++p) {
    out << "solid " << names[int(p)] << '\n';
    for (const auto &tri : parts[p]) {
      // A triangle two of whose corners are written as one point has no area, and its edges
      // count as open or non-manifold to OpenFOAM's checks and to stlClosure (seen where
      // OpenCASCADE's tessellation meets a filleted corner), so it is left out
      QString corners[3];
      for (int i = 0; i < 3; ++i)
        corners[i] = QStringLiteral("%1 %2 %3")
                         .arg(QString::number(clean(tri[i][0]), 'g', 9), QString::number(clean(tri[i][1]), 'g', 9),
                              QString::number(clean(tri[i][2]), 'g', 9));
      if (corners[0] == corners[1] || corners[1] == corners[2] || corners[0] == corners[2])
        continue;
      const Point &a = tri[0], &b = tri[1], &c = tri[2];
      const Point u{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
      Point n{u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
      const double length = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
      if (length > 0)
        for (double &x : n)
          x /= length;
      out << "  facet normal " << clean(n[0]) << ' ' << clean(n[1]) << ' ' << clean(n[2]) << "\n    outer loop\n";
      for (const QString &corner : corners)
        out << "      vertex " << corner << '\n';
      out << "    endloop\n  endfacet\n";
    }
    out << "endsolid " << names[int(p)] << '\n';
  }
  out.flush();
  if (!file.commit()) {
    error = QObject::tr("Cannot write %1: %2").arg(path, file.errorString());
    return false;
  }
  return true;
}
} // namespace detail

Result objToStl(const QString &source, const QString &stl) {
  Result result;
  QFile file(source);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    result.error = QObject::tr("Cannot read %1: %2").arg(source, file.errorString());
    return result;
  }
  std::vector<Point> vertices;
  // Parts by name, in the order they first have a face
  QStringList wanted;
  std::vector<std::vector<std::array<Point, 3>>> parts;
  QString current;
  int skipped = 0;
  int partIndex = -1;
  const auto choosePart = [&](const QString &name) {
    current = name;
    partIndex = -1;
  };
  QTextStream in(&file);
  int lineNumber = 0;
  while (!in.atEnd()) {
    // Whitespace of any kind as one space: far quicker than splitting by a pattern, which
    // took most of motorBike's 4.5 s
    const QString line = in.readLine().simplified();
    ++lineNumber;
    if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
      continue;
    const QStringList words = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    const QString &key = words.first();
    if (key == QLatin1String("v")) {
      if (words.size() < 4) {
        result.error = QObject::tr("%1, line %2: a vertex needs three coordinates.").arg(QFileInfo(source).fileName()).arg(lineNumber);
        return result;
      }
      vertices.push_back({words[1].toDouble(), words[2].toDouble(), words[3].toDouble()});
    } else if (key == QLatin1String("o") || key == QLatin1String("g")) {
      choosePart(words.mid(1).join(QLatin1Char('_')));
    } else if (key == QLatin1String("f")) {
      std::vector<Point> corners;
      for (int i = 1; i < words.size(); ++i) {
        bool ok = false;
        long long index = words[i].section(QLatin1Char('/'), 0, 0).toLongLong(&ok);
        // Negative indices count back from the latest vertex
        if (ok && index < 0)
          index += qint64(vertices.size()) + 1;
        if (!ok || index < 1 || index > qint64(vertices.size())) {
          result.error = QObject::tr("%1, line %2: a face names a vertex that does not exist.")
                             .arg(QFileInfo(source).fileName()).arg(lineNumber);
          return result;
        }
        corners.push_back(vertices[size_t(index - 1)]);
      }
      if (corners.size() < 3) {
        ++skipped;
        continue;
      }
      if (partIndex < 0) {
        const qsizetype found = wanted.indexOf(current);
        if (found >= 0) {
          partIndex = int(found);
        } else {
          wanted << current;
          parts.emplace_back();
          partIndex = int(parts.size()) - 1;
        }
      }
      // A polygon as a fan from its first corner
      for (size_t i = 1; i + 1 < corners.size(); ++i)
        parts[size_t(partIndex)].push_back({corners[0], corners[i], corners[i + 1]});
    }
  }
  if (parts.empty()) {
    result.error = QObject::tr("%1 has no faces.").arg(QFileInfo(source).fileName());
    return result;
  }
  if (skipped > 0)
    result.warnings << QObject::tr("%n face(s) with fewer than three corners were left out.", "", skipped);

  // Faces before any group or object take the file's name
  QStringList none;
  const QString fallback = partName(QFileInfo(source).completeBaseName(), none);
  QStringList taken;
  for (const QString &name : std::as_const(wanted))
    result.parts << partName(name, taken, fallback);
  for (const auto &part : parts)
    result.triangles += qint64(part.size());
  if (!detail::writeStl(stl, result.parts, parts, result.error))
    result.parts.clear();
  return result;
}

std::mutex &stepExchangeMutex() {
  static std::mutex mutex;
  return mutex;
}

StepOptions stepOptions(const QVariantMap &options) {
  StepOptions step;
  const double deviation = options.value(QStringLiteral("deviation")).toDouble();
  if (deviation > 0) {
    if (options.value(QStringLiteral("deviationUnit")).toString() == QLatin1String("mm"))
      step.linearDeflection = deviation * 0.001;
    else
      step.relativeDeflection = deviation / 100;
  }
  const double angle = options.value(QStringLiteral("angle")).toDouble();
  if (angle > 0)
    step.angularDeflection = angle * 3.14159265358979323846 / 180;
  return step;
}

#ifndef STORM_HAS_OCCT
Result stepToStl(const QString &source, const QString &, const StepOptions &) {
  Result result;
  result.error = QObject::tr("This build of STORM cannot read STEP files (%1): it was built without OpenCASCADE.")
                     .arg(QFileInfo(source).fileName());
  return result;
}
Result fluidToStl(const QString &source, const QStringList &, const QString &stl, const StepOptions &options, const QString &) {
  return stepToStl(source, stl, options);
}
StepBodies listStepBodies(const QString &source) {
  StepBodies result;
  result.error = QObject::tr("This build of STORM cannot read STEP files (%1): it was built without OpenCASCADE.")
                     .arg(QFileInfo(source).fileName());
  return result;
}
QString extractStepBodies(const QString &source, const QString &, const QList<int> &, const QString &) {
  return QObject::tr("This build of STORM cannot read STEP files (%1): it was built without OpenCASCADE.").arg(QFileInfo(source).fileName());
}
QString extractStepBodiesApart(const QString &source, const QList<QPair<int, QPair<QString, QString>>> &) {
  return QObject::tr("This build of STORM cannot read STEP files (%1): it was built without OpenCASCADE.").arg(QFileInfo(source).fileName());
}
QString turnStep(const QString &source, const QString &, const CadOrientation::Rotation &) {
  return QObject::tr("This build of STORM cannot read STEP files (%1): it was built without OpenCASCADE.").arg(QFileInfo(source).fileName());
}
StepBodiesEdit editStepBodies(const QString &source, const QString &, const QList<int> &, const QList<int> &, const QString &) {
  StepBodiesEdit result;
  result.error = QObject::tr("This build of STORM cannot read STEP files (%1): it was built without OpenCASCADE.")
                     .arg(QFileInfo(source).fileName());
  return result;
}
StepSplit splitStep(const QString &source, const QString &, const PlaneSplit::Plane &, const QString &,
                    const std::array<double, 3> *) {
  StepSplit result;
  result.error = QObject::tr("This build of STORM cannot read STEP files (%1): it was built without OpenCASCADE.")
                     .arg(QFileInfo(source).fileName());
  return result;
}
#endif

} // namespace GeometryConverter
