#include "FoamEnvironment.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

FoamEnvironment::FoamEnvironment(const QString &path) {
	QString bashrc = path.trimmed();
	if (bashrc.isEmpty()) {
		m_error = QStringLiteral("No OpenFOAM installation is set. Choose one in Preferences.");
		return;
	}
	if (QFileInfo(bashrc).isDir())
		bashrc = QDir(bashrc).filePath(QStringLiteral("etc/bashrc"));
	if (!QFileInfo::exists(bashrc)) {
		m_error = QStringLiteral("OpenFOAM bashrc not found: ") + bashrc;
		return;
	}

	// Keep the environment the bashrc leaves (NUL-separated, as values may contain
	// newlines). The bashrc treats positional parameters as config settings, so
	// clear them before sourcing.
	QProcess shell;
	shell.start(QStringLiteral("/bin/bash"),
	            {QStringLiteral("-c"),
	             QStringLiteral("rc=\"$1\"; set --; source \"$rc\" >/dev/null 2>&1; exec env -0"),
	             QStringLiteral("ryujin"), bashrc});
	if (!shell.waitForFinished(30000) || shell.exitStatus() != QProcess::NormalExit ||
	    shell.exitCode() != 0) {
		shell.kill();
		shell.waitForFinished(2000);
		m_error = QStringLiteral("Could not source ") + bashrc;
		return;
	}

	QProcessEnvironment environment;
	const QList<QByteArray> entries = shell.readAllStandardOutput().split('\0');
	for (const QByteArray &entry : entries) {
		const qsizetype equals = entry.indexOf('=');
		if (equals > 0)
			environment.insert(QString::fromLocal8Bit(entry.left(equals)),
			                   QString::fromLocal8Bit(entry.mid(equals + 1)));
	}

	// Without WM_PROJECT_DIR the bashrc did not set OpenFOAM up
	const QString root = environment.value(QStringLiteral("WM_PROJECT_DIR"));
	if (root.isEmpty()) {
		m_error = QStringLiteral("Sourcing did not set up OpenFOAM: ") + bashrc;
		return;
	}
	m_environment = environment;
	m_root = root;
}

FoamEnvironment::Variant FoamEnvironment::variant() const {
	const QString version = m_environment.value(QStringLiteral("WM_PROJECT_VERSION"));
	// OpenCFD/ESI releases look like v2306, OpenFOAM Foundation releases like 12
	static const QRegularExpression esi(QStringLiteral("^v\\d"));
	static const QRegularExpression foundation(QStringLiteral("^\\d"));
	if (esi.match(version).hasMatch())
		return Variant::Esi;
	if (foundation.match(version).hasMatch())
		return Variant::Foundation;
	return Variant::Unknown;
}

QVersionNumber FoamEnvironment::version() const {
	QString version = m_environment.value(QStringLiteral("WM_PROJECT_VERSION"));
	if (version.startsWith(QLatin1Char('v')))
		version.remove(0, 1);
	return QVersionNumber::fromString(version);
}

QString FoamEnvironment::foamEtcPath() const {
	return m_environment.value(QStringLiteral("FOAM_ETC"));
}

QString FoamEnvironment::foamAppBin() const {
	return m_environment.value(QStringLiteral("FOAM_APPBIN"));
}

bool FoamEnvironment::supportForFoamRun() const {
	return !programPath(QStringLiteral("foamRun")).isEmpty();
}

bool FoamEnvironment::supportForMultiRun() const {
	return !programPath(QStringLiteral("foamMultiRun")).isEmpty();
}

QString FoamEnvironment::programPath(const QString &name) const {
	return QStandardPaths::findExecutable(
	    name, m_environment.value(QStringLiteral("PATH")).split(QLatin1Char(':'), Qt::SkipEmptyParts));
}

QString FoamEnvironment::start(QProcess *process, const Command &command) const {
	process->setProcessEnvironment(m_environment);

	// An unknown program is started by name, so it fails with "could not start"
	QString program = programPath(command.program);
	if (program.isEmpty())
		program = command.program;

	if (command.processors > 1) {
		// --oversubscribe: Open MPI counts physical cores, not threads
		const QStringList mpiArguments{QStringLiteral("--oversubscribe"), QStringLiteral("-np"),
		                               QString::number(command.processors)};
		const QString mpirun = programPath(QStringLiteral("mpirun"));
		process->start(mpirun.isEmpty() ? QStringLiteral("mpirun") : mpirun,
		               mpiArguments + QStringList{program} + command.arguments);
		return (QStringList{QStringLiteral("mpirun")} + mpiArguments +
		        QStringList{command.program} + command.arguments)
		    .join(QLatin1Char(' '));
	}

	process->start(program, command.arguments);
	return (QStringList{command.program} + command.arguments).join(QLatin1Char(' '));
}

void FoamEnvironment::stop(QProcess *process) {
	process->terminate();
}
