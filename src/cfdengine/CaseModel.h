#ifndef CASEMODEL_H
#define CASEMODEL_H

#include <QJsonObject>
#include <QString>

/**
 * CaseModel — typed simulation settings saved in the .foam project file.
 * Later phases add the domain, mesh, physics, and boundary settings here.
 */
struct CaseModel {
	QString solver;
	// The OpenFOAM case, relative to the .foam file. Empty for projects saved
	// before cases were tracked.
	QString caseDirectory;

	// Only writes this model's keys, so obj keeps anything else it holds
	void writeTo(QJsonObject &obj) const;
	static CaseModel fromJson(const QJsonObject &obj);
};

/**
 * Creates a standard OpenFOAM case skeleton: 0/, constant/, system/, logs/, and
 * the empty case.foam marker read by vtkOpenFOAMReader and ParaView. Existing
 * content is left alone. Returns false and sets error on failure.
 */
bool createCaseSkeleton(const QString &caseDirectory, QString *error);

#endif // !CASEMODEL_H
