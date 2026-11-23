#ifndef FOAMENVIRONMENT_H
#define FOAMENVIRONMENT_H

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QVersionNumber>

class QProcess;

/**
 * FoamEnvironment — the environment OpenFOAM's programs need, set up once.
 * Programs then start directly in it, with no shell in between.
 *
 * Linux: what an installation's etc/bashrc sets up, captured from a bash that
 * sources it, which blocks the constructor. Parallel runs use Open MPI's mpirun.
 * Windows (OpenCFD's MinGW build): the few variables OpenFOAM reads, as its
 * setEnvVariables batch file sets them. Parallel runs use MS-MPI's mpiexec from
 * OpenFOAM's bin directory.
 */
class FoamEnvironment {
public:
	enum class Variant{ Foundation, Esi, Unknown};
	// How an installation is set up: this platform's, unless a test says otherwise
	enum class Layout { Bashrc, Windows };
#ifdef Q_OS_WIN
	static constexpr Layout kNativeLayout = Layout::Windows;
#else
	static constexpr Layout kNativeLayout = Layout::Bashrc;
#endif

	struct Command {
		QString program;      // OpenFOAM program name, e.g. blockMesh
		QStringList arguments;
		int processors = 1;   // > 1: run under MPI; the caller adds -parallel
	};

	// path is an etc/bashrc file or an installation directory containing one; on
	// Windows, an OpenFOAM-v<version> directory
	explicit FoamEnvironment(const QString &path, Layout layout = kNativeLayout);

	bool found() const { return !m_root.isEmpty(); }
	// Why found() is false; empty otherwise
	QString error() const { return m_error; }
	// The installation directory (WM_PROJECT_DIR)
	QString root() const { return m_root; }

	Variant variant() const;
	QVersionNumber version() const;
	// An installation's release without sourcing it: WM_PROJECT_VERSION as its
	// etc/bashrc exports it, or the version in an OpenFOAM-v<version> directory's name
	// (Windows). False when neither says.
	static bool peekRelease(const QString &path, Variant &variant, QVersionNumber &version);
	// Whether an installation, given as its etc/bashrc or its directory, has a program in
	// one of its platforms/<build>/bin directories, without sourcing it
	static bool hasProgram(const QString &path, const QString &program);
	QString foamEtcPath() const;
	QString foamAppBin() const;

	// Absolute path of a program in this installation's PATH, or empty
	QString programPath(const QString &name) const;

	bool supportForFoamRun() const;
	bool supportForMultiRun() const;

	// Starts command in process (the caller sets its working directory) and
	// returns the command line, for logs.
	QString start(QProcess *process, const Command &command) const;
	// Stops a running command together with the MPI processes it started.
	static void stop(QProcess *process);

private:
	void sourceBashrc(const QString &path);
	void readWindowsInstall(const QString &path);

	Layout m_layout;
	QString m_root;
	QString m_error;
	QProcessEnvironment m_environment;
};

#endif // !FOAMENVIRONMENT_H
