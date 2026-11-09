#ifndef SNAPSHOT_H
#define SNAPSHOT_H

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * Snapshot — what an operation may change, saved before it runs: entries of the
 * project's .foam document, by path ("geometry", "snappyHexMesh/location"), and
 * files or directories of the project, by path relative to the project directory.
 *
 * A file is copied into the snapshot, moved there (for one the operation deletes,
 * which costs nothing within one file system), or noted as absent, so that undoing
 * removes what the operation created.
 */
class Snapshot {
public:
  enum class Kept { Copied, Moved, Absent };
  struct File {
    QString path; // relative to the project directory
    Kept kept = Kept::Absent;
  };

  // Into directory, which must not exist yet. False, with error, if something could
  // not be kept; what was moved is then back where it was.
  bool capture(const QString &directory, const QString &projectDirectory, const QJsonObject &document,
               const QStringList &documentPaths, const QStringList &copied, const QStringList &moved, QString *error);
  // Puts the files back, removing what is at their paths now, and gives the document
  // entries to restore as {path: value}, a missing value being one to remove
  bool restoreFiles(const QString &projectDirectory, QString *error) const;
  QJsonObject documentEntries() const { return m_document; }
  QStringList documentPaths() const { return m_documentPaths; }
  // Deletes the snapshot's directory
  void discard() const;

  QString directory() const { return m_directory; }
  QVector<File> files() const { return m_files; }

  QJsonObject toJson() const;
  static Snapshot fromJson(const QString &directory, const QJsonObject &json);

  // The value at a document path such as "snappyHexMesh/location"; undefined if none
  static QJsonValue valueAt(const QJsonObject &document, const QString &path);
  // Sets or, for an undefined value, removes it
  static void setValueAt(QJsonObject &document, const QString &path, const QJsonValue &value);

private:
  QString m_directory;
  QJsonObject m_document; // path → value; a path left out of it had none
  QStringList m_documentPaths;
  QVector<File> m_files;
};

namespace FileTree {
// Copies a file or a directory with everything in it
bool copy(const QString &from, const QString &to);
// Renames, or copies and deletes across file systems
bool move(const QString &from, const QString &to);
// A file or a directory with everything in it; true if nothing is left
bool remove(const QString &path);
} // namespace FileTree

#endif // !SNAPSHOT_H
