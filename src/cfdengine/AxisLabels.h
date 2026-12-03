#ifndef AXISLABELS_H
#define AXISLABELS_H

#include <QString>

#include <algorithm>
#include <cmath>

/**
 * Labels of an axis or a colour legend with as many digits as their spacing needs, so
 * neighbours differ: 303.15, 303.2, 303.25 rather than 303.2 three times (four significant
 * digits), and 300 rather than "303." (VTK's %-#6.3g). Ordinary magnitudes are written
 * with decimals, very large and very small ones in 'g' notation.
 */
namespace AxisLabels {

// A printf format for values up to maxAbs in steps of step
inline QString format(double maxAbs, double step) {
  maxAbs = std::abs(maxAbs);
  step = std::abs(step);
  if (!(step > 0) || !std::isfinite(step) || !std::isfinite(maxAbs))
    return QStringLiteral("%g");
  // The digit the step changes, a little under a power of ten counting as it
  const int stepDigit = int(std::floor(std::log10(step) + 1e-6));
  if (maxAbs >= 1e6 || (maxAbs > 0 && maxAbs < 1e-3)) {
    const int top = maxAbs > 0 ? int(std::floor(std::log10(maxAbs))) : stepDigit;
    return QStringLiteral("%.%1g").arg(std::clamp(top - stepDigit + 1, 2, 12));
  }
  return QStringLiteral("%.%1f").arg(std::clamp(-stepDigit, 0, 12));
}

inline QString label(double value, double maxAbs, double step) {
  // No "-0"
  if (std::abs(value) < std::abs(step) * 1e-9)
    value = 0;
  return QString::asprintf(format(maxAbs, step).toLatin1().constData(), value);
}

} // namespace AxisLabels

#endif // AXISLABELS_H
