#ifndef FOAMVARIANT_H
#define FOAMVARIANT_H

#include "FoamEnvironment.h"

#include <QString>
#include <QStringList>

#include <memory>

/**
 * IFoamVariant — what differs between OpenFOAM distributions. Case generation
 * and execution ask this rather than checking the distribution themselves.
 */
class IFoamVariant {
public:
	virtual ~IFoamVariant() = default;

	static std::unique_ptr<IFoamVariant> create(FoamEnvironment::Variant variant);

	// Empty when Ryujin's workflow can use this distribution
	virtual QString unsupportedReason() const = 0;
	// The programs the workflow runs
	virtual QStringList requiredPrograms() const = 0;
	// The utility that extracts a surface's feature edges, and its dictionary
	virtual QString featureExtractProgram() const = 0;
	virtual QString featureExtractDict() const = 0;
};

/**
 * Why Ryujin's workflow cannot use this installation, or an empty string if it
 * can. Separates a broken installation from a working but unsupported one.
 */
QString foamInstallationProblem(const FoamEnvironment &environment);

/** Why OpenFOAM cannot use this path, or empty: it cannot read paths with spaces
 *  or non-ASCII characters. For messages like "<path> contains spaces". */
QString foamPathProblem(const QString &path);

#endif // !FOAMVARIANT_H
