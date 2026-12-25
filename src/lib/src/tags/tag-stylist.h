#ifndef TAG_STYLIST_H
#define TAG_STYLIST_H

#include <QColor>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>


class Profile;
class Tag;

class TagStylist
{
	public:
		explicit TagStylist(Profile *profile);
		QStringList stylished(QList<Tag> tags, bool count = false, bool noUnderscores = false, const QString &sort = "", bool dark = false) const;
		QString stylished(const Tag &tag, const QMap<QString, QString> &styles, bool count = false, bool noUnderscores = false) const;

		QString styleKey(const Tag &tag) const;
		QColor color(const QString &key) const;
		static const QStringList &styleKeys();

	private:
		Profile *m_profile;
};

#endif // TAG_STYLIST_H
