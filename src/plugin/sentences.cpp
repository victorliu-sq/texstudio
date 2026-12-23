// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/sentences.h"

#include "latexeditorview.h"
#include "plugin/plugin.h"
#include "qdocument.h"
#include "qdocumentcursor.h"
#include "qdocumentline.h"
#include "qeditor.h"

#include <QAction>
#include <QIcon>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QSet>
#include <QToolBar>

namespace {

// Environments whose lines are not prose.
const QSet<QString> &rawEnvironments()
{
	static const QSet<QString> names{
	    "verbatim", "Verbatim", "lstlisting", "minted", "comment", "filecontents",
	    "equation", "align", "alignat", "gather", "multline", "eqnarray", "displaymath", "math", "flalign",
	    "tabular", "tabularx", "tabulary", "longtable", "array", "tikzpicture", "pgfpicture",
	    "algorithm", "algorithmic", "algorithm2e", "thebibliography"};
	return names;
}

// Words whose full stop does not end a sentence, in lower case.
const QSet<QString> &abbreviations()
{
	static const QSet<QString> words{
	    "al", "fig", "figs", "eq", "eqs", "eqn", "sec", "secs", "tab", "tabs", "vs", "cf", "dr", "mr", "mrs", "ms",
	    "prof", "no", "nos", "ref", "refs", "alg", "thm", "lem", "def", "prop", "cor", "resp", "approx", "ca", "st",
	    "inc", "ltd", "co", "corp", "vol", "pp", "ed", "eds", "ch", "app"};
	return words;
}

bool hasComment(const QString &line)
{
	for (int i = 0; i < line.size(); ++i) {
		if (line.at(i) == QLatin1Char('%') && (i == 0 || line.at(i - 1) != QLatin1Char('\\')))
			return true;
	}
	return false;
}

//! Is the full stop at position not the end of a sentence?
bool endsAbbreviation(const QString &line, int position)
{
	int start = position;
	while (start > 0 && line.at(start - 1).isLetter())
		--start;
	const QString word = line.mid(start, position - start);
	if (word.isEmpty())
		return false;
	// e.g. and i.e.: the letter before the full stop follows another full stop.
	if (word.size() == 1 && start >= 2 && line.at(start - 1) == QLatin1Char('.') && line.at(start - 2).isLetter())
		return true;
	// An initial, as in "J. Smith".
	if (word.size() == 1 && word.at(0).isUpper())
		return true;
	return abbreviations().contains(word.toLower());
}

QIcon buttonIcon()
{
	// Three lines of different lengths, each with the dot that marks a line.
	QIcon icon;
	for (int size : {16, 32, 64}) {
		QPixmap pixmap(size, size);
		pixmap.fill(Qt::transparent);
		QPainter painter(&pixmap);
		painter.setRenderHint(QPainter::Antialiasing);
		const qreal unit = size / 16.0;
		const QColor colour(0x35, 0x8a, 0xe6);
		painter.setPen(Qt::NoPen);
		painter.setBrush(colour);
		const qreal lengths[] = {10, 7, 9};
		for (int row = 0; row < 3; ++row) {
			const qreal y = (3.5 + row * 4.5) * unit;
			painter.drawEllipse(QPointF(2.2 * unit, y), 1.3 * unit, 1.3 * unit);
			painter.drawRoundedRect(QRectF(5 * unit, y - 0.9 * unit, lengths[row] * unit, 1.8 * unit), 0.9 * unit, 0.9 * unit);
		}
		icon.addPixmap(pixmap);
	}
	return icon;
}

} // namespace

Sentences::Sentences(TxsPlugin *host)
	: QObject(host)
	, plugin(host)
{
	auto *action = new QAction(buttonIcon(), tr("One Sentence per Line"), this);
	action->setObjectName(QStringLiteral("txsplugin/sentenceperline"));
	action->setToolTip(tr("One Sentence per Line: break the lines of this file (or of the selection) after every sentence. The PDF stays the same."));
	connect(action, &QAction::triggered, this, &Sentences::splitCurrentFile);

	if (QAction *undo = plugin->managedAction(QStringLiteral("main/edit/undo"))) {
		const QList<QObject *> owners = undo->associatedObjects();
		for (QObject *owner : owners) {
			if (auto *menu = qobject_cast<QMenu *>(owner)) {
				menu->addSeparator();
				menu->addAction(action);
				break;
			}
		}
	}
	if (auto *toolbar = plugin->dialogParent()->findChild<QToolBar *>(QStringLiteral("Review")))
		toolbar->addAction(action);
}

QStringList Sentences::splitLine(const QString &line)
{
	QStringList parts;
	if (hasComment(line))
		return {line};
	int indentLength = 0;
	while (indentLength < line.size() && line.at(indentLength).isSpace())
		++indentLength;
	const QString indent = line.left(indentLength);
	static const QRegularExpression notASentenceStart(QStringLiteral("^\\\\(?:cite\\w*|ref|eqref|cref|Cref|autoref|pageref|footnote\\w*|label|index)\\b"));

	int start = 0;
	bool inMath = false;
	for (int i = 0; i < line.size(); ++i) {
		const QChar character = line.at(i);
		if (character == QLatin1Char('\\')) {
			++i; // the next character is escaped or starts a command name
			continue;
		}
		if (character == QLatin1Char('$')) {
			inMath = !inMath;
			continue;
		}
		if (inMath || (character != QLatin1Char('.') && character != QLatin1Char('?') && character != QLatin1Char('!')))
			continue;
		// Closing brackets and quotes belong to the sentence.
		int end = i + 1;
		while (end < line.size() && QStringLiteral(")]}'\"\u2019\u201d").contains(line.at(end)))
			++end;
		int next = end;
		while (next < line.size() && (line.at(next) == QLatin1Char(' ') || line.at(next) == QLatin1Char('\t')))
			++next;
		if (next == end || next >= line.size())
			continue;
		const QChar first = line.at(next);
		const bool startsSentence = first.isUpper() || first == QLatin1Char('`')
		                            || (first == QLatin1Char('\\') && next + 1 < line.size() && line.at(next + 1).isLetter()
		                                && !notASentenceStart.match(line.mid(next)).hasMatch());
		if (!startsSentence)
			continue;
		if (character == QLatin1Char('.') && endsAbbreviation(line, i))
			continue;
		parts << (parts.isEmpty() ? QString() : indent) + line.mid(start, end - start);
		start = next;
		i = next - 1;
	}
	if (parts.isEmpty())
		return {line};
	parts << indent + line.mid(start);
	return parts;
}

void Sentences::splitCurrentFile()
{
	LatexEditorView *view = plugin->currentEditorView();
	if (!view || !view->editor || !view->editor->document())
		return;
	QDocument *document = view->editor->document();
	QDocumentCursor cursor = view->editor->cursor();
	int first = 0, last = document->lines() - 1;
	if (cursor.hasSelection()) {
		first = cursor.selectionStart().lineNumber();
		last = cursor.selectionEnd().lineNumber();
	}

	// Which lines are prose: after \begin{document} (when the file has one)
	// and outside the environments that are not text.
	static const QRegularExpression begin(QStringLiteral("\\\\begin\\s*\\{([A-Za-z0-9]+)\\*?\\}"));
	static const QRegularExpression end(QStringLiteral("\\\\end\\s*\\{([A-Za-z0-9]+)\\*?\\}"));
	bool inBody = true;
	for (int i = 0; i < document->lines(); ++i) {
		if (document->line(i).text().contains(QLatin1String("\\begin{document}"))) {
			inBody = false;
			break;
		}
	}
	QList<QPair<int, QStringList>> changes;
	QString rawEnvironment;
	int displayMath = 0;
	for (int i = 0; i < document->lines(); ++i) {
		const QString text = document->line(i).text();
		const QString code = hasComment(text) ? QString() : text;
		if (!inBody) {
			inBody = text.contains(QLatin1String("\\begin{document}"));
			continue;
		}
		if (!rawEnvironment.isEmpty()) {
			const QRegularExpressionMatch match = end.match(text);
			if (match.hasMatch() && match.captured(1) == rawEnvironment)
				rawEnvironment.clear();
			continue;
		}
		const QRegularExpressionMatch match = begin.match(code);
		if (match.hasMatch() && rawEnvironments().contains(match.captured(1))) {
			if (!end.match(code, match.capturedEnd()).hasMatch())
				rawEnvironment = match.captured(1);
			continue;
		}
		// \[ ... \] over several lines.
		const int opened = code.count(QLatin1String("\\[")), closed = code.count(QLatin1String("\\]"));
		if (displayMath > 0 || opened > closed) {
			displayMath += opened - closed;
			continue;
		}
		if (i < first || i > last)
			continue;
		const QStringList parts = splitLine(text);
		if (parts.size() > 1)
			changes.append({i, parts});
	}
	if (changes.isEmpty()) {
		plugin->showStatusMessage(tr("One Sentence per Line: every sentence already has its own line."), 5000);
		return;
	}

	// From the end, so that the line numbers above stay right.
	int added = 0;
	document->beginMacro();
	for (int k = changes.size() - 1; k >= 0; --k) {
		QDocumentCursor line(document, changes.at(k).first, 0);
		line.movePosition(1, QDocumentCursor::EndOfLine, QDocumentCursor::KeepAnchor);
		line.replaceSelectedText(changes.at(k).second.join(QLatin1Char('\n')));
		added += changes.at(k).second.size() - 1;
	}
	document->endMacro();
	plugin->showStatusMessage(tr("One Sentence per Line: %1 line(s) broken into %2 more. Undo takes it back.").arg(changes.size()).arg(added), 8000);
}
