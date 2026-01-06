#ifndef PROJECTVIEITEMMODEL_H
#define PROJECTVIEITEMMODEL_H

#include <QStandardItemModel>

class ProjectViewItemModel
{
public:
    static void setup(QStandardItemModel* model);

private:
    static QStandardItem* createNode(const QString& text, const QString& iconPath);
};

#endif //  PROJECTVIEITEMMODEL_H
