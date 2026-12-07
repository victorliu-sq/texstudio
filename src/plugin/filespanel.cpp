// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/filespanel.h"

#include "latexeditorview.h"
#include "plugin/plugin.h"
#include "plugin/shortcuts.h"
#include "qeditor.h"
#include "texstudio.h"

#include <QAction>
#include <QDockWidget>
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

	if (plugin->filesView())
		plugin->filesView()->installEventFilter(this);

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

bool FilesPanel::keyPress(QKeyEvent *event)
{
	QTreeView *view = plugin->filesView();
	if (event->key() == Qt::Key_Escape) {
		searchText.clear();
		plugin->focusEditor();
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

bool FilesPanel::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == plugin->filesView()) {
		if (event->type() == QEvent::KeyPress)
			return keyPress(static_cast<QKeyEvent *>(event));
		// Escape is also the shortcut of TeXstudio's "close element" action;
		// claim it here so that it arrives as an ordinary key press.
		if (event->type() == QEvent::ShortcutOverride
		        && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Escape) {
			event->accept();
			return true;
		}
	}
	return QObject::eventFilter(watched, event);
}
