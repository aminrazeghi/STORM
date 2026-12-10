#pragma once

#include <QString>
#include <QStringList>

#include <array>

// Which way is up in a STEP file. STORM's up is +z; many CAD programs model with +y up
// (SolidWorks, Inventor, Creo), so their parts would lie on their backs here. A STEP file's
// header names the program that wrote it (FILE_NAME's originating system and preprocessor),
// and that program's up is the file's. Qt Core only.
namespace CadOrientation {

using Rotation = std::array<double, 9>;

// The program a STEP file came from, as its header says, and that program's up axis
// ("+y", "+z"), empty where it is not known (a program with no fixed up, such as Fusion 360,
// whose up is a preference, or one not in the list)
struct Origin {
  QString software;
  QString up;
  // The header's originating system and preprocessor, as written
  QString originatingSystem;
  QString preprocessor;
};

// From the start of a STEP file: its HEADER section, up to ENDSEC
Origin detect(const QString &stepFile);
Origin fromHeader(const QString &header);

// "+x", "-x", "+y", "-y", "+z", "-z"
bool validAxis(const QString &axis);
QStringList axes();

// A rotation (row-major 3 × 3, a turn by a quarter or a half about x or y) that takes axis to
// +z, and keeps the views of the two programs alike: a +y-up model's front, which faces +z
// there, faces -y here, STORM's front; identity for +z or an invalid axis
Rotation turnToZ(const QString &axis);
Rotation identity();
// A turn by degrees (90, -90, 180, 270) about the axis "x", "y", or "z", right-handed;
// identity for anything else
Rotation quarterTurn(const QString &about, int degrees);
bool isIdentity(const Rotation &rotation);
// a after b: b applied first
Rotation compose(const Rotation &a, const Rotation &b);
// The axis that rotation takes to +z ("+y" for turnToZ("+y"))
QString upBefore(const Rotation &rotation);

// "Y up" for "+y", "−Y up" for "-y"
QString describe(const QString &axis);

} // namespace CadOrientation
