#ifndef DICTRENDERER_H
#define DICTRENDERER_H

#include <QObject>
#include <QString>

class DictRenderer: public QObject {
	Q_OBJECT

public:
	explicit DictRenderer(QObject * parent = nullptr);
	~DictRenderer();

};

#endif // !DICTRENDERER_H
