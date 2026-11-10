#ifndef ZIPARCHIVE_H
#define ZIPARCHIVE_H

#include <QString>

/**
 * ZipArchive — writes a folder as a .zip file, with no tool or library beyond Qt, so it
 * works the same on Windows, which has no zip command.
 *
 * Each file is deflated (zlib through qCompress) unless that makes it larger, and keeps
 * its Unix permissions, so Allrun stays executable once unzipped on a cluster. The
 * entries are under the folder's own name: export-hpc.zip holds export-hpc/Allrun.
 * There is no ZIP64: a file or the archive over 4 GiB is refused.
 */
namespace ZipArchive {

bool writeFolder(const QString &folder, const QString &zipFile, QString *error);

} // namespace ZipArchive

#endif // !ZIPARCHIVE_H
