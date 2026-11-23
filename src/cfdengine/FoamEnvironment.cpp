#include "FoamEnvironment.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

FoamEnvironment::FoamEnvironment(const QString &path, Layout layout) : m_layout(layout) {
	if (path.trimmed().isEmpty()) {
		m_error = QStringLiteral("No OpenFOAM installation is set. Choose one in Preferences.");
		return;
	}
	if (layout == Layout::Windows)
		readWindowsInstall(path.trimmed());
	else
		sourceBashrc(path.trimmed());
}

void FoamEnvironment::readWindowsInstall(const QString &path) {
	const QDir root(path);
	QString binDir;
	const QDir platforms(root.filePath(QStringLiteral("platforms")));
	const QStringList architectures = platforms.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
	for (const QString &architecture : architectures) {
		const QString bin = platforms.filePath(architecture + QStringLiteral("/bin"));
		if (QFileInfo::exists(bin + QStringLiteral("/blockMesh.exe"))) {
			binDir = QDir(bin).absolutePath();
			break;
		}
	}
	if (binDir.isEmpty()) {
		m_error = QStringLiteral("OpenFOAM programs not found in: ") + path;
		return;
	}

	// From the directory name (OpenFOAM-v2606), else META-INFO/api-info
	QString version;
	static const QRegularExpression nameVersion(QStringLiteral("^OpenFOAM-(v\\d+)$"));
	if (const auto match = nameVersion.match(root.dirName()); match.hasMatch()) {
		version = match.captured(1);
	} else {
		QFile info(root.filePath(QStringLiteral("META-INFO/api-info")));
		static const QRegularExpression api(QStringLiteral("^api=(\\d+)"), QRegularExpression::MultilineOption);
		if (info.open(QIODevice::ReadOnly | QIODevice::Text)) {
			if (const auto match = api.match(QString::fromLatin1(info.readAll())); match.hasMatch())
				version = QStringLiteral("v") + match.captured(1);
		}
	}

	m_root = root.absolutePath();
	m_environment = QProcessEnvironment::systemEnvironment();
	m_environment.insert(QStringLiteral("WM_PROJECT_DIR"), QDir::toNativeSeparators(m_root));
	m_environment.insert(QStringLiteral("WM_PROJECT"), QStringLiteral("OpenFOAM"));
	m_environment.insert(QStringLiteral("WM_PROJECT_VERSION"), version);
	m_environment.insert(QStringLiteral("FOAM_ETC"), QDir::toNativeSeparators(root.filePath(QStringLiteral("etc"))));
	m_environment.insert(QStringLiteral("FOAM_APPBIN"), QDir::toNativeSeparators(binDir));
	m_environment.insert(QStringLiteral("FOAM_SIGFPE"), QStringLiteral("1"));
	// The programs' DLLs and MS-MPI's msmpi.dll are in bin; MPI processes inherit this too
	m_environment.insert(QStringLiteral("PATH"), QDir::toNativeSeparators(binDir) + QDir::listSeparator() +
	                                                 m_environment.value(QStringLiteral("PATH")));
}

void FoamEnvironment::sourceBashrc(const QString &path) {
	QString bashrc = path;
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

bool FoamEnvironment::hasProgram(const QString &path, const QString &program) {
	if (path.isEmpty() || program.isEmpty())
		return false;
	// The root from either form: a shipped directory, or an installed etc/bashrc
	const QFileInfo info(path);
	const QString root = info.isDir() ? info.absoluteFilePath() : QDir::cleanPath(info.absolutePath() + QStringLiteral("/.."));
	// Each platform directory holds the programs of one build, as platforms/<WM_OPTIONS>/bin
	const QDir platforms(root + QStringLiteral("/platforms"));
	for (const QFileInfo &platform : platforms.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
		for (const QString &name : {program, program + QStringLiteral(".exe")}) {
			const QFileInfo found(platform.filePath() + QStringLiteral("/bin/") + name);
			if (found.isFile() && found.isExecutable())
				return true;
		}
	}
	return false;
}

bool FoamEnvironment::peekRelease(const QString &path, Variant &variant, QVersionNumber &version) {
	QString text;
	const QFileInfo info(path);
	const QString bashrc = info.isDir() ? QDir(path).filePath(QStringLiteral("etc/bashrc")) : path;
	QFile file(bashrc);
	if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		static const QRegularExpression kExport(QStringLiteral("^\\s*export\\s+WM_PROJECT_VERSION=([^\\s;#]+)"),
		                                        QRegularExpression::MultilineOption);
		const QRegularExpressionMatch match = kExport.match(QString::fromUtf8(file.readAll()));
		if (match.hasMatch())
			text = match.captured(1).remove(QLatin1Char('"')).remove(QLatin1Char('\''));
	}
	if (text.isEmpty()) {
		static const QRegularExpression kDirectory(QStringLiteral("OpenFOAM-(v?\\d+)"));
		const QRegularExpressionMatch match = kDirectory.match(info.absoluteFilePath());
		if (match.hasMatch())
			text = match.captured(1);
	}
	static const QRegularExpression esi(QStringLiteral("^v\\d+$"));
	static const QRegularExpression foundation(QStringLiteral("^\\d+$"));
	if (esi.match(text).hasMatch())
		variant = Variant::Esi;
	else if (foundation.match(text).hasMatch())
		variant = Variant::Foundation;
	else
		return false;
	version = QVersionNumber::fromString(text.startsWith(QLatin1Char('v')) ? text.mid(1) : text);
	return true;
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
	    name, m_environment.value(QStringLiteral("PATH")).split(QDir::listSeparator(), Qt::SkipEmptyParts));
}

QString FoamEnvironment::start(QProcess *process, const Command &command) const {
	process->setProcessEnvironment(m_environment);

	// An unknown program is started by name, so it fails with "could not start"
	QString program = programPath(command.program);
	if (program.isEmpty())
		program = command.program;

	if (command.processors > 1) {
		// --oversubscribe: Open MPI counts physical cores, not threads
		const bool windows = m_layout == Layout::Windows;
		const QString launcher = windows ? QStringLiteral("mpiexec") : QStringLiteral("mpirun");
		const QStringList mpiArguments =
		    windows ? QStringList{QStringLiteral("-n"), QString::number(command.processors)}
		            : QStringList{QStringLiteral("--oversubscribe"), QStringLiteral("-np"),
		                          QString::number(command.processors)};
		const QString launcherPath = programPath(launcher);
		process->start(launcherPath.isEmpty() ? launcher : launcherPath,
		               mpiArguments + QStringList{program} + command.arguments);
		return (QStringList{launcher} + mpiArguments + QStringList{command.program} + command.arguments)
		    .join(QLatin1Char(' '));
	}

	process->start(program, command.arguments);
	return (QStringList{command.program} + command.arguments).join(QLatin1Char(' '));
}

void FoamEnvironment::stop(QProcess *process) {
#ifdef Q_OS_WIN
	// Console programs ignore terminate() on Windows, and mpiexec's ranks run under
	// its smpd: end the whole process tree
	QProcess::execute(QStringLiteral("taskkill"), {QStringLiteral("/PID"), QString::number(process->processId()),
	                                               QStringLiteral("/T"), QStringLiteral("/F")});
#else
	// The program itself, or mpirun, which passes SIGTERM on to its ranks
	process->terminate();
#endif
}
