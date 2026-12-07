// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/rootfinder.h"

#include "editors.h"
#include "latexdocument.h"
#include "latexeditorview.h"
#include "plugin/plugin.h"
#include "qeditor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

namespace {

bool hasDocumentClass(const QString &fileName)
{
	QFile file(fileName);
	return !fileName.isEmpty() && file.open(QIODevice::ReadOnly) && file.readAll().contains("\\documentclass");
}

} // namespace

bool ensureRootDocument(TxsPlugin *plugin)
{
	if (hasDocumentClass(plugin->documents().getCompileFileName()))
		return true;

	LatexEditorView *current = plugin->currentEditorView();
	if (!current || !current->editor)
		return false;
	const QFileInfo chapter(current->editor->fileName());
	const QRegularExpression includesChapter(
	    QStringLiteral("\\\\(input|include|subfile|subfileinclude)\\s*\\{[^}]*%1(\\.tex)?\\}")
	        .arg(QRegularExpression::escape(chapter.completeBaseName())));

	QDir dir = chapter.dir();
	QString root;
	for (int level = 0; level < 3 && root.isEmpty(); ++level) {
		const QFileInfoList candidates = dir.entryInfoList({QStringLiteral("*.tex")}, QDir::Files);
		for (const QFileInfo &candidate : candidates) {
			QFile file(candidate.absoluteFilePath());
			if (candidate == chapter || !file.open(QIODevice::ReadOnly))
				continue;
			const QString text = QString::fromUtf8(file.readAll());
			if (text.contains(QLatin1String("\\documentclass")) && includesChapter.match(text).hasMatch()) {
				root = candidate.absoluteFilePath();
				break;
			}
		}
		if (!dir.cdUp())
			break;
	}
	if (root.isEmpty())
		return false;

	plugin->load(root);
	if (plugin->editors()->containsEditor(current))
		plugin->editors()->setCurrentEditor(current);
	return hasDocumentClass(plugin->documents().getCompileFileName());
}
