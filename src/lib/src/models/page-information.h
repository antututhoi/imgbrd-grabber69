#ifndef PAGE_INFORMATION_H
#define PAGE_INFORMATION_H

#include <QUrl>


struct PageInformation
{
	int page = 0;

	qulonglong minId = 0;
	qulonglong maxId = 0;
	QString minDate;
	QString maxDate;

	QUrl previousPage;
	QUrl nextPage;
};

#endif // PAGE_INFORMATION_H
