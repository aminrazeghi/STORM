#include "CaseModel.h"

#include <QDir>
#include <QFile>

void CaseModel::writeTo(QJsonObject &obj) const {
	obj[QStringLiteral("solver")] = solver;
	if (caseDirectory.isEmpty())
		obj.remove(QStringLiteral("caseDirectory"));
	else
		obj[QStringLiteral("caseDirectory")] = caseDirectory;
}

CaseModel CaseModel::fromJson(const QJsonObject &obj) {
	CaseModel model;
	model.solver = obj[QStringLiteral("solver")].toString();
	model.caseDirectory = obj[QStringLiteral("caseDirectory")].toString();
	return model;
}

bool createCaseSkeleton(const QString &caseDirectory, QString *error) {
	const QDir root(caseDirectory);
	for (const char *name : {"0", "constant", "system", "logs"}) {
		if (!root.mkpath(QString::fromLatin1(name))) {
			*error = QStringLiteral("Cannot create directory: ") + root.filePath(QString::fromLatin1(name));
			return false;
		}
	}
	QFile marker(root.filePath(QStringLiteral("case.foam")));
	if (!marker.exists() && !marker.open(QIODevice::WriteOnly)) {
		*error = QStringLiteral("Cannot create file: ") + marker.fileName();
		return false;
	}
	return true;
}
