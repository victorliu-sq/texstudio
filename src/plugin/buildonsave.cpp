// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/buildonsave.h"

#include "buildmanager.h"
#include "latexdocument.h"
#include "latexeditorview.h"
#include "plugin/plugin.h"
#include "plugin/rootfinder.h"
#include "qeditor.h"

#include <QAction>
#include <QDir>
#include <QFileInfo>
#include <QTimer>

BuildOnSave::BuildOnSave(TxsPlugin *host)
	: QObject(host)
	, plugin(host)
{
	// Runs after the action's own fileSave() slot, which was connected first.
	if (QAction *save = plugin->managedAction(QStringLiteral("main/file/save"))) {
		connect(save, &QAction::triggered, this, &BuildOnSave::afterUserSave);
		// TeXstudio disables Save while the document has no changes, which
		// would also switch off its shortcut: saving has to build every time.
		auto keepEnabled = [this, save] {
			if (!save->isEnabled() && plugin->currentEditorView())
				save->setEnabled(true);
		};
		connect(save, &QAction::changed, this, keepEnabled);
		QTimer::singleShot(0, this, keepEnabled);
	}

	QTimer::singleShot(1500, this, [this] { buildWhenReady(15); });
}

void BuildOnSave::afterUserSave()
{
	buildAndView();
}

void BuildOnSave::buildWhenReady(int attemptsLeft)
{
	// While a session is still loading, the main file of a chapter is not
	// known yet; try again instead of building the chapter on its own.
	if (buildAndView() || attemptsLeft <= 0)
		return;
	QTimer::singleShot(1000, this, [this, attemptsLeft] { buildWhenReady(attemptsLeft - 1); });
}

/*!
 * Make sure a main file is fixed and that fileName belongs to its project.
 * Returns false when there is nothing to build for this file: either no main
 * file could be found yet, or the file lies outside the fixed project.
 */
bool BuildOnSave::fixMainFile(const QString &fileName)
{
	if (!plugin->mainDocument()) {
		if (!ensureRootDocument(plugin))
			return false;
		LatexEditorView *view = plugin->currentEditorView();
		LatexDocument *root = view ? plugin->documents().getRootDocumentForDoc(view->document) : nullptr;
		if (!root || root->getFileName().isEmpty())
			return false;
		plugin->setMainDocument(root);
		plugin->showStatusMessage(tr("Main file: %1").arg(QDir::toNativeSeparators(root->getFileName())), 5000);
	}
	const QFileInfo mainFile(plugin->mainDocument()->getFileName());
	const QString projectDir = mainFile.absolutePath() + QLatin1Char('/');
	if (QFileInfo(fileName).absoluteFilePath().startsWith(projectDir))
		return true;
	plugin->showStatusMessage(tr("Not built: this file is outside the project of %1. To switch, right-click a main file in Files and choose Set as Main File.")
	                              .arg(mainFile.fileName()), 8000);
	return false;
}

/*!
 * Run Build & View for the current TeX document. Returns true when a build
 * was started or was not needed (every save builds, changed or not), false when it could not be started yet.
 */
bool BuildOnSave::buildAndView()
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
	if (!fixMainFile(fileName))
		return plugin->mainDocument() != nullptr;

	plugin->runCommand(BuildManager::CMD_QUICK);
	return true;
}
