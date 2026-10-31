#ifndef MESHWORKFLOW_H
#define MESHWORKFLOW_H

#include "CaseModel.h"
#include "CheckMeshReport.h"

#include <QObject>
#include <QStringList>
#include <QVariantMap>

class FoamJobRunner;
class ProjectManager;

/**
 * MeshWorkflow — the steps from an imported STL to a checked blockMesh mesh.
 * The domain is autosized around the selected STL, and can then be edited; a
 * domain saved with a project is kept when it is reopened.
 */
class MeshWorkflow : public QObject {
  Q_OBJECT

  Q_PROPERTY(QStringList stlNames READ stlNames NOTIFY stlChanged)
  Q_PROPERTY(QString selectedStl READ selectedStl WRITE selectStl NOTIFY stlChanged)
  Q_PROPERTY(QVariantMap domain READ domain NOTIFY domainChanged)
  Q_PROPERTY(int autosizePercent READ autosizePercent WRITE setAutosizePercent NOTIFY autosizePercentChanged)
  Q_PROPERTY(QString domainError READ domainError NOTIFY domainChanged)
  Q_PROPERTY(QVariantMap preview READ preview NOTIFY domainChanged)
  Q_PROPERTY(QString blockedReason READ blockedReason NOTIFY availabilityChanged)
  Q_PROPERTY(bool busy READ isBusy NOTIFY availabilityChanged)
  Q_PROPERTY(bool hasMesh READ hasMesh NOTIFY availabilityChanged)
  Q_PROPERTY(QVariantMap importedMesh READ importedMesh NOTIFY availabilityChanged)
  Q_PROPERTY(QVariantMap checkReport READ checkReport NOTIFY checkReportChanged)

public:
  MeshWorkflow(ProjectManager *project, FoamJobRunner *runner, QObject *parent = nullptr);

  QStringList stlNames() const { return m_stlBounds.keys(); }
  QString selectedStl() const { return m_selectedStl; }
  QVariantMap domain() const;
  int autosizePercent() const;
  /** Used by the next autosize; the current domain does not change. */
  void setAutosizePercent(int percent);
  QString domainError() const;
  /** Cell divisions of the current settings as {x: [...], y: [...], z: [...]};
   *  empty if they are not valid. */
  QVariantMap preview() const;
  /** Why a mesh cannot be generated now; empty if it can. */
  QString blockedReason() const;
  bool isBusy() const { return m_step != Step::None; }
  bool hasMesh() const;
  /** The mesh's source as {file, scale}; empty unless the mesh was imported. */
  QVariantMap importedMesh() const;
  QVariantMap checkReport() const { return m_report; }

  /** All imported STLs as {name: [xMin, xMax, yMin, yMax, zMin, zMax]}. */
  Q_INVOKABLE void setStlBounds(const QVariantMap &bounds);
  void selectStl(const QString &name);
  /** Replaces the current bounds with the selected STL's plus the margin. */
  Q_INVOKABLE void autosize();
  /** kind is "min", "max", "cells", or "grading"; axis is 0, 1, or 2. A cell
   *  count that is not a whole number is ignored. */
  Q_INVOKABLE void setDomainValue(const QString &kind, int axis, double value);

  /** Moves one side of the block along its axis, in the order xMin, xMax, yMin,
   *  yMax, zMin, zMax. For dragging: the position is rounded to a tidy value and
   *  stops short of the opposite side. */
  Q_INVOKABLE void moveFace(int side, double position);
  /** Names the patch of one side of the block, in the order xMin, xMax, yMin,
   *  yMax, zMin, zMax. Sides with the same name form one patch. */
  Q_INVOKABLE void setPatchName(int side, const QString &name);

  /** Writes the dictionaries and runs blockMesh. A blockMeshDict changed outside
   *  Ryujin is kept, and overwriteConfirmationRequired emitted, unless overwrite
   *  is true. */
  Q_INVOKABLE void generateMesh(bool overwrite = false);
  Q_INVOKABLE void checkMesh();

  /** Converts an ASCII Fluent mesh into the case with fluentMeshToFoam, replacing
   *  any mesh there. A conversion that fails or gives no cells leaves the old mesh
   *  in place. An imported mesh blocks generation until it is removed. */
  Q_INVOKABLE void importFluentMesh(const QString &file, double scale);
  /** Deletes the imported mesh from the case, so a mesh can be generated. */
  Q_INVOKABLE void removeImportedMesh();

signals:
  void stlChanged();
  void domainChanged();
  void autosizePercentChanged();
  void availabilityChanged();
  void checkReportChanged();
  void overwriteConfirmationRequired(const QString &file, const QString &change);
  void errorOccurred(const QString &message);
  void meshReady(const QString &caseDirectory);
  void meshCleared();

private:
  enum class Step { None, BlockMesh, CheckMesh, ImportMesh };

  void applySelectedBounds();
  void onProjectOpened();
  void onJobStateChanged();
  bool writeDictionaries(bool overwrite);
  bool writeSupportingFiles();
  void finishImport();
  void setReport(const QVariantMap &report);

  ProjectManager *m_project;
  FoamJobRunner *m_runner;
  QVariantMap m_stlBounds;
  QString m_selectedStl;
  QVariantMap m_report;
  Step m_step = Step::None;
  QString m_jobCase;
  ImportedMesh m_importing;
};

#endif // !MESHWORKFLOW_H
