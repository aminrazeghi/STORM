#ifndef CONSOLELINES_H
#define CONSOLELINES_H

#include <QAbstractListModel>
#include <QStringList>

/**
 * The Console's text as lines, for a ListView that makes items only for the lines on
 * screen: a TextArea holding a solver's output rebuilt and uploaded the geometry of all
 * of it on every line added, which kept the render thread, and the window waiting on
 * it, busy while a case ran. Text is appended in pieces that may end inside a line,
 * which the last row then holds until it is finished. Only the last kMaxLines are kept;
 * the logs have all of it.
 */
class ConsoleLines : public QAbstractListModel {
  Q_OBJECT
  Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
  static constexpr int kMaxLines = 5000;
  // Lines are dropped this many at a time once past kMaxLines, so rarely
  static constexpr int kDropLines = 1000;
  enum Role { TextRole = Qt::UserRole + 1 };

  explicit ConsoleLines(QObject *parent = nullptr);

  int rowCount(const QModelIndex &parent = QModelIndex()) const override;
  QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;

  void append(const QString &text);
  void clear();
  // Every line kept, joined, as the Console's Copy All takes it
  Q_INVOKABLE QString text() const;

signals:
  void countChanged();

private:
  QStringList m_lines;
  // Whether the last line is still being written: the text so far ended inside it
  bool m_open = false;
};

#endif // CONSOLELINES_H
