// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/pdfname.h"

#include "buildmanager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

// Keep this rule the same as named_pdf() in txs-build.sh.
static QString projectPdfName(const QString &compiledFilename, const QFileInfo &mainFile)
{
	const QString mainName = mainFile.completeBaseName();
	if (compiledFilename != mainName + QLatin1String(".pdf"))
		return QString();

	QString title;
	QFile source(mainFile.absoluteFilePath());
	if (source.open(QIODevice::ReadOnly | QIODevice::Text)) {
		static const QRegularExpression magic(QStringLiteral("^%\\s*![Tt][Ee][Xx]\\s*pdfname\\s*=\\s*(.*)$"));
		for (int line = 0; line < 20 && !source.atEnd() && title.isEmpty(); line++) {
			const QRegularExpressionMatch match = magic.match(QString::fromUtf8(source.readLine()).trimmed());
			if (match.hasMatch())
				title = match.captured(1);
		}
	}
	if (title.isEmpty())
		title = mainFile.absoluteDir().dirName();

	QString name;
	const QList<uint> characters = title.trimmed().toUcs4();
	for (uint character : characters) {
		if (QChar::isLetterOrNumber(character))
			name += QString::fromUcs4(reinterpret_cast<const char32_t *>(&character), 1);
		else
			name += QLatin1Char('_');
	}
	if (name.isEmpty() || name == mainName)
		return QString();
	return name + QLatin1String(".pdf");
}

void enableProjectPdfName()
{
	BuildManager::compiledFileAlias = &projectPdfName;
}
