#include "FoamVariant.h"

namespace {

// OpenCFD/ESI releases (vNNNN)
class EsiVariant : public IFoamVariant {
public:
	QString unsupportedReason() const override { return {}; }
	QStringList requiredPrograms() const override {
		return {QStringLiteral("blockMesh"), QStringLiteral("snappyHexMesh"), QStringLiteral("surfaceFeatureExtract"),
		        QStringLiteral("surfaceCheck"), QStringLiteral("surfaceTransformPoints"), QStringLiteral("surfacePatch"), QStringLiteral("decomposePar"), QStringLiteral("reconstructParMesh"),
		        QStringLiteral("checkMesh"), QStringLiteral("simpleFoam")};
	}
	QString featureExtractProgram() const override { return QStringLiteral("surfaceFeatureExtract"); }
	QString featureExtractDict() const override { return QStringLiteral("system/surfaceFeatureExtractDict"); }
};

// Foundation releases: not interchangeable (OpenFOAM 11 onward has no simpleFoam,
// and dictionary and utility names differ), so they need their own adapter.
class FoundationVariant : public IFoamVariant {
public:
	QString unsupportedReason() const override {
		return QStringLiteral("Ryujin does not support OpenFOAM Foundation releases yet. "
		                      "Choose an OpenCFD/ESI release (vNNNN).");
	}
	QStringList requiredPrograms() const override { return {}; }
	QString featureExtractProgram() const override { return {}; }
	QString featureExtractDict() const override { return {}; }
};

class UnknownVariant : public IFoamVariant {
public:
	QString unsupportedReason() const override {
		return QStringLiteral("Ryujin does not recognize this OpenFOAM release. "
		                      "Choose an OpenCFD/ESI release (vNNNN).");
	}
	QStringList requiredPrograms() const override { return {}; }
	QString featureExtractProgram() const override { return {}; }
	QString featureExtractDict() const override { return {}; }
};

} // namespace

std::unique_ptr<IFoamVariant> IFoamVariant::create(FoamEnvironment::Variant variant) {
	switch (variant) {
	case FoamEnvironment::Variant::Esi:
		return std::make_unique<EsiVariant>();
	case FoamEnvironment::Variant::Foundation:
		return std::make_unique<FoundationVariant>();
	case FoamEnvironment::Variant::Unknown:
		break;
	}
	return std::make_unique<UnknownVariant>();
}

QString foamPathProblem(const QString &path) {
	for (const QChar character : path) {
		if (character.isSpace())
			return QStringLiteral("contains spaces");
		if (character.unicode() > 126)
			return QStringLiteral("contains non-ASCII characters");
		if (character == QLatin1Char('"') || character == QLatin1Char('\''))
			return QStringLiteral("contains quotes");
	}
	return {};
}

QString foamInstallationProblem(const FoamEnvironment &environment) {
	if (!environment.found())
		return environment.error();
	if (const QString problem = foamPathProblem(environment.root()); !problem.isEmpty())
		return QStringLiteral("OpenFOAM cannot run from %1, which %2. Move it to a folder without them.")
		    .arg(environment.root(), problem);

	const auto variant = IFoamVariant::create(environment.variant());
	const QString reason = variant->unsupportedReason();
	if (!reason.isEmpty())
		return QStringLiteral("Unsupported OpenFOAM at %1:\n%2").arg(environment.root(), reason);

	QStringList missing;
	const QStringList programs = variant->requiredPrograms();
	for (const QString &program : programs) {
		if (environment.programPath(program).isEmpty())
			missing << program;
	}
	if (!missing.isEmpty())
		return QStringLiteral("Incomplete OpenFOAM at %1:\nnot found: %2\nIs it fully built?")
		    .arg(environment.root(), missing.join(QStringLiteral(", ")));
	return {};
}
