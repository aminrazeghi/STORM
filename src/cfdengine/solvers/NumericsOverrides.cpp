#include "NumericsOverrides.h"

#include "DictTemplate.h"
#include "ICaseLayout.h"

namespace NumericsOverrides {

QStringList files() { return {QStringLiteral("fvSchemes"), QStringLiteral("fvSolution")}; }

namespace {
// A file's logical path, for the layout to place
QString logical(const QString &file) { return file == QLatin1String("fvSchemes") ? CaseFile::fvSchemes() : CaseFile::fvSolution(); }
} // namespace

QString path(const QString &file, const QStringList &dictionaries, const QString &key) {
  return (QStringList{file} + dictionaries + QStringList{key}).join(QLatin1Char('/'));
}

QString entryText(const QJsonValue &value) { return DictTemplate::foamValue(value); }

QStringList apply(const EffectiveRegion &region, const ICaseLayout &layout, DictBuilder &builder) {
  QStringList dormant;
  for (auto it = region.numerics.cbegin(); it != region.numerics.cend(); ++it) {
    const QStringList parts = it.key().split(QLatin1Char('/'));
    if (parts.size() < 2 || !files().contains(parts.first())) {
      dormant << it.key();
      continue;
    }
    DictFile *file = builder.find(layout.pathFor(logical(parts.first()), region.name));
    DictNode *node = file ? &file->root : nullptr;
    // Only into dictionaries the solver wrote
    for (int i = 1; node && i < parts.size() - 1; ++i)
      node = node->child(parts[i]);
    // In a dictionary of terms or fields, such as divSchemes or relaxationFactors'
    // equations, only an entry the solver wrote: one for a field it does not solve
    // stays dormant. Elsewhere (a solver's entry, SIMPLE) a key may be added.
    static const QStringList kByTermOrField = {
        QStringLiteral("ddtSchemes"),   QStringLiteral("gradSchemes"),          QStringLiteral("divSchemes"),
        QStringLiteral("laplacianSchemes"), QStringLiteral("interpolationSchemes"), QStringLiteral("snGradSchemes"),
        QStringLiteral("solvers"),      QStringLiteral("residualControl"),       QStringLiteral("fields"),
        QStringLiteral("equations")};
    const bool byTerm = parts.size() >= 3 && kByTermOrField.contains(parts[parts.size() - 2]);
    if (!node || (byTerm && !node->contains(parts.last()))) {
      dormant << it.key();
      continue;
    }
    if (it.value().isNull())
      node->remove(parts.last());
    else
      node->set(parts.last(), entryText(it.value()));
  }
  return dormant;
}

} // namespace NumericsOverrides
