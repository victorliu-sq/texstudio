// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/quickopen.h"

#include "plugin/plugin.h"
#include "plugin/shortcuts.h"
#include "configmanager.h"
#include "editors.h"
#include "latexeditorview.h"
#include "qeditor.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QSet>
#include <QSettings>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <algorithm>

namespace {

const int maxRemembered = 60;    // recent files kept across restarts
const int maxShown = 40;         // rows in the list
const int maxProjectFiles = 8000;
const int panelWidth = 640;
const int pathRole = Qt::UserRole;
const int folderRole = Qt::UserRole + 1;

//! Folders that hold no sources: version control, build output, caches.
bool skippedFolder(const QString &name)
{
	static const QSet<QString> names = {QStringLiteral("outputs"), QStringLiteral("build"), QStringLiteral("node_modules"), QStringLiteral("__pycache__")};
	return name.startsWith(QLatin1Char('.')) || names.contains(name);
}

//! Files an editor can show; pictures, PDFs and TeX's by-products are left out.
bool textFile(const QFileInfo &info)
{
	static const QSet<QString> suffixes = {
		QStringLiteral("tex"), QStringLiteral("ltx"), QStringLiteral("bib"), QStringLiteral("sty"), QStringLiteral("cls"),
		QStringLiteral("bst"), QStringLiteral("tikz"), QStringLiteral("def"), QStringLiteral("txt"), QStringLiteral("md"),
		QStringLiteral("csv"), QStringLiteral("tsv"), QStringLiteral("mk"), QStringLiteral("sh"), QStringLiteral("py"),
		QStringLiteral("json"), QStringLiteral("yaml"), QStringLiteral("yml"), QStringLiteral("cfg"), QStringLiteral("gp")};
	return suffixes.contains(info.suffix().toLower()) || info.fileName() == QLatin1String("Makefile");
}

//! File name at the left, its folder in a lighter colour at the right.
class RowDelegate : public QStyledItemDelegate
{
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		QStyleOptionViewItem plain(option);
		initStyleOption(&plain, index);
		plain.text.clear();
		plain.widget->style()->drawControl(QStyle::CE_ItemViewItem, &plain, painter, plain.widget);

		const bool selected = option.state & QStyle::State_Selected;
		const QRect area = option.rect.adjusted(10, 0, -10, 0);
		const QString folder = index.data(folderRole).toString();
		QColor text = option.palette.color(selected ? QPalette::HighlightedText : QPalette::Text);
		const QFontMetrics metrics(option.font);
		const int folderWidth = qMin(metrics.horizontalAdvance(folder), area.width() / 2);
		painter->save();
		painter->setFont(option.font);
		painter->setPen(text);
		const QRect nameArea = area.adjusted(0, 0, -folderWidth - 16, 0);
		painter->drawText(nameArea, Qt::AlignVCenter | Qt::AlignLeft, metrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, nameArea.width()));
		text.setAlpha(selected ? 200 : 130);
		painter->setPen(text);
		painter->drawText(area, Qt::AlignVCenter | Qt::AlignRight, metrics.elidedText(folder, Qt::ElideLeft, folderWidth));
		painter->restore();
	}

	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
	{
		QSize size = QStyledItemDelegate::sizeHint(option, index);
		size.setHeight(QFontMetrics(option.font).height() + 10);
		return size;
	}
};

QSettings settings()
{
	return QSettings(QStringLiteral("texstudio-vim"), QStringLiteral("plugin"));
}

} // namespace

QuickOpen::QuickOpen(TxsPlugin *host)
	: QObject(host), plugin(host)
{
	// Print Source Code gives up Command-P. (Qt calls the Command key Ctrl
	// and the Control key Meta on a Mac.)
	const QKeySequence commandP(Qt::CTRL | Qt::Key_P);
	releaseShortcut(plugin, commandP);
	if (QAction *print = plugin->managedAction(QStringLiteral("main/file/print")))
		print->setShortcut(QKeySequence(Qt::CTRL | Qt::META | Qt::SHIFT | Qt::Key_P));

	auto *action = new QAction(tr("Go to File..."), this);
	action->setObjectName(QStringLiteral("txsplugin/quickopen"));
	action->setShortcut(commandP);
	action->setShortcutContext(Qt::ApplicationShortcut);
	connect(action, &QAction::triggered, this, &QuickOpen::show);
	plugin->dialogParent()->addAction(action);
	if (QAction *open = plugin->managedAction(QStringLiteral("main/file/open"))) {
		const QList<QObject *> owners = open->associatedObjects();
		for (QObject *owner : owners) {
			if (auto *menu = qobject_cast<QMenu *>(owner)) {
				const QList<QAction *> entries = menu->actions();
				const int at = entries.indexOf(open);
				menu->insertAction(at + 1 < entries.size() ? entries.at(at + 1) : nullptr, action);
				break;
			}
		}
	}

	recent = settings().value(QStringLiteral("quickopen/recent")).toStringList();
	for (const QStringList &known : {plugin->config().recentProjectList, plugin->config().recentFilesList}) {
		for (const QString &file : known) {
			if (!recent.contains(file))
				recent << file;
		}
	}
	connect(plugin->editors(), &Editors::currentEditorChanged, this, &QuickOpen::noteCurrentFile);
	noteCurrentFile();
}

void QuickOpen::noteCurrentFile()
{
	LatexEditorView *view = plugin->currentEditorView();
	if (!view || !view->editor)
		return;
	const QString file = view->editor->fileName();
	if (file.isEmpty() || (!recent.isEmpty() && recent.first() == file))
		return;
	recent.removeAll(file);
	recent.prepend(file);
	while (recent.size() > maxRemembered)
		recent.removeLast();
	settings().setValue(QStringLiteral("quickopen/recent"), recent);
}

//! The folder whose files can be searched: the one the Files panel shows, or
//! the main file's folder while that panel has never been opened. Empty when
//! that would mean walking the home folder or anything above it: the Files
//! model answers "." before it is given a folder, which is "/" for an app
//! started from the Dock, and reading the whole disk both takes minutes and
//! makes macOS ask for access to Downloads, Documents and the like.
QString QuickOpen::projectRoot() const
{
	QString folder;
	if (plugin->filesModel() && plugin->filesView() && plugin->filesView()->rootIndex().isValid())
		folder = plugin->filesModel()->filePath(plugin->filesView()->rootIndex());
	if (folder.isEmpty()) {
		if (LatexEditorView *view = plugin->currentEditorView()) {
			const LatexDocument *document = view->document ? view->document->getRootDocument() : nullptr;
			const QString file = document ? document->getFileName() : QString();
			if (!file.isEmpty())
				folder = QFileInfo(file).absolutePath();
		}
	}
	if (folder.isEmpty() || !QDir::isAbsolutePath(folder))
		return QString();
	folder = QDir::cleanPath(folder);
	const QString home = QDir::cleanPath(QDir::homePath());
	if (folder == home || home.startsWith(folder == QLatin1String("/") ? folder : folder + QLatin1Char('/')))
		return QString();
	return folder;
}

QStringList QuickOpen::projectFiles() const
{
	QStringList files;
	if (root.isEmpty())
		return files;
	QStringList folders{root};
	QElapsedTimer spent; // the box must open at once, however large the folder
	spent.start();
	while (!folders.isEmpty() && files.size() < maxProjectFiles && spent.elapsed() < 400) {
		const QFileInfoList entries = QDir(folders.takeFirst()).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
		for (const QFileInfo &entry : entries) {
			if (entry.isDir()) {
				if (!skippedFolder(entry.fileName()) && !entry.isSymLink())
					folders << entry.absoluteFilePath();
			} else if (textFile(entry)) {
				files << entry.absoluteFilePath();
			}
		}
	}
	return files;
}

int QuickOpen::score(const QString &query, const QString &relativePath)
{
	const QString path = relativePath.toLower();
	const QString name = path.mid(path.lastIndexOf(QLatin1Char('/')) + 1);
	int total = 0;
	const QStringList words = query.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
	for (const QString &word : words) {
		int best = 0;
		const int inName = name.indexOf(word);
		if (inName == 0)
			best = 100;
		else if (inName > 0)
			best = name.at(inName - 1).isLetterOrNumber() ? 70 : 85; // start of a part of the name
		else if (path.contains(word))
			best = 50;
		else {
			// The letters in this order, with gaps: "bsuite" for benchmark_suite.
			int at = 0;
			for (const QChar letter : word) {
				at = name.indexOf(letter, at);
				if (at < 0)
					break;
				++at;
			}
			if (at >= 0 && word.size() >= 2)
				best = 20;
		}
		if (best == 0)
			return 0;
		total += best;
	}
	return total;
}

void QuickOpen::refill()
{
	struct Row {
		QString path;
		int score;
		bool outside; // not a file of the project
		int recency;  // place in the recent list, or a large number
	};
	const QString query = input->text().trimmed();
	const QString current = plugin->currentEditorView() && plugin->currentEditorView()->editor ? plugin->currentEditorView()->editor->fileName() : QString();
	const QDir rootDir(root);
	auto inProject = [&](const QString &file) {
		return !root.isEmpty() && !rootDir.relativeFilePath(file).startsWith(QLatin1String(".."));
	};
	auto shownPath = [&](const QString &file) {
		return inProject(file) ? rootDir.relativeFilePath(file) : file;
	};
	// What the words typed are matched against: the path inside the
	// project, or the name and its folder for a file from elsewhere (the
	// whole path would match on the names of folders far above it).
	auto matchedPath = [&](const QString &file) {
		if (inProject(file))
			return rootDir.relativeFilePath(file);
		const QFileInfo info(file);
		return info.dir().dirName() + QLatin1Char('/') + info.fileName();
	};

	QList<Row> rows;
	if (query.isEmpty()) {
		for (int i = 0; i < recent.size() && rows.size() < maxShown; ++i) {
			// The file in front of the user is not somewhere to go to.
			if (recent.at(i) != current && QFileInfo(recent.at(i)).isFile())
				rows.append({recent.at(i), 0, !inProject(recent.at(i)), i});
		}
	} else {
		QSet<QString> seen;
		for (const QStringList &source : {recent, project}) {
			for (const QString &file : source) {
				if (seen.contains(file))
					continue;
				seen.insert(file);
				const int points = score(query, matchedPath(file));
				if (points == 0)
					continue;
				const int place = recent.indexOf(file);
				if (place >= 0 && !QFileInfo(file).isFile())
					continue;
				rows.append({file, points, !inProject(file), place < 0 ? maxRemembered : place});
			}
		}
		std::stable_sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
			if (a.score != b.score)
				return a.score > b.score;
			if (a.outside != b.outside)
				return b.outside;
			if (a.recency != b.recency)
				return a.recency < b.recency;
			return a.path.size() < b.path.size();
		});
		if (rows.size() > maxShown)
			rows.resize(maxShown);
	}

	list->clear();
	for (const Row &row : std::as_const(rows)) {
		auto *item = new QListWidgetItem(QFileInfo(row.path).fileName(), list);
		item->setData(pathRole, row.path);
		const QString shown = shownPath(row.path);
		const int slash = shown.lastIndexOf(QLatin1Char('/'));
		// A file at the top of the project shows the project's folder.
		QString folder = slash < 0 ? rootDir.dirName() : shown.left(slash);
		const QString home = QDir::homePath();
		if (folder.startsWith(home))
			folder = QLatin1Char('~') + folder.mid(home.size());
		item->setData(folderRole, folder);
		item->setToolTip(row.path);
	}
	if (list->count() > 0)
		list->setCurrentRow(0);
	caption->setText(query.isEmpty() ? tr("Recently opened") : (rows.isEmpty() ? tr("No file matches") : tr("Files")));
	place();
}

void QuickOpen::place()
{
	QWidget *area = plugin->editors();
	if (!panel || !area)
		return;
	const int rowHeight = list->count() > 0 ? list->sizeHintForRow(0) : 0;
	const int rows = qMin(list->count(), 14);
	list->setFixedHeight(rows * rowHeight + (rows > 0 ? 6 : 0));
	list->setVisible(rows > 0);
	QWidget *window = panel->parentWidget();
	const int width = qMax(280, qMin(panelWidth, area->width() - 40));
	panel->setFixedWidth(width);
	panel->adjustSize();
	const QPoint corner = area->mapTo(window, QPoint((area->width() - width) / 2, qMax(20, area->height() / 8)));
	panel->move(corner);
}

void QuickOpen::show()
{
	if (!panel) {
		panel = new QFrame(plugin->dialogParent());
		panel->setObjectName(QStringLiteral("txsQuickOpen"));
		panel->setAutoFillBackground(true);
		panel->setFrameShape(QFrame::StyledPanel);
		panel->setStyleSheet(QStringLiteral(
			"#txsQuickOpen { background: palette(window); border: 1px solid palette(mid); border-radius: 8px; }"
			"#txsQuickOpen QLineEdit { padding: 6px 8px; border: 1px solid palette(mid); border-radius: 6px; background: palette(base); }"
			"#txsQuickOpen QListWidget { border: none; background: transparent; outline: none; }"
			"#txsQuickOpen QListWidget::item:selected { background: palette(highlight); border-radius: 5px; }"));
		auto *layout = new QVBoxLayout(panel);
		layout->setContentsMargins(10, 10, 10, 8);
		layout->setSpacing(6);
		input = new QLineEdit(panel);
		input->setPlaceholderText(tr("Search files by name — empty shows recently opened"));
		caption = new QLabel(panel);
		QFont small = caption->font();
		small.setPointSizeF(small.pointSizeF() * 0.85);
		caption->setFont(small);
		caption->setEnabled(false);
		list = new QListWidget(panel);
		list->setItemDelegate(new RowDelegate(list));
		list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		list->setFocusPolicy(Qt::NoFocus);
		list->setUniformItemSizes(true);
		layout->addWidget(input);
		layout->addWidget(caption);
		layout->addWidget(list);
		input->installEventFilter(this);
		plugin->editors()->installEventFilter(this);
		connect(input, &QLineEdit::textChanged, this, &QuickOpen::refill);
		connect(list, &QListWidget::itemClicked, this, [this] { openCurrent(); });
	}
	if (panel->isVisible()) {
		hide();
		return;
	}
	noteCurrentFile();
	root = projectRoot();
	project = projectFiles();
	input->blockSignals(true);
	input->clear();
	input->blockSignals(false);
	refill();
	panel->show();
	panel->raise();
	input->setFocus(Qt::ShortcutFocusReason);
}

void QuickOpen::hide()
{
	if (!panel || !panel->isVisible())
		return;
	panel->hide();
	plugin->focusEditor();
}

void QuickOpen::openCurrent()
{
	QListWidgetItem *item = list->currentItem();
	if (!item)
		return;
	const QString file = item->data(pathRole).toString();
	panel->hide();
	if (!plugin->load(file))
		plugin->showStatusMessage(tr("Cannot open %1").arg(file), 4000);
	plugin->focusEditor();
}

bool QuickOpen::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == plugin->editors()) {
		if (event->type() == QEvent::Resize && panel && panel->isVisible())
			place();
		return false;
	}
	if (watched != input)
		return false;
	if (event->type() == QEvent::FocusOut) {
		// A click elsewhere closes the box; a click on a row is handled first.
		if (panel->isVisible() && !panel->underMouse())
			panel->hide();
		return false;
	}
	if (event->type() == QEvent::ShortcutOverride) {
		// Escape, Return and the arrows are shortcuts of TeXstudio's own
		// actions (Close Element, ...); claim them so that they arrive here
		// as ordinary key presses.
		switch (static_cast<QKeyEvent *>(event)->key()) {
		case Qt::Key_Escape: case Qt::Key_Return: case Qt::Key_Enter:
		case Qt::Key_Up: case Qt::Key_Down: case Qt::Key_PageUp: case Qt::Key_PageDown:
			event->accept();
			return true;
		default:
			return false;
		}
	}
	if (event->type() != QEvent::KeyPress)
		return false;
	auto *key = static_cast<QKeyEvent *>(event);
	const bool control = key->modifiers() & Qt::MetaModifier; // the Control key
	int step = 0;
	switch (key->key()) {
	case Qt::Key_Escape:
		hide();
		return true;
	case Qt::Key_Return:
	case Qt::Key_Enter:
		openCurrent();
		return true;
	case Qt::Key_Down: step = 1; break;
	case Qt::Key_Up: step = -1; break;
	case Qt::Key_PageDown: step = 10; break;
	case Qt::Key_PageUp: step = -10; break;
	case Qt::Key_N: case Qt::Key_J: if (control) step = 1; break;
	case Qt::Key_P: case Qt::Key_K: if (control) step = -1; break;
	default: break;
	}
	if (step == 0 || list->count() == 0)
		return step != 0;
	list->setCurrentRow(qBound(0, list->currentRow() + step, list->count() - 1));
	return true;
}
