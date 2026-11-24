#include "DictBuilder.h"

#include <algorithm>

DictNode &DictNode::set(const QString &key, const QString &value) {
  if (Entry *entry = find(key)) {
    entry->value = value;
    entry->dict.reset();
    entry->isList = false;
    entry->lines.clear();
    entry->items.clear();
  } else {
    m_entries.push_back({key, value, nullptr});
  }
  return *this;
}

DictNode &DictNode::set(const QString &key, double value) { return set(key, foamNumber(value)); }

DictNode &DictNode::setDefault(const QString &key, const QString &value) {
  if (!find(key))
    set(key, value);
  return *this;
}

DictNode &DictNode::setDefault(const QString &key, double value) { return setDefault(key, foamNumber(value)); }

DictNode &DictNode::remove(const QString &key) {
  m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(), [&key](const Entry &entry) { return entry.key == key; }),
                  m_entries.end());
  return *this;
}

DictNode &DictNode::setList(const QString &key, const QStringList &lines) {
  Entry *entry = find(key);
  if (!entry) {
    m_entries.push_back({key, {}, nullptr});
    entry = &m_entries.back();
  }
  entry->value.clear();
  entry->dict.reset();
  entry->items.clear();
  entry->isList = true;
  entry->lines = lines;
  return *this;
}

DictNode &DictNode::listItem(const QString &key, const QString &keyword) {
  Entry *entry = find(key);
  if (!entry) {
    m_entries.push_back({key, {}, nullptr});
    entry = &m_entries.back();
    entry->isList = true;
  }
  entry->items.push_back({keyword, std::make_unique<DictNode>()});
  return *entry->items.back().dict;
}

DictNode &DictNode::sub(const QString &key) {
  Entry *entry = find(key);
  if (!entry) {
    m_entries.push_back({key, {}, nullptr});
    entry = &m_entries.back();
  }
  if (!entry->dict) {
    entry->value.clear();
    entry->dict = std::make_unique<DictNode>();
  }
  return *entry->dict;
}

DictNode *DictNode::child(const QString &key) {
  Entry *entry = find(key);
  return entry ? entry->dict.get() : nullptr;
}

const DictNode *DictNode::child(const QString &key) const {
  const Entry *entry = find(key);
  return entry ? entry->dict.get() : nullptr;
}

QString DictNode::value(const QString &key) const {
  const Entry *entry = find(key);
  return entry && !entry->dict ? entry->value : QString();
}

bool DictNode::contains(const QString &key) const { return find(key) != nullptr; }

QStringList DictNode::keys() const {
  QStringList list;
  for (const Entry &entry : m_entries)
    list << entry.key;
  return list;
}

DictNode::Entry *DictNode::find(const QString &key) {
  for (Entry &entry : m_entries) {
    if (entry.key == key)
      return &entry;
  }
  return nullptr;
}

const DictNode::Entry *DictNode::find(const QString &key) const {
  for (const Entry &entry : m_entries) {
    if (entry.key == key)
      return &entry;
  }
  return nullptr;
}

DictFile &DictBuilder::file(const QString &path, const QString &foamClass, const QString &location) {
  auto it = m_files.find(path);
  if (it == m_files.end()) {
    DictFile file;
    file.path = path;
    file.foamClass = foamClass;
    file.location = location;
    it = m_files.emplace(path, std::move(file)).first;
  }
  return it->second;
}

DictFile *DictBuilder::find(const QString &path) {
  const auto it = m_files.find(path);
  return it == m_files.end() ? nullptr : &it->second;
}

const DictFile *DictBuilder::find(const QString &path) const {
  const auto it = m_files.find(path);
  return it == m_files.end() ? nullptr : &it->second;
}

bool DictBuilder::rename(const QString &from, const QString &to) {
  const auto it = m_files.find(from);
  if (it == m_files.end() || m_files.count(to) > 0)
    return false;
  DictFile file = std::move(it->second);
  m_files.erase(it);
  file.path = to;
  m_files.emplace(to, std::move(file));
  return true;
}

QStringList DictBuilder::paths() const {
  QStringList list;
  for (const auto &[path, file] : m_files)
    list << path;
  return list;
}

QString foamNumber(double value) { return QString::number(value, 'g', 12); }
