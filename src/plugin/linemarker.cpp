// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/linemarker.h"

#include "plugin/plugin.h"
#include "qdocument.h"
#include "qdocument_p.h"
#include "qdocumentline.h"
#include "qeditor.h"

#include <QApplication>
#include <QEvent>
#include <QPaintEvent>
#include <QPainter>

namespace {
// Stock TeXstudio keeps 5 pixels between the edge and the text.
const qreal padding = 16;
const qreal dotRadius = 2.2;
} // namespace

LineMarker::LineMarker(TxsPlugin *plugin)
	: QObject(plugin)
{
	QDocumentPrivate::m_leftPadding = padding;
	qApp->installEventFilter(this);
}

bool LineMarker::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() != QEvent::Paint || painting || !watched->isWidgetType())
		return false;
	auto *editor = qobject_cast<QEditor *>(watched->parent());
	if (!editor || editor->viewport() != watched || !editor->document())
		return false;

	// Let the editor paint itself, then draw on top of it.
	painting = true;
	QCoreApplication::sendEvent(watched, event);
	painting = false;

	QDocument *document = editor->document();
	const QRect exposed = static_cast<QPaintEvent *>(event)->rect();
	const qreal x = document->impl()->leftMarginAndPadding() - padding / 2 - editor->horizontalOffset();
	if (x + dotRadius < exposed.left() || x - dotRadius > exposed.right())
		return true;
	QPainter painter(static_cast<QWidget *>(watched));
	painter.setRenderHint(QPainter::Antialiasing);
	QColor colour = editor->palette().color(QPalette::Text);
	colour.setAlpha(120);
	painter.setPen(Qt::NoPen);
	painter.setBrush(colour);
	const qreal rowHeight = QDocument::getLineSpacing();
	const int last = qMin(editor->getLastVisibleLine(), document->lines() - 1);
	for (int i = qMax(0, editor->getFirstVisibleLine()); i <= last; ++i) {
		const QDocumentLine line = document->line(i);
		if (!line.isValid() || line.isHidden() || line.text().trimmed().isEmpty())
			continue;
		const qreal y = editor->lineRect(i).top() + rowHeight / 2;
		if (y + dotRadius < exposed.top() || y - dotRadius > exposed.bottom())
			continue;
		painter.drawEllipse(QPointF(x, y), dotRadius, dotRadius);
	}
	return true;
}
