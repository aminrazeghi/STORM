#include "CurrentProject.h"
#include <QDir>

CurrentProject::CurrentProject(QObject *parent) : QObject(parent)
{
}

CurrentProject& CurrentProject::instance()
{
    static CurrentProject instance;
    return instance;
}

QString CurrentProject::projectPath() const
{
    return m_projectPath;
}

void CurrentProject::setProjectPath(const QString &projectPath)
{
    if (m_projectPath == projectPath)
        return;

    m_projectPath = projectPath;
    emit projectPathChanged();
}

QString CurrentProject::solver() const
{
    return m_solver;
}

void CurrentProject::setSolver(const QString &solver)
{
    if (m_solver == solver)
        return;

    m_solver = solver;
    emit solverChanged();
}

void CurrentProject::createProject(const QString &path, const QString &solver)
{
    setProjectPath(path);
    setSolver(solver);
    // Logic to create project files can be added here
}

bool CurrentProject::directoryExists(const QString &path) const
{
    if (path.isEmpty()) {
        return false;
    }
    
    QDir dir(path);
    return dir.exists();
}
