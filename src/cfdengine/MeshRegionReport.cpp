#include "MeshRegionReport.h"

#include <QRegularExpression>
#include <QSet>

#include <functional>

namespace {

QStringList lines(const QString &text) { return text.split(QLatin1Char('\n')); }

// The rows of a table that starts with this header, up to the first empty line
QStringList tableRows(const QStringList &all, const QString &header) {
  QStringList rows;
  const int start = all.indexOf(header);
  if (start < 0)
    return rows;
  // The header, then a line of dashes
  for (int at = start + 2; at < all.size() && !all[at].trimmed().isEmpty(); ++at)
    rows << all[at];
  return rows;
}

} // namespace

QMap<QString, int> MeshRegionReport::pointParts(const QString &snappyLog, int *parts) {
  static const QRegularExpression found(
      QStringLiteral(R"(For cellZone (\S+) found point \([^)]*\) in global region (\d+) out of (\d+) regions)"));
  // The lines come again at later stages, counting other things (1204 "regions" while
  // snapping, 4 once a part is removed): the first of each zone is the castellated
  // mesh's, whose parts are those the surfaces enclose
  QMap<QString, int> zones;
  int total = 0;
  for (auto it = found.globalMatch(snappyLog); it.hasNext();) {
    const QRegularExpressionMatch match = it.next();
    if (total == 0)
      total = match.captured(3).toInt();
    if (!zones.contains(match.captured(1)))
      zones.insert(match.captured(1), match.captured(2).toInt());
  }
  if (parts)
    *parts = total;
  return zones;
}

MeshRegionReport MeshRegionReport::parse(const QString &snappyLog, const QString &splitLog, const QVector<MeshRegion> &asked,
                                         const std::function<bool(const QString &)> &regionMeshExists) {
  MeshRegionReport report;
  QMap<QString, QString> types;
  for (const MeshRegion &region : asked)
    types.insert(region.name, region.type);

  // Which part of the castellated mesh each point was in
  const QMap<QString, int> zones = pointParts(snappyLog, &report.parts);
  QMap<int, QStringList> byPart;
  for (auto it = zones.cbegin(); it != zones.cend(); ++it) {
    if (it.key() != QLatin1String("none"))
      byPart[it.value()] << it.key();
  }
  report.reachedParts = QSet<int>(zones.cbegin(), zones.cend()).size();
  for (const QStringList &names : std::as_const(byPart)) {
    if (names.size() > 1)
      report.sharedParts << names;
  }

  // splitMeshRegions: the cells of each region, and its zone, "()" for none
  const QStringList all = lines(splitLog);
  QMap<int, int> cells;
  for (const QString &row : tableRows(all, QStringLiteral("Region\tCells"))) {
    const QStringList columns = row.split(QLatin1Char('\t'), Qt::SkipEmptyParts);
    if (columns.size() == 2)
      cells.insert(columns[0].toInt(), columns[1].toInt());
  }
  QMap<int, QString> names;
  for (const QString &row : tableRows(all, QStringLiteral("Region\tZone\tName"))) {
    const QStringList columns = row.split(QLatin1Char('\t'), Qt::SkipEmptyParts);
    if (columns.size() != 3)
      continue;
    const int index = columns[0].toInt();
    names.insert(index, columns[2]);
    Region region;
    region.name = columns[2];
    region.type = types.value(region.name);
    region.cells = cells.value(index);
    region.assigned = columns[1] != QLatin1String("()");
    report.regions << region;
    report.totalCells += region.cells;
    if (!region.assigned)
      report.unassignedCells += region.cells;
  }
  for (const QString &row : tableRows(all, QStringLiteral("Interface\tRegion\tRegion\tFaces"))) {
    const QStringList columns = row.split(QLatin1Char('\t'), Qt::SkipEmptyParts);
    if (columns.size() != 4)
      continue;
    Interface interface;
    interface.first = names.value(columns[1].toInt());
    interface.second = names.value(columns[2].toInt());
    interface.faces = columns[3].toInt();
    report.interfaces << interface;
  }
  // "For interface between region a and b added patches", then a line per patch
  static const QRegularExpression added(QStringLiteral(R"(^For interface between region (\S+) and (\S+) added patches)"));
  for (int at = 0; at < all.size(); ++at) {
    const QRegularExpressionMatch match = added.match(all[at]);
    if (!match.hasMatch())
      continue;
    QStringList patches;
    for (int next = at + 1; next < all.size() && next <= at + 2; ++next)
      patches << all[next].split(QLatin1Char('\t'), Qt::SkipEmptyParts).value(1).trimmed();
    for (Interface &interface : report.interfaces) {
      if ((interface.first == match.captured(1) && interface.second == match.captured(2)) ||
          (interface.first == match.captured(2) && interface.second == match.captured(1)))
        interface.patches = patches;
    }
  }
  report.complete = !report.regions.isEmpty();

  for (const MeshRegion &region : asked) {
    const auto found = std::find_if(report.regions.cbegin(), report.regions.cend(),
                                    [&region](const Region &split) { return split.name == region.name; });
    if (found == report.regions.cend() || found->cells == 0)
      report.emptyRegions << region.name;
  }
  if (regionMeshExists) {
    for (const Region &region : std::as_const(report.regions)) {
      if (region.cells > 0 && !regionMeshExists(region.name))
        report.missingRegions << region.name;
    }
  }

  // What to tell, worst first
  for (const QStringList &shared : std::as_const(report.sharedParts))
    report.issues << Issue{QStringLiteral("error"),
                           QStringLiteral("The points of %1 are in the same part of the mesh, so they are one region: move one "
                                          "into the space it should be, or remove it.")
                               .arg(shared.join(QStringLiteral(" and ")))};
  for (const QString &name : std::as_const(report.emptyRegions))
    report.issues << Issue{QStringLiteral("error"), QStringLiteral("The region %1 has no cells.").arg(name)};
  for (const QString &name : std::as_const(report.missingRegions))
    report.issues << Issue{QStringLiteral("error"), QStringLiteral("The region %1 has no mesh of its own in constant/%1.").arg(name)};
  if (report.unassignedCells > 0)
    report.issues << Issue{QStringLiteral("warning"),
                           QStringLiteral("%1 cells are in no region (%2): give their part a point of its own.")
                               .arg(report.unassignedCells)
                               .arg([&report] {
                                 QStringList unassigned;
                                 for (const Region &region : std::as_const(report.regions))
                                   if (!region.assigned)
                                     unassigned << region.name;
                                 return unassigned.join(QStringLiteral(", "));
                               }())};
  if (report.parts > report.reachedParts)
    report.issues << Issue{QStringLiteral("warning"),
                           QStringLiteral("%1 of the %2 parts the surfaces enclose had no point and were removed from the mesh.")
                               .arg(report.parts - report.reachedParts)
                               .arg(report.parts)};
  for (const Interface &interface : std::as_const(report.interfaces)) {
    if (types.value(interface.first) == QLatin1String("fluid") && types.value(interface.second) == QLatin1String("fluid"))
      report.issues << Issue{QStringLiteral("info"),
                             QStringLiteral("The fluids %1 and %2 meet: two fluid regions exchange heat through their "
                                            "interface, but no fluid crosses it.")
                                 .arg(interface.first, interface.second)};
  }
  return report;
}

QVariantMap MeshRegionReport::toVariantMap() const {
  QVariantList regionList;
  for (const Region &region : regions)
    regionList.append(QVariantMap{{QStringLiteral("name"), region.name},
                                  {QStringLiteral("type"), region.type},
                                  {QStringLiteral("cells"), region.cells},
                                  {QStringLiteral("assigned"), region.assigned}});
  const auto typeOf = [this](const QString &name) {
    for (const Region &region : regions) {
      if (region.name == name)
        return region.type;
    }
    return QString();
  };
  QVariantList interfaceList;
  for (const Interface &interface : interfaces) {
    // fluid-solid (conjugate), solid-solid (contact), or fluid-fluid
    const QString a = typeOf(interface.first);
    const QString b = typeOf(interface.second);
    const QString kind = a.isEmpty() || b.isEmpty() ? QString() : a == b ? a + QLatin1Char('-') + b : QStringLiteral("fluid-solid");
    interfaceList.append(QVariantMap{{QStringLiteral("first"), interface.first},
                                     {QStringLiteral("second"), interface.second},
                                     {QStringLiteral("faces"), interface.faces},
                                     {QStringLiteral("patches"), interface.patches},
                                     {QStringLiteral("kind"), kind}});
  }
  QVariantList issueList;
  bool ok = true;
  for (const Issue &issue : issues) {
    issueList.append(QVariantMap{{QStringLiteral("severity"), issue.severity}, {QStringLiteral("message"), issue.message}});
    ok = ok && issue.severity != QLatin1String("error");
  }
  return {{QStringLiteral("complete"), complete},
          {QStringLiteral("ok"), ok},
          {QStringLiteral("regions"), regionList},
          {QStringLiteral("interfaces"), interfaceList},
          {QStringLiteral("totalCells"), totalCells},
          {QStringLiteral("unassignedCells"), unassignedCells},
          {QStringLiteral("parts"), parts},
          {QStringLiteral("reachedParts"), reachedParts},
          {QStringLiteral("issues"), issueList}};
}
