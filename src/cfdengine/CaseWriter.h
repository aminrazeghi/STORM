#ifndef CASEWRITER_H
#define CASEWRITER_H

#include <QByteArray>
#include <QString>

/**
 * CaseWriter — writes generated files into a case without losing manual edits.
 * The project records a hash of each file it generated; a file on disk that no
 * longer matches it was changed by someone else.
 */
QString contentHash(const QByteArray &contents);

/** What writing contents to relativePath would destroy, as a readable change
 *  summary. Empty if the file is missing, already has these contents, or still
 *  matches recordedHash. */
QString overwriteConflict(const QString &caseDirectory, const QString &relativePath,
                          const QByteArray &contents, const QString &recordedHash);

/** Atomically writes the file. Returns false and sets error on failure. */
bool writeCaseFile(const QString &caseDirectory, const QString &relativePath,
                   const QByteArray &contents, QString *error);

class DictBuilder;

/** Writes every file of a generated case, rendered by renderFoamDictionary. Stops at
 *  the first failure, returning false and setting error. */
bool writeDictionaries(const QString &caseDirectory, const DictBuilder &builder, QString *error);

// Replaces the case's 0 with a copy of its 0.orig, as OpenFOAM's restore0Dir does: the
// starting fields as Ryujin wrote them, before setFields or potentialFoam rewrites them
// (Command::restoreInitialFields). False, with error, if there is no 0.orig or a copy fails.
bool restoreInitialFields(const QString &caseDirectory, QString *error);

#endif // !CASEWRITER_H
