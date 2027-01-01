// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/pdfviewer.h"

#include "plugin/pdfjump.h"

#include "configmanager.h"
#include "latexeditorview.h"
#include "qdocument.h"
#include "qeditor.h"
#include "plugin/plugin.h"
#include "plugin/vim/viminputbinding.h"
#ifndef NO_POPPLER_PREVIEW
#include "pdfviewer/PDFDocument.h"
#include "pdfviewer/PDFDocument_config.h"
#endif


#include <QAbstractScrollArea>
#include <QAction>
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTimer>
#include <poppler-qt6.h>
#include <memory>
#include <vector>
#include <QToolBar>
#include <QToolButton>
#include <QDockWidget>
#include <QIcon>
#include <QPixmap>
#include <QSettings>
#include <QFileInfo>
#include <QTreeWidget>

namespace {
const int textSelectionTool = 3; // kSelectText in PDFDocument.cpp
const int wheelSpeed = 3;        // times the stock scrolling distance
const int extraZoomLevels[] = {90, 95}; // percent, added to the scale menu
const int buttonZoom = 90;       // percent, what the toolbar's fit button sets
const int wheelZoomStep = 5;
const int pdfToolbarIconSize = 40;   // in TeXstudio's units: about 22 pixels on a Mac
const int outlineWidth = 230;        // pixels, of the list of sections at the right of the PDF
const QPointF headingOffset(40, 12); // points, from a bookmark's position into the text of its heading     // percentage points per Cmd+wheel step
const char scaleButtonProperty[] = "txsPluginScaleButton";
}

namespace {
//! A see-through yellow band laid over the editor for a moment.
class LineFlash : public QWidget
{
public:
	explicit LineFlash(QWidget *parent) : QWidget(parent)
	{
		setAttribute(Qt::WA_TransparentForMouseEvents);
		setAttribute(Qt::WA_NoSystemBackground);
		setFocusPolicy(Qt::NoFocus);
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.fillRect(rect(), QColor(255, 214, 0, 70));
	}
};
}

/*!
 * Light up the whole source line the cursor is on for a moment, the way the
 * preview lights up the place a jump from the source lands on.
 *
 * The band is a widget on top of the text, not a format overlay of the line:
 * overlays that split a wrapped line into pieces made the editor draw those
 * pieces on top of each other.
 */
static void flashCursorLine(QEditor *editor)
{
	if (!editor || !editor->document())
		return;
	const QRectF line = editor->lineRect(editor->cursor().lineNumber());
	if (!line.isValid())
		return;
	QWidget *viewport = editor->viewport();
	auto *flash = new LineFlash(viewport);
	// lineRect() is already in viewport coordinates.
	flash->setGeometry(0, qRound(line.top()), viewport->width(), qRound(line.height()));
	flash->raise();
	flash->show();
	// TeXstudio drops its highlight of the clicked word after a second but
	// does not repaint, so the word can stay lit: repaint when the band goes.
	QTimer::singleShot(1100, editor, [editor, flash] {
		flash->deleteLater();
		editor->viewport()->update();
	});
}

/*!
 * The words of the page around position (in points), in reading order, with
 * ligatures written out; *clicked is the index of the word at position.
 * Empty when there is no word there.
 */
static QStringList wordsAround(PDFDocument *viewer, int pageIndex, const QPointF &position, int *clicked)
{
	const int neighbours = 4;
	QStringList words;
	const QSharedPointer<Poppler::Document> &document = viewer->popplerDoc();
	if (document.isNull() || pageIndex < 0 || pageIndex >= document->numPages())
		return words;
	std::unique_ptr<Poppler::Page> page(document->page(pageIndex));
	if (!page)
		return words;
	const std::vector<std::unique_ptr<Poppler::TextBox>> boxes = page->textList();
	int hit = -1;
	qreal nearest = 12; // points: a click between two words still counts
	for (int i = 0; i < int(boxes.size()); ++i) {
		const QRectF box = boxes[i]->boundingBox();
		if (box.contains(position)) {
			hit = i;
			break;
		}
		const qreal dx = qMax(qMax(box.left() - position.x(), position.x() - box.right()), qreal(0));
		const qreal dy = qMax(qMax(box.top() - position.y(), position.y() - box.bottom()), qreal(0));
		if (dy < 1 && dx < nearest) {
			nearest = dx;
			hit = i;
		}
	}
	if (hit < 0)
		return words;
	const int from = qMax(0, hit - neighbours), to = qMin(int(boxes.size()) - 1, hit + neighbours);
	for (int i = from; i <= to; ++i) {
		QString text = boxes[i]->text();
		text.replace(QChar(0xFB00), QLatin1String("ff"));
		text.replace(QChar(0xFB01), QLatin1String("fi"));
		text.replace(QChar(0xFB02), QLatin1String("fl"));
		text.replace(QChar(0xFB03), QLatin1String("ffi"));
		text.replace(QChar(0xFB04), QLatin1String("ffl"));
		words << text;
	}
	*clicked = hit - from;
	return words;
}

PdfViewerTweaks::PdfViewerTweaks(TxsPlugin *host)
	: QObject(host)
	, plugin(host)
{
	plugin->config().useEscForClosingEmbeddedViewer = false;
	// The stock size (16, scaled down twice on a Mac) leaves the buttons of
	// the PDF toolbar some 9 pixels wide.
	if (plugin->config().guiPDFToolbarIconSize < pdfToolbarIconSize)
		plugin->config().guiPDFToolbarIconSize = pdfToolbarIconSize;
	qApp->installEventFilter(this);
	// A viewer restored with the session is already on screen by now, so its
	// Show event went by before the filter above was installed.
	for (int delay : {0, 2000})
		QTimer::singleShot(delay, this, &PdfViewerTweaks::customizeOpenViewers);
}

/*!
 * Cmd+wheel zooms in even steps: 90%, 95%, 100% and so on, instead of
 * multiplying the scale. Returns false when the current scale is not known,
 * so that the viewer's own zoom takes over.
 */
bool PdfViewerTweaks::zoomByWheel(PDFWidget *page, QWheelEvent *wheel)
{
#ifndef NO_POPPLER_PREVIEW
	PDFDocument *viewer = page->getPDFDocument();
	auto *button = viewer ? qobject_cast<QToolButton *>(viewer->property(scaleButtonProperty).value<QObject *>()) : nullptr;
	if (!button)
		return false;
	QString text = button->text();
	text.remove(QLatin1Char('%'));
	bool ok = false;
	const double percent = text.trimmed().toDouble(&ok);
	if (!ok || percent <= 0)
		return false;

	const double degrees = wheel->angleDelta().y() / 8.0;
	if ((wheelDegrees < 0) != (degrees < 0))
		wheelDegrees = 0;
	wheelDegrees += degrees;
	if (qAbs(wheelDegrees) < 15)
		return true; // a trackpad sends many small moves
	const bool in = wheelDegrees > 0;
	wheelDegrees = 0;

	// The next multiple of the step in that direction.
	int target = in ? (int(percent + 0.5) / wheelZoomStep + 1) * wheelZoomStep
	                : ((int(percent + 0.5) + wheelZoomStep - 1) / wheelZoomStep - 1) * wheelZoomStep;
	target = qBound(15, target, 400);
	page->zoom(target / 100.0);
	return true;
#else
	Q_UNUSED(page)
	Q_UNUSED(wheel)
	return false;
#endif
}

void PdfViewerTweaks::customizeOpenViewers()
{
#ifndef NO_POPPLER_PREVIEW
	const QList<PDFDocument *> viewers = PDFDocument::documentList();
	for (PDFDocument *viewer : viewers)
		customizeViewer(viewer);
#endif
}

bool PdfViewerTweaks::eventFilter(QObject *watched, QEvent *event)
{
#ifndef NO_POPPLER_PREVIEW
	if (event->type() == QEvent::Show) {
		if (auto *viewer = qobject_cast<PDFDocument *>(watched))
			customizeViewer(viewer);
	} else if (event->type() == QEvent::MouseButtonDblClick) {
		auto *page = qobject_cast<PDFWidget *>(watched);
		auto *mouse = static_cast<QMouseEvent *>(event);
		if (page && mouse->button() == Qt::LeftButton) {
			page->syncWindowClick(mouse->pos(), true);
			return true;
		}
	} else if (event->type() == QEvent::Wheel) {
		auto *wheel = static_cast<QWheelEvent *>(event);
		auto *page = qobject_cast<PDFWidget *>(watched);
		if (page && wheel->modifiers() == Qt::ControlModifier && zoomByWheel(page, wheel))
			return true;
	}
#endif
	return QObject::eventFilter(watched, event);
}

//! A list with indented entries, for the button that shows the sections.
static QIcon outlineIcon(const QColor &colour)
{
	QIcon icon;
	for (int size : {16, 32, 64}) {
		QPixmap pixmap(size, size);
		pixmap.fill(Qt::transparent);
		QPainter painter(&pixmap);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.setPen(Qt::NoPen);
		painter.setBrush(colour);
		const qreal unit = size / 16.0;
		const qreal rows[4][2] = {{2, 12}, {5, 9}, {5, 9}, {2, 12}}; // left edge, width
		for (int row = 0; row < 4; ++row)
			painter.drawRoundedRect(QRectF(rows[row][0] * unit, (2.5 + row * 3.3) * unit, rows[row][1] * unit, 1.6 * unit), 0.8 * unit, 0.8 * unit);
		icon.addPixmap(pixmap);
	}
	return icon;
}

/*!
 * Show the viewer's list of sections (the bookmarks of the PDF, which carry
 * the section numbers) at the right of the page. The viewer keeps it hidden
 * while it is embedded. A click goes to the section in the PDF, as before,
 * and now in the source as well.
 */
void PdfViewerTweaks::showOutline(PDFDocument *viewer)
{
	auto *outline = viewer->findChild<QDockWidget *>(QStringLiteral("outline"));
	if (!outline)
		return;
	viewer->addDockWidget(Qt::RightDockWidgetArea, outline);
	outline->setFloating(false);
	QSettings settings(QStringLiteral("texstudio-vim"), QStringLiteral("plugin"));
	outline->setVisible(settings.value(QStringLiteral("pdf/outlineVisible"), true).toBool());
	viewer->resizeDocks({outline}, {outlineWidth}, Qt::Horizontal);

	// A button in the toolbar, after the zoom button, shows and hides it.
	QAction *toggle = outline->toggleViewAction();
	toggle->setIcon(outlineIcon(viewer->palette().color(QPalette::WindowText)));
	toggle->setToolTip(tr("Contents: show or hide the list of sections"));
	connect(toggle, &QAction::triggered, this, [](bool visible) {
		QSettings(QStringLiteral("texstudio-vim"), QStringLiteral("plugin")).setValue(QStringLiteral("pdf/outlineVisible"), visible);
	});
	if (auto *toolBar = viewer->findChild<QToolBar *>(QStringLiteral("toolBar"))) {
		const QList<QAction *> actions = toolBar->actions();
		QAction *before = nullptr;
		for (int i = 0; i < actions.size(); ++i) {
			if (actions.at(i)->objectName().endsWith(QLatin1String("/fitToWindow")))
				before = i + 1 < actions.size() ? actions.at(i + 1) : nullptr;
		}
		toolBar->insertAction(before, toggle);
	}
	auto *tree = outline->findChild<QTreeWidget *>();
	if (!tree)
		return;
	// Sections and subsections in view; deeper levels open on demand.
	auto expand = [tree] { QTimer::singleShot(0, tree, [tree] { tree->expandToDepth(0); }); };
	connect(viewer, &PDFDocument::documentLoaded, tree, expand);
	expand();
	connect(tree, &QTreeWidget::itemClicked, this, [this, viewer](QTreeWidgetItem *item) {
		const QString title = item->text(0), destination = item->text(1);
		// After the viewer's own slot has moved the page.
		QTimer::singleShot(50, viewer, [this, viewer, title, destination] {
			if (LatexEditorView *view = jumpToHeading(plugin, title)) {
				vimScrollCursorLine(view->editor, VimScrollTarget::Center);
				flashCursorLine(view->editor);
				return;
			}
			// No \section line with this title (the abstract, the
			// references): ask SyncTeX for the source of a place just
			// inside the text the bookmark points at.
			const QSharedPointer<Poppler::Document> &document = viewer->popplerDoc();
			const Poppler::LinkDestination target(destination);
			const int pageIndex = target.pageNumber() - 1;
			if (document.isNull() || !viewer->widget() || pageIndex < 0 || pageIndex >= document->numPages())
				return;
			std::unique_ptr<Poppler::Page> page(document->page(pageIndex));
			if (!page)
				return;
			const QSizeF size = page->pageSizeF();
			const QPointF inHeading(target.left() * size.width() + headingOffset.x(), target.top() * size.height() + headingOffset.y());
			emit viewer->widget()->syncClick(pageIndex, inHeading, true);
		});
	});
}

void PdfViewerTweaks::customizeViewer(PDFDocument *viewer)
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
	// The viewer hides its build button every time it becomes embedded.
	build->setVisible(true);

	if (viewer->property("txsPluginCustomized").toBool())
		return;
	viewer->setProperty("txsPluginCustomized", true);

	// The viewer's own Print has Command-P as well; two actions on one key
	// cancel each other, and Command-P is Go to File (quickopen).
	const QKeySequence commandP(Qt::CTRL | Qt::Key_P);
	const QList<QAction *> viewerActions = viewer->findChildren<QAction *>();
	for (QAction *action : viewerActions) {
		QList<QKeySequence> shortcuts = action->shortcuts();
		if (shortcuts.removeAll(commandP) > 0)
			action->setShortcuts(shortcuts);
		// The viewer's "Close something" shares Escape with the main window's
		// Close Element; seen from the editor the two cancel each other out.
		// Keep the viewer's to the viewer.
		if (shortcuts.contains(QKeySequence(Qt::Key_Escape)))
			action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
	}
	showOutline(viewer);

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

	// A double click jumps to the source: put that line in the middle of the
	// editor and flash it. This connection can be older than Texstudio's own
	// (the viewer is shown before Texstudio connects), so wait until every
	// slot has run and the cursor has really moved.
	// Remember the words around a click that asks for the source; the viewer
	// only passes on a rough cut of the text near it.
	if (PDFWidget *page = viewer->widget()) {
		connect(page, &PDFWidget::syncClick, this, [this, viewer](int pageIndex, const QPointF &position) {
			clickedWords = wordsAround(viewer, pageIndex, position, &clickedWord);
		});
	}
	connect(viewer, &PDFDocument::syncSource, this, [this](const QString &fileName, int, bool, const QString &pdfText) {
		// Wait: the viewer hears of the click before the slot above does.
		QTimer::singleShot(0, this, [this, fileName, pdfText] {
			QStringList words = clickedWords;
			int clicked = clickedWord;
			clickedWords.clear();
			if (words.isEmpty()) {
				words = pdfText.split(QLatin1Char(' '), Qt::SkipEmptyParts);
				clicked = words.size() / 2;
			}
			LatexEditorView *view = plugin->currentEditorView();
			if (!view)
				return;
			// SyncTeX is off for text that TeX typesets later than it reads
			// it: find the clicked word itself.
			if (QFileInfo(view->editor->fileName()) == QFileInfo(fileName)) {
				if (LatexEditorView *found = jumpToClickedWord(plugin, view, words, clicked))
					view = found;
			}
			vimScrollCursorLine(view->editor, VimScrollTarget::Center);
			flashCursorLine(view->editor);
		});
	});

	// The toolbar's Fit to Window button sets a fixed scale instead: a page
	// that fills the whole width of the pane reads worse than one at 90%.
	// The viewer's own slot may run after this one, so wait for it.
	for (QAction *action : actions) {
		if (!action->objectName().endsWith(QLatin1String("/fitToWindow")))
			continue;
		action->setToolTip(tr("Zoom to %1%").arg(buttonZoom));
		connect(action, &QAction::triggered, viewer, [viewer] {
			QTimer::singleShot(0, viewer, [viewer] {
				if (viewer->widget())
					viewer->widget()->zoom(buttonZoom / 100.0);
			});
		});
	}

	// More levels in the scale menu of the status bar.
	const QList<QToolButton *> buttons = viewer->findChildren<QToolButton *>();
	for (QToolButton *button : buttons) {
		QAction *before = nullptr;
		const QList<QAction *> levels = button->actions();
		for (QAction *level : levels) {
			if (level->data().toInt() == 100 && level->text() == QLatin1String("100%"))
				before = level;
		}
		if (!before)
			continue;
		viewer->setProperty(scaleButtonProperty, QVariant::fromValue<QObject *>(button));
		for (int percent : extraZoomLevels) {
			auto *level = new QAction(QStringLiteral("%1%").arg(percent), button);
			level->setData(percent);
			connect(level, SIGNAL(triggered()), viewer, SLOT(zoomFromAction()));
			button->insertAction(before, level);
		}
		break;
	}
	// The viewer scrolls by a multiple of the scroll bar's single step.
	const QList<QAbstractScrollArea *> areas = viewer->findChildren<QAbstractScrollArea *>();
	for (QAbstractScrollArea *area : areas) {
		if (!area->inherits("PDFScrollArea"))
			continue;
		area->verticalScrollBar()->setSingleStep(area->verticalScrollBar()->singleStep() * wheelSpeed);
		area->horizontalScrollBar()->setSingleStep(area->horizontalScrollBar()->singleStep() * wheelSpeed);
	}
#else
	Q_UNUSED(viewer)
#endif
}
