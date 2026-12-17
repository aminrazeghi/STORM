#ifndef UNIT_H
#define UNIT_H

#include <QString>

#include <array>

/**
 * Unit — what a unit written as the catalogs write them means in SI: "m/s", "kg/m³",
 * "W/m²/K", "Pa s", "1/s", "°", "mm". Its dimensions (kg, m, s, K, mol, A), the factor
 * that takes a value in it to SI (0.001 for mm), and an offset (273.15 for °C).
 *
 * A unit that cannot be read ("time steps", "", "Pa sⁿ") is unknown, and nothing is
 * checked against it. "-" and "1" are dimensionless.
 */
class Unit {
public:
  static constexpr int kDimensions = 6;

  Unit() = default;
  static Unit parse(const QString &text);
  static Unit dimensionless() {
    Unit unit;
    unit.m_known = true;
    return unit;
  }

  bool isKnown() const { return m_known; }
  bool isDimensionless() const;
  double scale() const { return m_scale; }
  double offset() const { return m_offset; }

  // Both known, and the same dimensions, factor, and offset: "N/m²" is "Pa", "mm" is not "m"
  bool sameAs(const Unit &other) const;
  // Both known, of the same dimensions: "mm" and "m" are, "m" and "s" are not
  bool sameDimensionsAs(const Unit &other) const;

  Unit times(const Unit &other) const;
  Unit dividedBy(const Unit &other) const;
  Unit power(double exponent) const;

private:
  bool m_known = false;
  std::array<double, kDimensions> m_dims{};
  double m_scale = 1;
  double m_offset = 0;
};

#endif // !UNIT_H
