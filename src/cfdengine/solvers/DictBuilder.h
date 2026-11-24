#ifndef DICTBUILDER_H
#define DICTBUILDER_H

#include <QString>
#include <QStringList>

#include <map>
#include <memory>
#include <vector>

/**
 * DictNode — the entries of an OpenFOAM dictionary, in the order they were first
 * set. A value is the text after the keyword, without the semicolon, such as
 * "uniform (10 0 0)" or "GAMG"; an entry holds either a value or a sub-dictionary.
 */
class DictNode {
public:
  // An item of a list of dictionaries, such as setFieldsDict's "boxToCell { ... }"
  struct ListItem {
    QString keyword;
    std::unique_ptr<DictNode> dict;
  };
  struct Entry {
    QString key;
    QString value;
    std::unique_ptr<DictNode> dict;
    // A list, written "key ( ... );": of lines, or of keyword-and-dictionary items
    bool isList = false;
    QStringList lines;
    std::vector<ListItem> items;
  };

  // Replaces the entry's value, or appends it
  DictNode &set(const QString &key, const QString &value);
  DictNode &set(const QString &key, double value);
  // Sets the value only if the entry is missing, so what a module chose stays
  DictNode &setDefault(const QString &key, const QString &value);
  DictNode &setDefault(const QString &key, double value);
  // The sub-dictionary of this name, created if missing
  DictNode &sub(const QString &key);
  // Removes the entry of this key, if any
  DictNode &remove(const QString &key);
  // A list of lines, replacing any entry of this key
  DictNode &setList(const QString &key, const QStringList &lines);
  // Appends a dictionary item to the list of this key, created if missing
  DictNode &listItem(const QString &key, const QString &keyword);

  const DictNode *child(const QString &key) const;
  DictNode *child(const QString &key);
  // The value of a plain entry, or empty
  QString value(const QString &key) const;
  bool contains(const QString &key) const;
  QStringList keys() const;
  const std::vector<Entry> &entries() const { return m_entries; }
  bool isEmpty() const { return m_entries.empty(); }

private:
  Entry *find(const QString &key);
  const Entry *find(const QString &key) const;

  std::vector<Entry> m_entries;
};

/**
 * DictFile — one file of a case, relative to the case directory, such as
 * "system/fvSolution" or "0/U".
 */
struct DictFile {
  QString path;
  // The FoamFile header's class: dictionary, volScalarField, volVectorField, ...
  QString foamClass = QStringLiteral("dictionary");
  // The header's location, such as "0" or "constant"; empty to leave it out
  QString location;
  DictNode root;

  // The file's name, which is the header's object
  QString object() const { return path.section(QLatin1Char('/'), -1); }
};

/**
 * DictBuilder — the files of a case being generated. Solver families and physics
 * modules each contribute entries, including to shared files such as fvSchemes and
 * fvSolution, which no one of them owns. DictRenderer turns each file into text.
 */
class DictBuilder {
public:
  // The file at this path, created with this class and location if missing
  DictFile &file(const QString &path, const QString &foamClass = QStringLiteral("dictionary"),
                 const QString &location = {});
  const DictFile *find(const QString &path) const;
  DictFile *find(const QString &path);
  bool contains(const QString &path) const { return find(path) != nullptr; }
  QStringList paths() const;
  // Moves a file to another path, keeping its header's location; false if there is none
  // there or a file is at the new path already
  bool rename(const QString &from, const QString &to);
  void clear() { m_files.clear(); }
  bool isEmpty() const { return m_files.empty(); }

private:
  std::map<QString, DictFile> m_files;
};

/** A number as OpenFOAM reads it, as short as it can be: 1e-05, 0.9, 2000. */
QString foamNumber(double value);

#endif // !DICTBUILDER_H
