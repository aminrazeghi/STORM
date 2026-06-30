#ifndef FOAMENVIRONMENT_H
#define FOAMENVIRONMENT_H

#include <QVersionNumber>
#include <QString>

class FoamEnvironment {
public:
	enum class Variant{ Foundation, Esi, Unknown};

	static FoamEnvironment detect();

	Variant variant() const;
	QVersionNumber version() const;
	QString foamEtcPath() const;
	QString foamAppBin() const;

	bool supportForFoamRun() const;
	bool supportForMultiRun() const;
	bool supportForFVModels() const;

};

#endif // !FOAMENVIRONMENT_H
