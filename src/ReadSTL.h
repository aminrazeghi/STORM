#ifndef READSTL_H
#define READSTL_H

#include "VtkViewport.h"

#include <QObject>
#include <QSet>
#include <QTemporaryDir>

// Imports geometry into the view, and so the project: an STL as it is, an OBJ or STEP file
// first turned into an STL (GeometryConverter) on a worker thread
class ReadSTL : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool converting READ converting NOTIFY convertingChanged)
  Q_PROPERTY(bool stepSupported READ stepSupported CONSTANT)
  Q_PROPERTY(QStringList nameFilters READ nameFilters CONSTANT)

public:
  explicit ReadSTL(QObject *parent = nullptr);
  // `options` sets a STEP file's tessellation: deviation, deviationUnit ("%" of the model's
  // diagonal, or "mm"), and angle (degrees); any left out keep StepOptions' defaults
  Q_INVOKABLE void read(VtkViewport *viewport, const QString &filename, const QVariantMap &options = {});
  // Whether this file is one read() tessellates, so that its settings are asked first
  Q_INVOKABLE bool isStep(const QString &filename) const;

  bool converting() const { return m_converting > 0; }
  bool stepSupported() const;
  // The import dialog's filters: what this build can read
  QStringList nameFilters() const;
  // Whether this STL, which read() passed to the view, came from a file that gave its units:
  // it is then in metres, and the units need not be asked
  Q_INVOKABLE bool unitsKnown(const QString &stlPath) const;

signals:
  void convertingChanged();
  void conversionFailed(const QString &message);

private:
  QTemporaryDir m_converted;
  int m_count = 0;
  int m_converting = 0;
  QSet<QString> m_inMetres;
};

#endif
