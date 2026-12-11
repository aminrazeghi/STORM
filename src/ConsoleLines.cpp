#include "ConsoleLines.h"

ConsoleLines::ConsoleLines(QObject *parent) : QAbstractListModel(parent) {}

int ConsoleLines::rowCount(const QModelIndex &parent) const { return parent.isValid() ? 0 : int(m_lines.size()); }

QVariant ConsoleLines::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() >= m_lines.size())
    return {};
  if (role == TextRole || role == Qt::DisplayRole)
    return m_lines.at(index.row());
  return {};
}

QHash<int, QByteArray> ConsoleLines::roleNames() const { return {{TextRole, "text"}}; }

void ConsoleLines::append(const QString &text) {
  if (text.isEmpty())
    return;
  QStringList pieces = text.split(QLatin1Char('\n'));
  // Text ending in a newline leaves an empty piece: no line is open after it
  const bool endsOpen = !pieces.last().isEmpty();
  if (!endsOpen)
    pieces.removeLast();
  if (pieces.isEmpty()) {
    m_open = false;
    return;
  }
  // The first piece finishes the open line
  if (m_open && !m_lines.isEmpty()) {
    m_lines.last() += pieces.takeFirst();
    const QModelIndex last = index(int(m_lines.size()) - 1);
    emit dataChanged(last, last, {TextRole});
  }
  if (!pieces.isEmpty()) {
    const int first = int(m_lines.size());
    beginInsertRows({}, first, first + int(pieces.size()) - 1);
    m_lines += pieces;
    endInsertRows();
  }
  m_open = endsOpen;
  if (m_lines.size() > kMaxLines + kDropLines) {
    const int drop = int(m_lines.size()) - kMaxLines;
    beginRemoveRows({}, 0, drop - 1);
    m_lines.remove(0, drop);
    endRemoveRows();
  }
  emit countChanged();
}

void ConsoleLines::clear() {
  beginResetModel();
  m_lines.clear();
  m_open = false;
  endResetModel();
  emit countChanged();
}

QString ConsoleLines::text() const {
  QString all = m_lines.join(QLatin1Char('\n'));
  if (!m_open && !all.isEmpty())
    all += QLatin1Char('\n');
  return all;
}
