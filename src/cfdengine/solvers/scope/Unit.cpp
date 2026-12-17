#include "Unit.h"

#include <QHash>
#include <QStringList>

#include <cmath>


namespace {

constexpr double kPi = 3.14159265358979323846;

struct Symbol {
  std::array<double, Unit::kDimensions> dims;
  double scale = 1;
  double offset = 0;
};

// kg, m, s, K, mol, A
const QHash<QString, Symbol> &symbols() {
  static const QHash<QString, Symbol> table = [] {
    const std::array<double, 6> none{0, 0, 0, 0, 0, 0};
    const std::array<double, 6> kg{1, 0, 0, 0, 0, 0};
    const std::array<double, 6> m{0, 1, 0, 0, 0, 0};
    const std::array<double, 6> s{0, 0, 1, 0, 0, 0};
    const std::array<double, 6> K{0, 0, 0, 1, 0, 0};
    const std::array<double, 6> mol{0, 0, 0, 0, 1, 0};
    const std::array<double, 6> A{0, 0, 0, 0, 0, 1};
    const std::array<double, 6> N{1, 1, -2, 0, 0, 0};
    const std::array<double, 6> Pa{1, -1, -2, 0, 0, 0};
    const std::array<double, 6> J{1, 2, -2, 0, 0, 0};
    const std::array<double, 6> W{1, 2, -3, 0, 0, 0};
    const std::array<double, 6> perSecond{0, 0, -1, 0, 0, 0};
    const std::array<double, 6> volume{0, 3, 0, 0, 0, 0};
    const double degree = kPi / 180;
    return QHash<QString, Symbol>{
        {QStringLiteral("kg"), {kg}},        {QStringLiteral("g"), {kg, 1e-3}},
        {QStringLiteral("mg"), {kg, 1e-6}},  {QStringLiteral("m"), {m}},
        {QStringLiteral("mm"), {m, 1e-3}},   {QStringLiteral("cm"), {m, 1e-2}},
        {QStringLiteral("km"), {m, 1e3}},    {QStringLiteral("µm"), {m, 1e-6}},
        {QStringLiteral("um"), {m, 1e-6}},   {QStringLiteral("s"), {s}},
        {QStringLiteral("ms"), {s, 1e-3}},   {QStringLiteral("min"), {s, 60}},
        {QStringLiteral("h"), {s, 3600}},    {QStringLiteral("K"), {K}},
        {QStringLiteral("°C"), {K, 1, 273.15}}, {QStringLiteral("degC"), {K, 1, 273.15}},
        {QStringLiteral("mol"), {mol}},      {QStringLiteral("kmol"), {mol, 1e3}},
        {QStringLiteral("A"), {A}},          {QStringLiteral("N"), {N}},
        {QStringLiteral("kN"), {N, 1e3}},    {QStringLiteral("Pa"), {Pa}},
        {QStringLiteral("kPa"), {Pa, 1e3}},  {QStringLiteral("MPa"), {Pa, 1e6}},
        {QStringLiteral("bar"), {Pa, 1e5}},  {QStringLiteral("atm"), {Pa, 101325}},
        {QStringLiteral("J"), {J}},          {QStringLiteral("kJ"), {J, 1e3}},
        {QStringLiteral("W"), {W}},          {QStringLiteral("kW"), {W, 1e3}},
        {QStringLiteral("Hz"), {perSecond}}, {QStringLiteral("rpm"), {perSecond, 2 * kPi / 60}},
        {QStringLiteral("rad"), {none}},     {QStringLiteral("°"), {none, degree}},
        {QStringLiteral("deg"), {none, degree}}, {QStringLiteral("L"), {volume, 1e-3}},
        {QStringLiteral("l"), {volume, 1e-3}},   {QStringLiteral("%"), {none, 0.01}},
        {QStringLiteral("1"), {none}},
    };
  }();
  return table;
}

// The exponent written after a symbol: "²", "⁻¹", "^-2", "2", "-1"; empty is 1
bool readExponent(const QString &text, double *exponent) {
  if (text.isEmpty()) {
    *exponent = 1;
    return true;
  }
  static const QString superscripts = QStringLiteral("⁰¹²³⁴⁵⁶⁷⁸⁹");
  QString plain;
  for (const QChar c : text) {
    const int digit = superscripts.indexOf(c);
    if (digit >= 0)
      plain += QChar(u'0' + digit);
    else if (c == u'⁻')
      plain += QLatin1Char('-');
    else if (c != u'^')
      plain += c;
  }
  bool ok = false;
  *exponent = plain.toDouble(&ok);
  return ok;
}

bool isExponentChar(QChar c) {
  return c.isDigit() || c == u'-' || c == u'^' || c == u'⁻' || QStringLiteral("⁰¹²³⁴⁵⁶⁷⁸⁹").contains(c);
}

} // namespace

Unit Unit::parse(const QString &text) {
  QString written = text.trimmed();
  if (written == QLatin1String("-") || written == QLatin1String("1"))
    return dimensionless();
  if (written.isEmpty())
    return {};
  written.replace(u'·', u' ').replace(u'*', u' ');
  const QStringList parts = written.split(QLatin1Char('/'));
  Unit unit = dimensionless();
  int factors = 0;
  Symbol last;
  double lastExponent = 1;
  for (int part = 0; part < parts.size(); ++part) {
    const QStringList words = parts[part].split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty())
      return {};
    for (const QString &word : words) {
      // "1" in "1/s" is a number, not a symbol with an exponent
      int split = word == QLatin1String("1") ? 1 : word.size();
      while (split > 0 && word != QLatin1String("1") && isExponentChar(word.at(split - 1)))
        --split;
      const QString name = word.left(split);
      const auto symbol = symbols().constFind(name);
      double exponent = 1;
      if (symbol == symbols().cend() || !readExponent(word.mid(split), &exponent))
        return {};
      if (part > 0)
        exponent = -exponent;
      for (int i = 0; i < kDimensions; ++i)
        unit.m_dims[i] += symbol->dims[i] * exponent;
      unit.m_scale *= std::pow(symbol->scale, exponent);
      last = *symbol;
      lastExponent = exponent;
      ++factors;
    }
  }
  // An offset means something only for the unit alone: °C, not °C/m
  if (factors == 1 && lastExponent == 1)
    unit.m_offset = last.offset;
  return unit;
}

bool Unit::isDimensionless() const {
  if (!m_known)
    return false;
  for (const double d : m_dims) {
    if (std::abs(d) > 1e-9)
      return false;
  }
  return true;
}

bool Unit::sameDimensionsAs(const Unit &other) const {
  if (!m_known || !other.m_known)
    return false;
  for (int i = 0; i < kDimensions; ++i) {
    if (std::abs(m_dims[i] - other.m_dims[i]) > 1e-9)
      return false;
  }
  return true;
}

bool Unit::sameAs(const Unit &other) const {
  return sameDimensionsAs(other) && std::abs(m_scale - other.m_scale) <= 1e-9 * std::max(std::abs(m_scale), std::abs(other.m_scale)) &&
         std::abs(m_offset - other.m_offset) < 1e-9;
}

Unit Unit::times(const Unit &other) const {
  if (!m_known || !other.m_known)
    return {};
  Unit unit = *this;
  for (int i = 0; i < kDimensions; ++i)
    unit.m_dims[i] += other.m_dims[i];
  unit.m_scale *= other.m_scale;
  unit.m_offset = 0;
  return unit;
}

Unit Unit::dividedBy(const Unit &other) const { return times(other.power(-1)); }

Unit Unit::power(double exponent) const {
  if (!m_known)
    return {};
  Unit unit = *this;
  for (double &d : unit.m_dims)
    d *= exponent;
  unit.m_scale = std::pow(m_scale, exponent);
  unit.m_offset = 0;
  return unit;
}
