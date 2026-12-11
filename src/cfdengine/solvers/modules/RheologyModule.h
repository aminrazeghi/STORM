#ifndef RHEOLOGYMODULE_H
#define RHEOLOGYMODULE_H

#include "../IPhysicsModule.h"

#include <QJsonObject>
#include <QPair>

class DictNode;
class IForkAdapter;

/**
 * The viscosity model of a single fluid: Newtonian, or a generalised Newtonian one
 * (power law, Cross, Bird-Carreau, Herschel-Bulkley) whose parameters are the region
 * material's, in dynamic units (Pa s, Pa sⁿ, Pa), written divided by its density as
 * OpenFOAM's incompressible models read them:
 *   ESI: transportProperties' transportModel and <model>Coeffs (singlePhaseTransportModel,
 *   v2606 incompressible/nonNewtonianIcoFoam/offsetCylinder);
 *   Foundation: physicalProperties' constant nu (the model's nu0) and momentumTransport's
 *   laminar { model generalisedNewtonian; viscosityModel <model>; <model>Coeffs } (12
 *   incompressibleFluid/offsetCylinder), laminar only.
 *
 * A VoF phase's model is the phase's own (VoFModule writes it with writeEsiModel); the
 * helpers here are shared.
 */
class RheologyModule : public IPhysicsModule {
public:
  QString id() const override { return QStringLiteral("rheology"); }
  QList<Issue> contribute(const ModuleContext &context) const override;

  // The material's properties a model reads, as modules.json's materialProperties
  static QStringList properties(const QString &model);
  // What is missing or out of range in the material for the model; owner names its
  // material in the messages, path is where to fix it
  static QList<Issue> check(const QString &model, const QJsonObject &material, const QString &owner, const QString &path);
  // OpenFOAM's coefficients of the model, kinematic: ESI's with nu0, Foundation's without
  // (its nu0 is physicalProperties' nu). Cross's exponent is 1 − n, n being the material's
  // power-law index
  static QList<QPair<QString, double>> coefficients(const QString &model, const QJsonObject &material, bool withNu0);
  // ESI: transportModel and <model>Coeffs into a transport dictionary or a phase's
  static void writeEsiModel(DictNode &node, const QString &model, const QJsonObject &material);
  // The viscosity a Newtonian writer puts beside the model: the material's nu, or for a
  // model with a zero-shear viscosity, that over the density
  static double newtonianNu(const QString &model, const QJsonObject &material);
};

#endif // !RHEOLOGYMODULE_H
