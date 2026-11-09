#ifndef RYUJINBANNER_H
#define RYUJINBANNER_H

#include <QString>
#include <QStringList>

// The Ryujin wordmark (icons/ryujin_logo.txt), heading the text files Ryujin writes
// for people to read: an export's Allrun and README, and the header comment of every
// OpenFOAM dictionary. Each line starts with prefix, "# " for a shell script, so it
// stays a comment. It holds no "*/", so it can sit inside a C comment.
inline QStringList ryujinBanner(const QString &prefix = {}) {
  static const char *const lines[] = {
    u8" ██████╗  ██╗   ██╗ ██╗   ██╗      ██╗ ██╗ ███╗   ██╗",
    u8" ██╔══██╗ ╚██╗ ██╔╝ ██║   ██║      ██║ ██║ ████╗  ██║",
    u8" ██████╔╝  ╚████╔╝  ██║   ██║      ██║ ██║ ██╔██╗ ██║",
    u8" ██╔══██╗   ╚██╔╝   ██║   ██║ ██   ██║ ██║ ██║╚██╗██║",
    u8" ██║  ██║    ██║    ╚██████╔╝ ╚█████╔╝ ██║ ██║ ╚████║",
    u8" ╚═╝  ╚═╝    ╚═╝     ╚═════╝   ╚════╝  ╚═╝ ╚═╝  ╚═══╝",
  };
  QStringList banner;
  for (const char *line : lines)
    banner << prefix + QString::fromUtf8(line);
  return banner;
}

#endif // !RYUJINBANNER_H
