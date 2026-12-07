// SPDX-License-Identifier: GPL-2.0-or-later
#include "custom/txscustom.h"

#include "buildmanager.h"
#include "configmanager.h"
#include "latexdocument.h"
#include "latexeditorview.h"
#include "qeditor.h"
#include "texstudio.h"
#ifndef NO_POPPLER_PREVIEW
#include "pdfviewer/PDFDocument.h"
#endif

#include <QAction>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QStatusBar>
#include <QTreeView>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

namespace {

const int textSelectionTool = 3; // kSelectText in PDFDocument.cpp

bool hasDocumentClass(const QString &fileName)
{
	QFile file(fileName);
	return !fileName.isEmpty() && file.open(QIODevice::ReadOnly) && file.readAll().contains("\\documentclass");
}

bool isTexFile(const QString &fileName)
{
	const QString suffix = QFileInfo(fileName).suffix().toLower();
	return suffix == QLatin1String("tex") || suffix == QLatin1String("ltx");
}

} // namespace

TxsCustom::TxsCustom(Texstudio *texstudio)
	: QObject(texstudio)
	, txs(texstudio)
	// The automated tests save documents and must not start builds.
	, enabled(!QCoreApplication::arguments().contains(QStringLiteral("--auto-tests")))
{
	setObjectName(QStringLiteral("TxsCustom"));
	if (!enabled)
		return;

	setupShortcuts();

	// Escape is pressed constantly in Vim mode; it must not close the preview.
	txs->configManager.useEscForClosingEmbeddedViewer = false;

	// Runs after the action's own fileSave() slot, which was connected first.
	if (QAction *save = txs->configManager.getManagedAction(QStringLiteral("main/file/save")))
		connect(save, &QAction::triggered, this, &TxsCustom::afterUserSave);

	// PDF viewers are created on demand; catch them when they are first shown.
	qApp->installEventFilter(this);

	QTimer::singleShot(0, this, [this] {
		if (txs->fileExplorerDockWidget)
			txs->fileExplorerDockWidget->raise();
	});
	QTimer::singleShot(1500, this, [this] { buildWhenReady(15); });
}

void TxsCustom::setupShortcuts()
{
	// Cmd-Shift-E goes to the Files tree, and closes the side panel when the
	// tree already has the focus. It was \emph's shortcut, so take it away
	// from whatever else holds it.
	const QKeySequence filesShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_E);
	const QList<QAction *> actions = txs->findChildren<QAction *>();
	for (QAction *action : actions) {
		QList<QKeySequence> shortcuts = action->shortcuts();
		if (shortcuts.removeAll(filesShortcut) > 0)
			action->setShortcuts(shortcuts);
	}
	auto *files = new QAction(tr("Go to Files"), this);
	files->setShortcut(filesShortcut);
	connect(files, &QAction::triggered, this, &TxsCustom::focusOrCloseFiles);
	txs->addAction(files);
	if (txs->fileView)
		txs->fileView->installEventFilter(this);

	// Cmd-Return shows the PDF at the cursor, in addition to F7.
	if (QAction *view = txs->configManager.getManagedAction(QStringLiteral("main/tools/view"))) {
		QList<QKeySequence> shortcuts = view->shortcuts();
		for (const QKeySequence &extra : {QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)}) {
			if (!shortcuts.contains(extra))
				shortcuts << extra;
		}
		view->setShortcuts(shortcuts);
	}
}

void TxsCustom::afterUserSave()
{
	if (enabled)
		buildAndView(true);
}

void TxsCustom::buildWhenReady(int attemptsLeft)
{
	// While a session is still loading, the root of a chapter is not known
	// yet; try again instead of building the chapter on its own.
	if (buildAndView(false) || attemptsLeft <= 0)
		return;
	QTimer::singleShot(1000, this, [this, attemptsLeft] { buildWhenReady(attemptsLeft - 1); });
}

/*!
 * Run Build & View for the current TeX document. Returns true when a build
 * was started or was not needed, false when it could not be started yet.
 */
bool TxsCustom::buildAndView(bool onlyIfChanged)
{
	LatexEditorView *view = txs->currentEditorView();
	if (!view || !view->editor)
		return false;
	const QString fileName = view->editor->fileName();
	if (!isTexFile(fileName))
		return true;
	// A cancelled or failed save leaves the document modified: nothing to build.
	if (view->editor->isContentModified())
		return true;
	if (txs->buildManager.busyRunningCommands())
		return false;
	if (!ensureRootDocument())
		return false;

	const QByteArray text = QCryptographicHash::hash(view->editor->text().toUtf8(), QCryptographicHash::Sha1);
	bool viewerOpen = false;
#ifndef NO_POPPLER_PREVIEW
	viewerOpen = !PDFDocument::documentList().isEmpty();
#endif
	if (onlyIfChanged && viewerOpen && builtText.value(fileName) == text)
		return true;
	builtText.insert(fileName, text);
	txs->runCommand(BuildManager::CMD_QUICK);
	return true;
}

/*!
 * Make sure the file that would be compiled is a complete document. A chapter
 * opened on its own is compiled through its main file: look for a .tex file
 * with \documentclass that includes it, in its directory and up to two levels
 * above, and load that file in the background.
 */
bool TxsCustom::ensureRootDocument()
{
	if (hasDocumentClass(txs->documents.getCompileFileName()))
		return true;

	LatexEditorView *current = txs->currentEditorView();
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

	txs->load(root);
	if (txs->editors->containsEditor(current))
		txs->editors->setCurrentEditor(current);
	// The link from chapter to root may only be known after parsing; the
	// caller retries when this still reports false.
	return hasDocumentClass(txs->documents.getCompileFileName());
}

void TxsCustom::focusOrCloseFiles()
{
	QTreeView *view = txs->fileView;
	QAction *sidePanel = txs->m_toggleDocksAction;
	if (!view || !sidePanel || !txs->fileExplorerDockWidget)
		return;
	if (sidePanel->isChecked() && view->hasFocus()) {
		sidePanel->setChecked(false);
		txs->focusEditor();
		return;
	}
	if (!sidePanel->isChecked())
		sidePanel->setChecked(true);
	txs->fileExplorerDockWidget->show();
	txs->fileExplorerDockWidget->raise();
	view->setFocus();
	// Start on the file being edited, or on the first entry.
	// Always show a selected row, so it is obvious that the tree has the
	// focus: the row used last time, else the file being edited, else the top.
	QTimer::singleShot(0, this, [this, view] {
		QModelIndex index = view->currentIndex();
		if (!index.isValid()) {
			if (LatexEditorView *editorView = txs->currentEditorView())
				index = txs->fileExplorerModel->index(editorView->editor->fileName());
		}
		if (!index.isValid() || view->visualRect(index).isEmpty())
			index = view->indexAt(QPoint(1, 1));
		if (index.isValid()) {
			view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
			view->scrollTo(index);
		}
	});
}

/*!
 * Keys in the Files tree: Escape returns to the editor, Return opens a file
 * or folds a folder, and typing letters jumps to the next visible entry whose
 * name contains them (names starting with them first). The typed text is
 * forgotten after a second without typing.
 */
bool TxsCustom::filesKeyPress(QKeyEvent *event)
{
	QTreeView *view = txs->fileView;
	if (event->key() == Qt::Key_Escape) {
		searchText.clear();
		txs->focusEditor();
		return true;
	}
	if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
		const QModelIndex index = view->currentIndex();
		if (!index.isValid())
			return true;
		if (txs->fileExplorerModel->isDir(index)) {
			view->setExpanded(index, !view->isExpanded(index));
		} else {
			txs->openFromExplorer(index);
			txs->focusEditor();
		}
		return true;
	}
	if (event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))
		return false;

	if (!searchTimer.isValid() || searchTimer.elapsed() > 1000)
		searchText.clear();
	if (event->key() == Qt::Key_Backspace && !searchText.isEmpty()) {
		searchText.chop(1);
	} else if (event->text().size() == 1 && event->text().at(0).isPrint()) {
		searchText += event->text();
	} else {
		return false; // arrows and the rest keep their normal meaning
	}
	searchTimer.restart();
	txs->statusBar()->showMessage(tr("Find file: %1").arg(searchText), 1500);
	if (searchText.isEmpty())
		return true;

	// Walk the visible rows from the current one, wrapping round once.
	QModelIndex start = view->currentIndex();
	if (!start.isValid())
		start = view->indexAt(QPoint(1, 1));
	QModelIndex containing;
	QModelIndex index = start;
	while (index.isValid()) {
		const QString name = index.data().toString();
		if (name.startsWith(searchText, Qt::CaseInsensitive)) {
			containing = index;
			break;
		}
		if (!containing.isValid() && name.contains(searchText, Qt::CaseInsensitive))
			containing = index;
		index = view->indexBelow(index);
		if (!index.isValid())
			index = view->indexAt(QPoint(1, 1)); // wrap to the top
		if (index == start)
			break;
	}
	if (containing.isValid()) {
		view->setCurrentIndex(containing);
		view->scrollTo(containing);
	}
	return true;
}

bool TxsCustom::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == txs->fileView) {
		if (event->type() == QEvent::KeyPress)
			return filesKeyPress(static_cast<QKeyEvent *>(event));
		// Escape is also the shortcut of TeXstudio's "close element" action;
		// claim it here so that it arrives as an ordinary key press.
		if (event->type() == QEvent::ShortcutOverride
		        && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
			event->accept();
			return true;
		}
	}
#ifndef NO_POPPLER_PREVIEW
	if (event->type() == QEvent::Show) {
		if (auto *viewer = qobject_cast<PDFDocument *>(watched))
			customizeViewer(viewer);
	} else if (event->type() == QEvent::MouseButtonDblClick) {
		// Double click in the PDF jumps to the matching source line.
		auto *page = qobject_cast<PDFWidget *>(watched);
		auto *mouse = static_cast<QMouseEvent *>(event);
		if (page && mouse->button() == Qt::LeftButton) {
			page->syncWindowClick(mouse->pos(), true);
			return true;
		}
	}
#endif
	return QObject::eventFilter(watched, event);
}

void TxsCustom::customizeViewer(PDFDocument *viewer)
{
#ifndef NO_POPPLER_PREVIEW
	auto *toolBar = viewer->findChild<QToolBar *>(QStringLiteral("toolBar"));
	if (!toolBar)
		return;
	QAction *build = nullptr;
	const QList<QAction *> actions = toolBar->actions();
	for (QAction *action : actions) {
		if (action->objectName().endsWith(QLatin1String("/build")))
			build = action;
	}
	if (!build)
		return;
	// The viewer hides its build button whenever it is embedded.
	build->setVisible(true);

	if (viewer->property("txsCustomized").toBool())
		return;
	viewer->setProperty("txsCustomized", true);

	build->setIconText(tr("Recompile"));
	build->setToolTip(tr("Recompile and refresh the preview"));
	if (auto *button = qobject_cast<QToolButton *>(toolBar->widgetForAction(build))) {
		button->setToolButtonStyle(Qt::ToolButtonTextOnly);
		button->setStyleSheet(QStringLiteral(
		    "QToolButton { background-color: #098842; color: white; font-weight: bold;"
		    " border-radius: 4px; padding: 3px 12px; margin: 2px 4px; }"
		    "QToolButton:hover { background-color: #0a9c4c; }"
		    "QToolButton:pressed { background-color: #077236; }"
		    "QToolButton:disabled { background-color: #5a5a5a; color: #c0c0c0; }"));
	}
	if (viewer->widget())
		viewer->widget()->setTool(textSelectionTool);
#else
	Q_UNUSED(viewer)
#endif
}
