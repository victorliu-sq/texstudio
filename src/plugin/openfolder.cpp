// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/openfolder.h"

#include "editors.h"
#include "latexdocument.h"
#include "latexeditorview.h"
#include "plugin/plugin.h"

#include <QAction>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMessageBox>
#include <QTimer>

OpenFolder::OpenFolder(TxsPlugin *host)
	: QObject(host)
	, plugin(host)
{
	// File > Open... takes a file or a folder.
	if (QAction *openAction = plugin->managedAction(QStringLiteral("main/file/open"))) {
		openAction->disconnect(plugin->dialogParent());
		connect(openAction, &QAction::triggered, this, &OpenFolder::choose);
	}
}

void OpenFolder::choose()
{
	QString start = QDir::homePath();
	if (LatexDocument *main = plugin->mainDocument()) {
		QDir dir = QFileInfo(main->getFileName()).absoluteDir();
		dir.cdUp();
		start = dir.absolutePath();
	}
	// With this mode the system's panel lets a folder be chosen as well as a
	// file (only one of either).
	QFileDialog dialog(plugin->dialogParent(), tr("Open File or Folder"), start, plugin->fileFilters());
	dialog.setAcceptMode(QFileDialog::AcceptOpen);
	dialog.setFileMode(QFileDialog::AnyFile);
	if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
		return;
	const QString chosen = dialog.selectedFiles().first();
	if (QFileInfo(chosen).isDir())
		open(chosen);
	else if (QFileInfo(chosen).isFile())
		plugin->load(chosen);
}

/*!
 * The .tex files with \documentclass in folder, or, when it has none, in its
 * subfolders down to two levels. main.tex comes first.
 */
QStringList OpenFolder::mainFiles(const QString &folder) const
{
	auto isMain = [](const QString &fileName) {
		QFile file(fileName);
		return file.open(QIODevice::ReadOnly) && file.readAll().contains("\\documentclass");
	};
	QStringList found;
	QStringList level{folder};
	for (int depth = 0; depth < 3 && found.isEmpty(); ++depth) {
		QStringList next;
		for (const QString &path : std::as_const(level)) {
			const QDir dir(path);
			const QFileInfoList files = dir.entryInfoList({QStringLiteral("*.tex"), QStringLiteral("*.ltx")}, QDir::Files, QDir::Name);
			for (const QFileInfo &file : files) {
				if (isMain(file.absoluteFilePath()))
					found << file.absoluteFilePath();
			}
			const QFileInfoList folders = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
			for (const QFileInfo &sub : folders)
				next << sub.absoluteFilePath();
		}
		level = next;
	}
	for (int i = 1; i < found.size(); ++i) {
		if (QFileInfo(found.at(i)).fileName() == QLatin1String("main.tex")) {
			found.move(i, 0);
			break;
		}
	}
	return found;
}

bool OpenFolder::open(const QString &folder)
{
	const QDir dir(folder);
	const QStringList candidates = mainFiles(dir.absolutePath());
	if (candidates.isEmpty()) {
		QMessageBox::warning(plugin->dialogParent(), tr("Open Folder"),
		                     tr("No main file in %1: none of its .tex files has \\documentclass.").arg(QDir::toNativeSeparators(dir.absolutePath())));
		return false;
	}
	QString mainFile = candidates.first();
	// One main.tex, or one candidate, needs no question.
	if (candidates.size() > 1 && QFileInfo(mainFile).fileName() != QLatin1String("main.tex")) {
		QStringList names;
		for (const QString &candidate : candidates)
			names << dir.relativeFilePath(candidate);
		bool accepted = false;
		const QString name = QInputDialog::getItem(plugin->dialogParent(), tr("Open Folder"), tr("Main file:"), names, 0, false, &accepted);
		if (!accepted)
			return false;
		mainFile = dir.absoluteFilePath(name);
	}

	// Leave the previous project; unsaved files are asked about, and Cancel
	// there keeps everything as it was.
	LatexEditorView *already = plugin->editorViewForFile(mainFile);
	if (!already || plugin->editors()->editors().size() > 1) {
		plugin->setMainDocument(nullptr);
		plugin->closeAllFiles();
		if (!plugin->editors()->editors().isEmpty())
			return false;
	}

	LatexEditorView *view = plugin->load(mainFile);
	if (!view || !view->document)
		return false;
	plugin->setMainDocument(view->document);
	plugin->showStatusMessage(tr("Main file: %1").arg(QDir::toNativeSeparators(mainFile)), 5000);
	// Building right away would still see the document as being loaded.
	QTimer::singleShot(300, plugin, [host = plugin] { host->buildNow(); });
	return true;
}
