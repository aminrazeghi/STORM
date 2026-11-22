#ifndef PLOTPALETTE_H
#define PLOTPALETTE_H

#include <QString>

// The colour of a plot's i-th curve, distinct on the dark and the light panels: the
// residual plot's, the monitors' graphs', and their legends in QML
inline QString plotColor(int index) {
  static const char *kColors[] = {"#4e9cf5", "#f58a4e", "#5cd17a", "#e05a7a", "#c08cf0", "#e8d04a", "#4ed6d0", "#b0b0b0"};
  constexpr int kCount = sizeof(kColors) / sizeof(kColors[0]);
  return QString::fromLatin1(kColors[((index % kCount) + kCount) % kCount]);
}

#endif // !PLOTPALETTE_H
