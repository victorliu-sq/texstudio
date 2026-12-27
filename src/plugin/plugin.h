// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin
#define Header_TxsPlugin

#include <QObject>
#include <QString>

class BuildManager;
class BuildOnSave;
class ConfigManager;
class Editors;
class LatexDocument;
class LatexDocuments;
class LatexEditorView;
class QAction;
class QDockWidget;
class QFileSystemModel;
class QModelIndex;
class QTreeView;
class QWidget;
class Texstudio;

/*!
 * Entry point of the local additions in src/plugin.
 *
 * Upstream TeXstudio creates one TxsPlugin at the end of start-up and
 * declares it a friend; nothing else in upstream files knows about the
 * plugin. Each feature lives in its own file and reaches the main window
 * only through the accessors below, so this class is the single place that
 * depends on Texstudio's private members.
 *
 *  - buildonsave: build and view on save and at start-up, one fixed main file
 *  - rootfinder:  find the main file of a chapter opened on its own
 *  - pdfviewer:   Recompile button, double click to source, default tool
 *  - filespanel:  Command-Shift-E, type to find, Return, Escape, file menu
 *  - openfolder:  File > Open takes a folder, which switches to that project
 *  - quickopen:   Command-P: go to a recent file or a file of the project
 *  - linemarker:  a dot in front of every source line
 *  - sentences:   One Sentence per Line
 *  - shortcuts:   Command-Return to view, shortcut helpers
 *  - vim/:        the Vim key handling and registers
 */
class TxsPlugin : public QObject
{
	Q_OBJECT

public:
	explicit TxsPlugin(Texstudio *window);

	//! Call after the user saved a document (the Vim :w command does).
	void afterUserSave();

	// The parts of the main window that features use.
	Texstudio *window() const { return txs; }
	ConfigManager &config() const;
	BuildManager &builds() const;
	LatexDocuments &documents() const;
	Editors *editors() const;
	LatexEditorView *currentEditorView() const;
	QTreeView *filesView() const;
	QFileSystemModel *filesModel() const;
	QDockWidget *filesDock() const;
	QAction *sidePanelAction() const;
	QAction *managedAction(const QString &id) const;

	//! The main file every build compiles, or nullptr while none is fixed.
	LatexDocument *mainDocument() const;
	void setMainDocument(LatexDocument *document) const;
	LatexEditorView *editorViewForFile(const QString &fileName) const;
	void closeEditor(LatexEditorView *view) const;
	void closeAllFiles() const;
	QWidget *dialogParent() const;
	QString fileFilters() const;
	void buildNow() const;

	void focusEditor() const;
	void openFromFiles(const QModelIndex &index) const;
	LatexEditorView *load(const QString &fileName) const;
	bool runCommand(const QString &command) const;
	void showStatusMessage(const QString &message, int milliseconds) const;

private:
	Texstudio *txs;
	BuildOnSave *buildOnSave = nullptr;
};

#endif
