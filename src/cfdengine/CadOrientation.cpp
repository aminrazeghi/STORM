#include "CadOrientation.h"

#include <QFile>
#include <QRegularExpression>

#include <cmath>

namespace CadOrientation {

namespace {

// Each program's up, in the order they are tried. Y up: the program's default views put +y
// up (its Top view looks down -y), so its parts are modelled standing on the XZ plane. Z up:
// its Top view looks down -z, as STORM's. Autodesk's Translation Framework, which Fusion 360
// and Inventor (and AutoCAD) export through, names no program, and Fusion's up is a
// preference (Y up or Z up), so neither turns a file: up is left as it is.
struct Program {
  const char *pattern;
  const char *name;
  const char *up;
};
const Program kPrograms[] = {
    // Onshape writes "ONSHAPE BY PTC INC": before Creo, which is PTC's too. Its parts are
    // modelled z up, but its export can write them y up, and the header does not say which
    // (data/cad's tube heat exchanger lies on its side), so it is not turned
    {R"(onshape)", "Onshape", ""},
    {R"(solid\s*works|\bswstep\b)", "SolidWorks", "+y"},
    {R"(autodesk\s+inventor|\binventor\b)", "Autodesk Inventor", "+y"},
    {R"(\bcreo\b|pro\s*/\s*engineer|\bwildfire\b)", "Creo", "+y"},
    {R"(fusion\s*360|\bfusion\b)", "Fusion 360", ""},
    {R"(autodesk\s+translation\s+framework)", "Autodesk (Fusion 360, Inventor, or AutoCAD)", ""},
    {R"(catia|3dexperience)", "CATIA", "+z"},
    {R"(solid\s*edge)", "Solid Edge", "+z"},
    {R"(unigraphics|siemens\s+nx|\bnx\s*\d|^\s*nx\s*$)", "Siemens NX", "+z"},
    {R"(freecad)", "FreeCAD", "+z"},
    {R"(rhino)", "Rhino", "+z"},
    {R"(sketchup)", "SketchUp", "+z"},
    {R"(autocad)", "AutoCAD", "+z"},
    {R"(kicad)", "KiCad", "+z"},
    {R"(open\s*cascade)", "Open CASCADE", "+z"},
};

// The top-level arguments of the first call of `name` in text: quoted strings unquoted (''
// is a quote), lists and other values as written
QStringList arguments(const QString &text, const QString &name) {
  static const QRegularExpression comment(QStringLiteral(R"(/\*.*?\*/)"),
                                          QRegularExpression::DotMatchesEverythingOption);
  QString clean = text;
  clean.remove(comment);
  const QRegularExpression call(QStringLiteral(R"(\b%1\s*\()").arg(name), QRegularExpression::CaseInsensitiveOption);
  const QRegularExpressionMatch match = call.match(clean);
  if (!match.hasMatch())
    return {};
  QStringList found;
  QString current;
  bool quoted = false, isString = false;
  int depth = 0;
  for (qsizetype i = match.capturedEnd(); i < clean.size(); ++i) {
    const QChar c = clean[i];
    if (quoted) {
      if (c == QLatin1Char('\'')) {
        if (i + 1 < clean.size() && clean[i + 1] == QLatin1Char('\'')) {
          current += c;
          ++i;
        } else {
          quoted = false;
        }
      } else {
        current += c;
      }
      continue;
    }
    if (c == QLatin1Char('\'')) {
      quoted = true;
      if (depth == 0 && current.trimmed().isEmpty()) {
        isString = true;
        current.clear();
      } else {
        current += c;
      }
      continue;
    }
    if (c == QLatin1Char('(')) {
      ++depth;
    } else if (c == QLatin1Char(')')) {
      if (depth == 0) {
        found << (isString ? current : current.trimmed());
        return found;
      }
      --depth;
    } else if (c == QLatin1Char(',') && depth == 0) {
      found << (isString ? current : current.trimmed());
      current.clear();
      isString = false;
      continue;
    }
    if (!isString)
      current += c;
  }
  return found;
}

Origin match(const QString &text) {
  Origin origin;
  for (const Program &program : kPrograms) {
    const QRegularExpression pattern(QString::fromLatin1(program.pattern), QRegularExpression::CaseInsensitiveOption);
    if (pattern.match(text).hasMatch()) {
      origin.software = QString::fromUtf8(program.name);
      origin.up = QString::fromLatin1(program.up);
      return origin;
    }
  }
  return origin;
}

} // namespace

Origin fromHeader(const QString &header) {
  // FILE_NAME(name, time_stamp, (author), (organization), preprocessor_version,
  //           originating_system, authorisation)
  const QStringList args = arguments(header, QStringLiteral("FILE_NAME"));
  Origin origin;
  if (args.size() >= 6) {
    origin.preprocessor = args[4];
    origin.originatingSystem = args[5];
  }
  // The program that made the model, before the library that wrote the file for it:
  // FreeCAD's files are written by Open CASCADE's STEP processor, SolidWorks' by SwSTEP
  if (!origin.originatingSystem.trimmed().isEmpty()) {
    const Origin found = match(origin.originatingSystem);
    if (!found.software.isEmpty()) {
      origin.software = found.software;
      origin.up = found.up;
      return origin;
    }
  }
  if (!origin.preprocessor.trimmed().isEmpty()) {
    const Origin found = match(origin.preprocessor);
    origin.software = found.software;
    origin.up = found.up;
  }
  return origin;
}

Origin detect(const QString &stepFile) {
  QFile file(stepFile);
  if (!file.open(QIODevice::ReadOnly))
    return {};
  // The header is at the start; 64 kB is far more than any has
  QString header = QString::fromLatin1(file.read(64 * 1024));
  const qsizetype end = header.indexOf(QLatin1String("ENDSEC"), 0, Qt::CaseInsensitive);
  if (end >= 0)
    header.truncate(end);
  return fromHeader(header);
}

bool validAxis(const QString &axis) { return axes().contains(axis); }

QStringList axes() {
  return {QStringLiteral("+x"), QStringLiteral("-x"), QStringLiteral("+y"), QStringLiteral("-y"), QStringLiteral("+z"),
          QStringLiteral("-z")};
}

Rotation identity() { return {1, 0, 0, 0, 1, 0, 0, 0, 1}; }

Rotation turnToZ(const QString &axis) {
  // Rows are the new x, y, z in terms of the old
  if (axis == QLatin1String("+y")) // a quarter turn about x: (x, y, z) to (x, -z, y)
    return {1, 0, 0, 0, 0, -1, 0, 1, 0};
  if (axis == QLatin1String("-y")) // (x, z, -y)
    return {1, 0, 0, 0, 0, 1, 0, -1, 0};
  if (axis == QLatin1String("+x")) // a quarter turn about y: (-z, y, x)
    return {0, 0, -1, 0, 1, 0, 1, 0, 0};
  if (axis == QLatin1String("-x")) // (z, y, -x)
    return {0, 0, 1, 0, 1, 0, -1, 0, 0};
  if (axis == QLatin1String("-z")) // a half turn about x
    return {1, 0, 0, 0, -1, 0, 0, 0, -1};
  return identity();
}

bool isIdentity(const Rotation &rotation) {
  const Rotation one = identity();
  for (size_t i = 0; i < 9; ++i) {
    if (std::abs(rotation[i] - one[i]) > 1e-12)
      return false;
  }
  return true;
}

Rotation compose(const Rotation &a, const Rotation &b) {
  Rotation product{};
  for (size_t row = 0; row < 3; ++row) {
    for (size_t column = 0; column < 3; ++column) {
      double sum = 0;
      for (size_t k = 0; k < 3; ++k)
        sum += a[row * 3 + k] * b[k * 3 + column];
      product[row * 3 + column] = sum;
    }
  }
  return product;
}

QString upBefore(const Rotation &rotation) {
  // R v = z: v is R's transpose applied to z, its last row
  static const char *names[] = {"x", "y", "z"};
  for (size_t axis = 0; axis < 3; ++axis) {
    const double value = rotation[6 + axis];
    if (std::abs(value) > 0.5)
      return QString::fromLatin1(value > 0 ? "+" : "-") + QString::fromLatin1(names[axis]);
  }
  return QStringLiteral("+z");
}

Rotation quarterTurn(const QString &about, int degrees) {
  const int k = about.trimmed().toLower() == QLatin1String("x") ? 0
                : about.trimmed().toLower() == QLatin1String("y") ? 1
                : about.trimmed().toLower() == QLatin1String("z") ? 2 : -1;
  const int turns = ((degrees % 360) + 360) % 360;
  if (k < 0 || turns % 90 != 0 || turns == 0)
    return identity();
  // cos and sin of a quarter, half, or three quarter turn, exactly
  const int cosine = turns == 180 ? -1 : 0;
  const int sine = turns == 90 ? 1 : turns == 270 ? -1 : 0;
  Rotation r{};
  const int i = (k + 1) % 3, j = (k + 2) % 3;
  r[k * 3 + k] = 1;
  r[i * 3 + i] = cosine;
  r[j * 3 + j] = cosine;
  r[i * 3 + j] = -sine;
  r[j * 3 + i] = sine;
  return r;
}

QString describe(const QString &axis) {
  if (!validAxis(axis))
    return {};
  return (axis.startsWith(QLatin1Char('-')) ? QStringLiteral("−") : QString()) + axis.mid(1).toUpper() + QStringLiteral(" up");
}

} // namespace CadOrientation
