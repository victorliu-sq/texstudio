// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/pdfviewer.h"

#include "configmanager.h"
#include "latexeditorview.h"
#include "qdocument.h"
#include "qdocumentline.h"
#include "qeditor.h"
#include "qformat.h"
#include "qformatscheme.h"
#include "plugin/plugin.h"
#include "plugin/vim/viminputbinding.h"
#ifndef NO_POPPLER_PREVIEW
#include "pdfviewer/PDFDocument.h"
#include "pdfviewer/PDFDocument_config.h"
#endif

#include <algorithm>

#include <QAbstractScrollArea>
#include <QAction>
#include <QApplication>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

namespace {
const int textSelectionTool = 3; // kSelectText in PDFDocument.cpp
const int wheelSpeed = 3;        // times the stock scrolling distance
const int extraZoomLevel = 90;   // percent, added to the scale menu
const double zoomStep = 1.05;    // one Cmd+wheel step; stock is 1.41
}

/*!
 * Light up the whole source line the cursor is on for a moment, the way the
 * preview lights up the place a jump from the source lands on. TeXstudio's own
 * highlight of the clicked word stays as it is: the line colour only fills the
 * rest of the line.
 */
static void flashCursorLine(QEditor *editor)
{
	if (!editor || !editor->document() || !editor->document()->formatScheme())
		return;
	QFormatScheme *scheme = editor->document()->formatScheme();
	const QString name = QStringLiteral("txsPluginLineFlash");
	if (!scheme->exists(name)) {
		const bool dark = editor->palette().color(QPalette::Base).lightness() < 128;
		QFormat format;
		format.background = QColor(dark ? QStringLiteral("#6b5d00") : QStringLiteral("#fff2a8"));
		scheme->setFormat(name, format);
	}
	const int flash = scheme->id(name);
	QDocumentLine line = editor->cursor().line();
	if (!line.isValid() || line.length() == 0)
		return;

	// The stretches of the line that the word highlight does not cover.
	QList<QFormatRange> words = line.getOverlays(scheme->id(QStringLiteral("search")));
	std::sort(words.begin(), words.end(), [](const QFormatRange &a, const QFormatRange &b) { return a.offset < b.offset; });
	QList<QFormatRange> added;
	int from = 0;
	for (const QFormatRange &word : words) {
		if (word.offset > from)
			added << QFormatRange(from, word.offset - from, flash);
		from = qMax(from, word.offset + word.length);
	}
	if (line.length() > from)
		added << QFormatRange(from, line.length() - from, flash);
	for (const QFormatRange &range : added)
		line.addOverlay(range);
	editor->viewport()->update();

	// TeXstudio drops the word highlight after a second but does not repaint,
	// so it can linger; both go at the same moment here.
	QTimer::singleShot(1100, editor, [editor, line, added]() mutable {
		for (const QFormatRange &range : added)
			line.removeOverlay(range);
		editor->viewport()->update();
	});
}

PdfViewerTweaks::PdfViewerTweaks(TxsPlugin *host)
	: QObject(host)
	, plugin(host)
{
	plugin->config().useEscForClosingEmbeddedViewer = false;
	plugin->config().pdfDocumentConfig->zoomStepFactor = zoomStep;
	qApp->installEventFilter(this);
	// A viewer restored with the session is already on screen by now, so its
	// Show event went by before the filter above was installed.
	for (int delay : {0, 2000})
		QTimer::singleShot(delay, this, &PdfViewerTweaks::customizeOpenViewers);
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
	}
#endif
	return QObject::eventFilter(watched, event);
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
	connect(viewer, &PDFDocument::syncSource, this, [this] {
		QTimer::singleShot(0, this, [this] {
			if (LatexEditorView *view = plugin->currentEditorView()) {
				vimScrollCursorLine(view->editor, VimScrollTarget::Center);
				flashCursorLine(view->editor);
			}
		});
	});

	// Fit to Window leaves margins beside a page that is taller than the
	// pane; make that button fill the width instead.
	for (QAction *action : actions) {
		if (!action->objectName().endsWith(QLatin1String("/fitToWindow")))
			continue;
		action->setToolTip(tr("Fit to Width"));
		connect(action, &QAction::triggered, viewer, [viewer] {
			if (viewer->widget())
				QMetaObject::invokeMethod(viewer->widget(), "fitWidth", Q_ARG(bool, true));
		});
	}

	// One more level in the scale menu of the status bar.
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
		auto *level = new QAction(QStringLiteral("%1%").arg(extraZoomLevel), button);
		level->setData(extraZoomLevel);
		connect(level, SIGNAL(triggered()), viewer, SLOT(zoomFromAction()));
		button->insertAction(before, level);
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
