// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/buildonsave.h"

#include "buildmanager.h"
#include "latexeditorview.h"
#include "plugin/plugin.h"
#include "plugin/rootfinder.h"
#include "qeditor.h"
#ifndef NO_POPPLER_PREVIEW
#include "pdfviewer/PDFDocument.h"
#endif

#include <QAction>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QTimer>

BuildOnSave::BuildOnSave(TxsPlugin *host)
	: QObject(host)
	, plugin(host)
{
	// Runs after the action's own fileSave() slot, which was connected first.
	if (QAction *save = plugin->managedAction(QStringLiteral("main/file/save")))
		connect(save, &QAction::triggered, this, &BuildOnSave::afterUserSave);

	QTimer::singleShot(1500, this, [this] { buildWhenReady(15); });
}

void BuildOnSave::afterUserSave()
{
	buildAndView(true);
}

void BuildOnSave::buildWhenReady(int attemptsLeft)
{
	// While a session is still loading, the main file of a chapter is not
	// known yet; try again instead of building the chapter on its own.
	if (buildAndView(false) || attemptsLeft <= 0)
		return;
	QTimer::singleShot(1000, this, [this, attemptsLeft] { buildWhenReady(attemptsLeft - 1); });
}

/*!
 * Run Build & View for the current TeX document. Returns true when a build
 * was started or was not needed, false when it could not be started yet.
 */
bool BuildOnSave::buildAndView(bool onlyIfChanged)
{
	LatexEditorView *view = plugin->currentEditorView();
	if (!view || !view->editor)
		return false;
	const QString fileName = view->editor->fileName();
	const QString suffix = QFileInfo(fileName).suffix().toLower();
	if (suffix != QLatin1String("tex") && suffix != QLatin1String("ltx"))
		return true;
	// A cancelled or failed save leaves the document modified: nothing to build.
	if (view->editor->isContentModified())
		return true;
	if (plugin->builds().busyRunningCommands())
		return false;
	if (!ensureRootDocument(plugin))
		return false;

	const QByteArray text = QCryptographicHash::hash(view->editor->text().toUtf8(), QCryptographicHash::Sha1);
	bool viewerOpen = false;
#ifndef NO_POPPLER_PREVIEW
	viewerOpen = !PDFDocument::documentList().isEmpty();
#endif
	if (onlyIfChanged && viewerOpen && builtText.value(fileName) == text)
		return true;
	builtText.insert(fileName, text);
	plugin->runCommand(BuildManager::CMD_QUICK);
	return true;
}
