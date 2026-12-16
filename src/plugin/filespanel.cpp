// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/filespanel.h"

#include "latexdocument.h"
#include "latexeditorview.h"
#include "plugin/plugin.h"
#include "plugin/shortcuts.h"
#include "qeditor.h"
#include "texstudio.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QUrl>
#include <QFileSystemModel>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QTimer>
#include <QTreeView>

FilesPanel::FilesPanel(TxsPlugin *host)
	: QObject(host)
	, plugin(host)
{
	const QKeySequence shortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_E);
	releaseShortcut(plugin, shortcut);
	auto *action = new QAction(tr("Go to Files"), this);
	action->setShortcut(shortcut);
	connect(action, &QAction::triggered, this, &FilesPanel::focusOrClose);
	plugin->window()->addAction(action);

	if (QTreeView *view = plugin->filesView()) {
		view->installEventFilter(this);
		view->setSelectionMode(QAbstractItemView::ExtendedSelection);
		view->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(view, &QWidget::customContextMenuRequested, this, &FilesPanel::showMenu);
	}

	QTimer::singleShot(0, this, [this] {
		if (plugin->filesDock())
			plugin->filesDock()->raise();
	});
}

void FilesPanel::focusOrClose()
{
	QTreeView *view = plugin->filesView();
	QAction *sidePanel = plugin->sidePanelAction();
	if (!view || !sidePanel || !plugin->filesDock())
		return;
	if (sidePanel->isChecked() && view->hasFocus()) {
		sidePanel->setChecked(false);
		plugin->focusEditor();
		return;
	}
	if (!sidePanel->isChecked())
		sidePanel->setChecked(true);
	plugin->filesDock()->show();
	plugin->filesDock()->raise();
	view->setFocus();
	// Always show a selected row, so it is obvious that the tree has the
	// focus: the row used last time, else the file being edited, else the top.
	QTimer::singleShot(0, this, [this, view] {
		QModelIndex index = view->currentIndex();
		if (!index.isValid()) {
			if (LatexEditorView *editorView = plugin->currentEditorView())
				index = plugin->filesModel()->index(editorView->editor->fileName());
		}
		if (!index.isValid() || view->visualRect(index).isEmpty())
			index = view->indexAt(QPoint(1, 1));
		if (index.isValid()) {
			view->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
			view->scrollTo(index);
		}
	});
}

static bool isCopyPathChord(const QKeyEvent *event);

bool FilesPanel::keyPress(QKeyEvent *event)
{
	QTreeView *view = plugin->filesView();
	if (event->key() == Qt::Key_Escape) {
		searchText.clear();
		plugin->focusEditor();
		return true;
	}
	if (event->key() == Qt::Key_F2) {
		renameSelected();
		return true;
	}
	if (event->key() == Qt::Key_Backspace && (event->modifiers() & Qt::ControlModifier)) {
		trashSelected();
		return true;
	}
	if (isCopyPathChord(event)) {
		copySelectedPaths();
		return true;
	}
	if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
		const QModelIndex index = view->currentIndex();
		if (!index.isValid())
			return true;
		if (plugin->filesModel()->isDir(index)) {
			view->setExpanded(index, !view->isExpanded(index));
		} else {
			plugin->openFromFiles(index);
			plugin->focusEditor();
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
	plugin->showStatusMessage(tr("Find file: %1").arg(searchText), 1500);
	if (searchText.isEmpty())
		return true;

	// Walk the visible rows from the current one, wrapping round once.
	QModelIndex start = view->currentIndex();
	if (!start.isValid())
		start = view->indexAt(QPoint(1, 1));
	QModelIndex match;
	QModelIndex index = start;
	while (index.isValid()) {
		const QString name = index.data().toString();
		if (name.startsWith(searchText, Qt::CaseInsensitive)) {
			match = index;
			break;
		}
		if (!match.isValid() && name.contains(searchText, Qt::CaseInsensitive))
			match = index;
		index = view->indexBelow(index);
		if (!index.isValid())
			index = view->indexAt(QPoint(1, 1)); // wrap to the top
		if (index == start)
			break;
	}
	if (match.isValid()) {
		view->setCurrentIndex(match);
		view->scrollTo(match);
	}
	return true;
}

//! Option+Cmd+C (Ctrl+Alt+C elsewhere). With Option held macOS may report
//! the key as the character it types, so the physical key counts as well.
static bool isCopyPathChord(const QKeyEvent *event)
{
	const Qt::KeyboardModifiers wanted = Qt::ControlModifier | Qt::AltModifier;
	if ((event->modifiers() & (wanted | Qt::ShiftModifier | Qt::MetaModifier)) != wanted)
		return false;
	if (event->key() == Qt::Key_C)
		return true;
#ifdef Q_OS_MAC
	return event->nativeVirtualKey() == 8; // kVK_ANSI_C
#else
	return false;
#endif
}

void FilesPanel::copySelectedPaths()
{
	const QStringList paths = selectedPaths();
	if (paths.isEmpty())
		return;
	QApplication::clipboard()->setText(paths.join(QLatin1Char('\n')));
	plugin->showStatusMessage(paths.size() == 1 ? tr("Copied path: %1").arg(paths.first())
	                                            : tr("Copied %1 paths").arg(paths.size()), 3000);
}

QStringList FilesPanel::selectedPaths() const
{
	QStringList paths;
	const QModelIndexList rows = plugin->filesView()->selectionModel()->selectedRows();
	for (const QModelIndex &row : rows)
		paths << plugin->filesModel()->filePath(row);
	return paths;
}

//! Where New File and New Folder put their entry: the selected folder, the
//! folder of the selected file, or the top of the tree.
QString FilesPanel::folderForNewEntry() const
{
	const QModelIndex index = plugin->filesView()->currentIndex();
	if (!index.isValid())
		return plugin->filesModel()->rootPath();
	const QFileInfo info = plugin->filesModel()->fileInfo(index);
	return info.isDir() ? info.absoluteFilePath() : info.absolutePath();
}

void FilesPanel::selectPath(const QString &path)
{
	// The model learns about a new entry from the file system watcher.
	QTimer::singleShot(300, this, [this, path] {
		const QModelIndex index = plugin->filesModel()->index(path);
		if (!index.isValid())
			return;
		plugin->filesView()->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
		plugin->filesView()->scrollTo(index);
	});
}

void FilesPanel::showMenu(const QPoint &position)
{
	QTreeView *view = plugin->filesView();
	const QModelIndex clicked = view->indexAt(position);
	if (clicked.isValid() && !view->selectionModel()->isSelected(clicked))
		view->selectionModel()->setCurrentIndex(clicked, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
	else if (!clicked.isValid())
		view->selectionModel()->clear();

	const QStringList paths = selectedPaths();
	const bool one = paths.size() == 1;
	const QString suffix = one ? QFileInfo(paths.first()).suffix().toLower() : QString();
	const bool texFile = one && QFileInfo(paths.first()).isFile()
	                     && (suffix == QLatin1String("tex") || suffix == QLatin1String("ltx"));

	QMenu menu(view);
	QAction *open = menu.addAction(tr("Open"), this, &FilesPanel::openSelected);
	open->setEnabled(!paths.isEmpty());
	QAction *mainFile = menu.addAction(tr("Set as Main File"), this, [this, paths] { setAsMainFile(paths.first()); });
	mainFile->setEnabled(texFile);
	menu.addSeparator();
	menu.addAction(tr("New File..."), this, [this] { createEntry(false); });
	menu.addAction(tr("New Folder..."), this, [this] { createEntry(true); });
	menu.addSeparator();
	QAction *rename = menu.addAction(tr("Rename..."), this, &FilesPanel::renameSelected);
	rename->setShortcut(Qt::Key_F2);
	rename->setEnabled(one);
	QAction *trash = menu.addAction(tr("Move to Trash"), this, &FilesPanel::trashSelected);
	trash->setShortcut(Qt::CTRL | Qt::Key_Backspace);
	trash->setEnabled(!paths.isEmpty());
	menu.addSeparator();
	QAction *reveal = menu.addAction(tr("Show in File Manager"), this, [paths] {
#ifdef Q_OS_MAC
		QProcess::startDetached(QStringLiteral("/usr/bin/open"), QStringList{QStringLiteral("-R")} + paths);
#else
		QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(paths.first()).absolutePath()));
#endif
	});
	reveal->setEnabled(!paths.isEmpty());
	QAction *copyPath = menu.addAction(tr("Copy Path"), this, &FilesPanel::copySelectedPaths);
	copyPath->setShortcut(Qt::CTRL | Qt::ALT | Qt::Key_C);
	copyPath->setEnabled(!paths.isEmpty());
	// TeXstudio's own entries, such as Insert filename.
	if (!view->actions().isEmpty()) {
		menu.addSeparator();
		menu.addActions(view->actions());
	}
	menu.exec(view->viewport()->mapToGlobal(position));
}

void FilesPanel::openSelected()
{
	const QStringList paths = selectedPaths();
	for (const QString &path : paths) {
		const QModelIndex index = plugin->filesModel()->index(path);
		if (plugin->filesModel()->isDir(index))
			plugin->filesView()->setExpanded(index, true);
		else
			plugin->openFromFiles(index);
	}
}

void FilesPanel::setAsMainFile(const QString &fileName)
{
	LatexEditorView *view = plugin->load(fileName);
	if (!view || !view->document)
		return;
	plugin->setMainDocument(view->document);
	plugin->showStatusMessage(tr("Main file: %1").arg(QDir::toNativeSeparators(fileName)), 5000);
	plugin->buildNow();
}

void FilesPanel::createEntry(bool folder)
{
	const QDir dir(folderForNewEntry());
	bool ok = false;
	const QString name = QInputDialog::getText(plugin->filesView(), folder ? tr("New Folder") : tr("New File"),
	                                           tr("Name, in %1:").arg(dir.dirName()), QLineEdit::Normal,
	                                           folder ? QString() : QStringLiteral(".tex"), &ok).trimmed();
	if (!ok || name.isEmpty())
		return;
	const QString path = dir.filePath(name);
	if (QFileInfo::exists(path)) {
		QMessageBox::warning(plugin->filesView(), tr("Files"), tr("%1 already exists.").arg(name));
		return;
	}
	bool created;
	if (folder) {
		created = dir.mkpath(name);
	} else {
		created = dir.mkpath(QFileInfo(path).absolutePath());
		QFile file(path);
		created = created && file.open(QIODevice::WriteOnly);
	}
	if (!created) {
		QMessageBox::warning(plugin->filesView(), tr("Files"), tr("Could not create %1.").arg(name));
		return;
	}
	plugin->filesView()->setExpanded(plugin->filesModel()->index(dir.absolutePath()), true);
	selectPath(path);
	if (!folder)
		plugin->load(path);
}

void FilesPanel::renameSelected()
{
	const QStringList paths = selectedPaths();
	if (paths.size() != 1)
		return;
	const QFileInfo old(paths.first());
	bool ok = false;
	const QString name = QInputDialog::getText(plugin->filesView(), tr("Rename"), tr("New name:"),
	                                           QLineEdit::Normal, old.fileName(), &ok).trimmed();
	if (!ok || name.isEmpty() || name == old.fileName())
		return;
	const QString target = old.dir().filePath(name);
	if (QFileInfo::exists(target) && QFileInfo(target) != old) {
		QMessageBox::warning(plugin->filesView(), tr("Rename"), tr("%1 already exists.").arg(name));
		return;
	}

	// An open file is closed first and opened again under its new name, at
	// the same place; that needs its text to be saved.
	LatexEditorView *view = old.isFile() ? plugin->editorViewForFile(old.absoluteFilePath()) : nullptr;
	int line = 0;
	int column = 0;
	bool wasMain = false;
	if (view) {
		if (view->editor->isContentModified()) {
			QMessageBox::warning(plugin->filesView(), tr("Rename"), tr("Save %1 before renaming it.").arg(old.fileName()));
			return;
		}
		view->editor->getCursorPosition(line, column);
		wasMain = plugin->mainDocument() == view->document;
		if (wasMain)
			plugin->setMainDocument(nullptr);
		plugin->closeEditor(view);
	}
	if (!QFile::rename(old.absoluteFilePath(), target)) {
		QMessageBox::warning(plugin->filesView(), tr("Rename"), tr("Could not rename %1.").arg(old.fileName()));
		if (view)
			plugin->load(old.absoluteFilePath());
		return;
	}
	selectPath(target);
	if (view) {
		if (LatexEditorView *reopened = plugin->load(target)) {
			reopened->editor->setCursorPosition(line, column);
			if (wasMain)
				plugin->setMainDocument(reopened->document);
		}
		plugin->filesView()->setFocus();
	}
}

void FilesPanel::trashSelected()
{
	const QStringList paths = selectedPaths();
	if (paths.isEmpty())
		return;
	const QString what = paths.size() == 1 ? QFileInfo(paths.first()).fileName() : tr("%1 items").arg(paths.size());
	if (QMessageBox::question(plugin->filesView(), tr("Move to Trash"), tr("Move %1 to the Trash?").arg(what),
	                          QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes) != QMessageBox::Yes)
		return;
	QStringList failed;
	for (const QString &path : paths) {
		if (LatexEditorView *view = plugin->editorViewForFile(path)) {
			if (!view->editor->isContentModified())
				plugin->closeEditor(view);
		}
		if (QFileInfo::exists(path) && !QFile::moveToTrash(path))
			failed << QFileInfo(path).fileName();
	}
	if (!failed.isEmpty())
		QMessageBox::warning(plugin->filesView(), tr("Move to Trash"), tr("Could not move to the Trash: %1").arg(failed.join(QStringLiteral(", "))));
}

bool FilesPanel::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == plugin->filesView()) {
		if (event->type() == QEvent::KeyPress)
			return keyPress(static_cast<QKeyEvent *>(event));
		// Escape is also the shortcut of TeXstudio's "close element" action;
		// claim it here so that it arrives as an ordinary key press.
		if (event->type() == QEvent::ShortcutOverride
		        && (static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape
		            || isCopyPathChord(static_cast<QKeyEvent *>(event)))) {
			event->accept();
			return true;
		}
	}
	return QObject::eventFilter(watched, event);
}
