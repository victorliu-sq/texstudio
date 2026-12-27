// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/plugin.h"

#include "plugin/autoreload.h"
#include "plugin/buildonsave.h"
#include "plugin/filespanel.h"
#include "plugin/linemarker.h"
#include "plugin/openfolder.h"
#include "plugin/quickopen.h"
#include "plugin/pdfname.h"
#include "plugin/pdfviewer.h"
#include "plugin/sentences.h"
#include "plugin/shortcuts.h"
#include "configmanager.h"
#include "editors.h"
#include "latexdocument.h"
#include "texstudio.h"

#include <QCoreApplication>
#include <QStatusBar>

TxsPlugin::TxsPlugin(Texstudio *window)
	: QObject(window)
	, txs(window)
{
	setObjectName(QStringLiteral("TxsPlugin"));
	// The automated tests save documents and press keys; they expect stock
	// behaviour and must not start builds.
	if (QCoreApplication::arguments().contains(QStringLiteral("--auto-tests")))
		return;

	// This build carries local changes; an update prompt would lead to a
	// stock TeXstudio that lacks them.
	txs->configManager.autoUpdateCheck = false;

	installShortcuts(this);
	enableAutoReload(this);
	enableProjectPdfName();
	new FilesPanel(this);
	new PdfViewerTweaks(this);
	new OpenFolder(this);
	new QuickOpen(this);
	new LineMarker(this);
	new Sentences(this);
	buildOnSave = new BuildOnSave(this);
}

void TxsPlugin::afterUserSave()
{
	if (buildOnSave)
		buildOnSave->afterUserSave();
}

ConfigManager &TxsPlugin::config() const { return txs->configManager; }
BuildManager &TxsPlugin::builds() const { return txs->buildManager; }
LatexDocuments &TxsPlugin::documents() const { return txs->documents; }
Editors *TxsPlugin::editors() const { return txs->editors; }
LatexEditorView *TxsPlugin::currentEditorView() const { return txs->currentEditorView(); }
QTreeView *TxsPlugin::filesView() const { return txs->fileView; }
QFileSystemModel *TxsPlugin::filesModel() const { return txs->fileExplorerModel; }
QDockWidget *TxsPlugin::filesDock() const { return txs->fileExplorerDockWidget; }
QAction *TxsPlugin::sidePanelAction() const { return txs->m_toggleDocksAction; }
QAction *TxsPlugin::managedAction(const QString &id) const { return txs->configManager.getManagedAction(id); }

LatexDocument *TxsPlugin::mainDocument() const { return txs->documents.masterDocument; }
void TxsPlugin::setMainDocument(LatexDocument *document) const { txs->setExplicitRootDocument(document); }
LatexEditorView *TxsPlugin::editorViewForFile(const QString &fileName) const { return txs->getEditorViewFromFileName(fileName); }
void TxsPlugin::closeEditor(LatexEditorView *view) const { txs->editors->requestCloseEditor(view); }
void TxsPlugin::closeAllFiles() const { txs->fileCloseAll(); }
QWidget *TxsPlugin::dialogParent() const { return txs; }
QString TxsPlugin::fileFilters() const { return txs->fileFilters; }
void TxsPlugin::buildNow() const
{
	if (buildOnSave)
		buildOnSave->buildAndView();
}

void TxsPlugin::focusEditor() const { txs->focusEditor(); }
void TxsPlugin::openFromFiles(const QModelIndex &index) const { txs->openFromExplorer(index); }
LatexEditorView *TxsPlugin::load(const QString &fileName) const { return txs->load(fileName); }
bool TxsPlugin::runCommand(const QString &command) const { return txs->runCommand(command); }
void TxsPlugin::showStatusMessage(const QString &message, int milliseconds) const { txs->statusBar()->showMessage(message, milliseconds); }
