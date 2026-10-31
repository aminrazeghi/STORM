#ifndef FOAMENVIRONMENT_H
#define FOAMENVIRONMENT_H

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVersionNumber>

class QProcess;

/**
 * FoamEnvironment — the environment an OpenFOAM installation's etc/bashrc sets
 * up, captured once from a bash that sources it. Programs then start directly
 * in that environment, with no shell in between.
 *
 * Linux only. The constructor blocks while bash sources the file.
 */
class FoamEnvironment {
public:
	enum class Variant{ Foundation, Esi, Unknown};

	struct Command {
		QString program;      // OpenFOAM program name, e.g. blockMesh
		QStringList arguments;
		int processors = 1;   // > 1: run under mpirun; the caller adds -parallel
	};

	// path is an etc/bashrc file or an installation directory containing one
	explicit FoamEnvironment(const QString &path);

	bool found() const { return !m_root.isEmpty(); }
	// Why found() is false; empty otherwise
	QString error() const { return m_error; }
	// The installation directory (WM_PROJECT_DIR)
	QString root() const { return m_root; }

	Variant variant() const;
	QVersionNumber version() const;
	QString foamEtcPath() const;
	QString foamAppBin() const;

	// Absolute path of a program in this installation's PATH, or empty
	QString programPath(const QString &name) const;

	bool supportForFoamRun() const;
	bool supportForMultiRun() const;

	// Starts command in process (the caller sets its working directory) and
	// returns the command line, for logs.
	QString start(QProcess *process, const Command &command) const;
	// Stops a running command; mpirun passes SIGTERM on to its ranks.
	static void stop(QProcess *process);

private:
	QString m_root;
	QString m_error;
	QProcessEnvironment m_environment;
};

#endif // !FOAMENVIRONMENT_H
