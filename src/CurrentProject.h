#ifndef CURRENTPROJECT_H
#define CURRENTPROJECT_H

#include <QObject>
#include <QString>

class CurrentProject : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString projectPath READ projectPath WRITE setProjectPath NOTIFY projectPathChanged)
    Q_PROPERTY(QString solver READ solver WRITE setSolver NOTIFY solverChanged)

public:
    explicit CurrentProject(QObject *parent = nullptr);
    static CurrentProject& instance();

    QString projectPath() const;
    void setProjectPath(const QString &projectPath);

    QString solver() const;
    void setSolver(const QString &solver);

    Q_INVOKABLE void createProject(const QString &path, const QString &solver);
    Q_INVOKABLE bool directoryExists(const QString &path) const;

signals:
    void projectPathChanged();
    void solverChanged();

private:
    QString m_projectPath;
    QString m_solver;
};

#endif // CURRENTPROJECT_H
