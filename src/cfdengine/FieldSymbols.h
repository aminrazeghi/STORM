#ifndef FIELDSYMBOLS_H
#define FIELDSYMBOLS_H

#include <QHash>
#include <QRegularExpression>
#include <QString>

/**
 * OpenFOAM's names of fields and terms as the UI shows them, with Greek letters:
 * epsilon → ε, omega → ω, nut → νt, alpha.water → α.water, div(phi,epsilon) →
 * div(φ,ε), and a pattern's quotes dropped ("(k|epsilon)" → (k|ε)). Display only:
 * files and scope paths keep OpenFOAM's names.
 */
inline QString fieldSymbol(const QString &name) {
  static const QHash<QString, QString> symbols{
      {QStringLiteral("epsilon"), QStringLiteral("ε")},  {QStringLiteral("omega"), QStringLiteral("ω")},
      {QStringLiteral("nut"), QStringLiteral("νt")},     {QStringLiteral("nuTilda"), QStringLiteral("ν̃")},
      {QStringLiteral("nu"), QStringLiteral("ν")},       {QStringLiteral("nuEff"), QStringLiteral("νeff")},
      {QStringLiteral("alphat"), QStringLiteral("αt")},  {QStringLiteral("alpha"), QStringLiteral("α")},
      {QStringLiteral("phi"), QStringLiteral("φ")},      {QStringLiteral("rho"), QStringLiteral("ρ")},
      {QStringLiteral("rhoPhi"), QStringLiteral("ρφ")},  {QStringLiteral("mu"), QStringLiteral("μ")},
      {QStringLiteral("kappa"), QStringLiteral("κ")},    {QStringLiteral("sigma"), QStringLiteral("σ")}};
  static const QRegularExpression word(QStringLiteral("[A-Za-z_][A-Za-z0-9_]*"));
  QString text = name;
  if (text.size() >= 2 && text.startsWith(QLatin1Char('"')) && text.endsWith(QLatin1Char('"')))
    text = text.mid(1, text.size() - 2);
  QString result;
  qsizetype last = 0;
  for (auto it = word.globalMatch(text); it.hasNext();) {
    const QRegularExpressionMatch match = it.next();
    result += text.mid(last, match.capturedStart() - last);
    result += symbols.value(match.captured(), match.captured());
    last = match.capturedEnd();
  }
  return result + text.mid(last);
}

#endif // !FIELDSYMBOLS_H
