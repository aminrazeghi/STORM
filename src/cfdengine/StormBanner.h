#ifndef STORMBANNER_H
#define STORMBANNER_H

#include <QString>
#include <QStringList>

// The STORM wordmark (icons/storm_logo.txt), heading the text files STORM writes
// for people to read: an export's Allrun and README, and the header comment of every
// OpenFOAM dictionary. Each line starts with prefix, "# " for a shell script, so it
// stays a comment. It holds no "*/", so it can sit inside a C comment.
inline QStringList stormBanner(const QString &prefix = {}) {
  static const char *const lines[] = {
    u8" ███████╗ ████████╗  ██████╗  ██████╗  ███╗   ███╗",
    u8" ██╔════╝ ╚══██╔══╝ ██╔═══██╗ ██╔══██╗ ████╗ ████║",
    u8" ███████╗    ██║    ██║   ██║ ██████╔╝ ██╔████╔██║",
    u8" ╚════██║    ██║    ██║   ██║ ██╔══██╗ ██║╚██╔╝██║",
    u8" ███████║    ██║    ╚██████╔╝ ██║  ██║ ██║ ╚═╝ ██║",
    u8" ╚══════╝    ╚═╝     ╚═════╝  ╚═╝  ╚═╝ ╚═╝     ╚═╝",
  };
  QStringList banner;
  for (const char *line : lines)
    banner << prefix + QString::fromUtf8(line);
  return banner;
}

#endif // !STORMBANNER_H
