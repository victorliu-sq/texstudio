// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/pdfjump.h"

#include "latexdocument.h"
#include "latexeditorview.h"
#include "plugin/plugin.h"
#include "qdocument.h"
#include "qdocumentcursor.h"
#include "qdocumentline.h"
#include "qeditor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QRegularExpression>

namespace {

// The argument of a macro can be long: its text is looked for this far before
// the line SyncTeX gave, and a little after it for the rare opposite case.
const int linesBefore = 400;
const int linesAfter = 40;
// An \input file larger than this is not searched.
const int maxInputLines = 5000;
// How much source next to a word is searched for the words beside it in the PDF.
const int contextLength = 120;

struct Piece {
	int word; // index into the words of the PDF
	QString text;
};

//! The runs of letters and digits of the words.
QList<Piece> piecesOf(const QStringList &words)
{
	QList<Piece> pieces;
	for (int w = 0; w < words.size(); ++w) {
		const QString &text = words.at(w);
		int start = -1;
		for (int i = 0; i <= text.size(); ++i) {
			const bool inRun = i < text.size() && text.at(i).isLetterOrNumber();
			if (inRun && start < 0)
				start = i;
			if (!inRun && start >= 0) {
				pieces.append({w, text.mid(start, i - start)});
				start = -1;
			}
		}
	}
	return pieces;
}

//! The line without its comment.
QString withoutComment(const QString &line)
{
	for (int i = 0; i < line.size(); ++i) {
		if (line.at(i) == QLatin1Char('%') && (i == 0 || line.at(i - 1) != QLatin1Char('\\')))
			return line.left(i);
	}
	return line;
}

struct SourceLine {
	QString file; // empty: the file of the editor
	int number;
	QString text;
};

struct Place {
	int index = -1; // into the source lines
	int column = 0;
	int length = 0;
	int score = -1;
	int distance = 0;
};

//! The lines of fileName, from its editor when it is open.
QStringList linesOfFile(TxsPlugin *plugin, const QString &fileName)
{
	QStringList lines;
	if (LatexEditorView *open = plugin->editorViewForFile(fileName)) {
		QDocument *document = open->editor->document();
		for (int i = 0; i < document->lines() && i < maxInputLines; ++i)
			lines << document->line(i).text();
		return lines;
	}
	QFile file(fileName);
	if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
		while (!file.atEnd() && lines.size() < maxInputLines)
			lines << QString::fromUtf8(file.readLine()).remove(QLatin1Char('\n'));
	}
	return lines;
}

} // namespace

LatexEditorView *jumpToClickedWord(TxsPlugin *plugin, LatexEditorView *view, const QStringList &words, int clicked)
{
	if (!view || !view->editor || !view->editor->document() || clicked < 0 || clicked >= words.size())
		return nullptr;
	const QList<Piece> pieces = piecesOf(words);
	if (pieces.isEmpty())
		return nullptr;

	// The lines to search, in the order TeX reads them: the lines around the
	// target and, in their place, the files they \input.
	QDocument *document = view->editor->document();
	const int target = view->editor->cursor().lineNumber();
	const int first = qMax(0, target - linesBefore);
	const int last = qMin(document->lines() - 1, target + linesAfter);
	const QFileInfo here(view->editor->fileName());
	QList<QDir> bases{here.absoluteDir()};
	if (LatexDocument *main = plugin->mainDocument())
		bases.prepend(QFileInfo(main->getFileName()).absoluteDir());
	static const QRegularExpression inputCommand(QStringLiteral("\\\\(?:input|include|subfile)\\s*\\{([^}]+)\\}"));
	QList<SourceLine> lines;
	int targetIndex = 0;
	for (int i = first; i <= last; ++i) {
		const QString text = withoutComment(document->line(i).text());
		if (i == target)
			targetIndex = lines.size();
		lines.append({QString(), i, text});
		QRegularExpressionMatchIterator inputs = inputCommand.globalMatch(text);
		while (inputs.hasNext()) {
			const QString name = inputs.next().captured(1).trimmed();
			for (const QDir &base : std::as_const(bases)) {
				QString path = base.absoluteFilePath(name);
				if (!QFileInfo(path).isFile())
					path += QLatin1String(".tex");
				if (!QFileInfo(path).isFile() || QFileInfo(path) == here)
					continue;
				const QStringList inputLines = linesOfFile(plugin, path);
				for (int k = 0; k < inputLines.size(); ++k)
					lines.append({path, k, withoutComment(inputLines.at(k))});
				break;
			}
		}
	}

	// Start from the clicked word; when the source does not have it (a number
	// that comes from \ref, a symbol), from the words next to it.
	QList<int> order;
	for (int i = 0; i < pieces.size(); ++i)
		order << i;
	std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
		const int offA = qAbs(pieces.at(a).word - clicked), offB = qAbs(pieces.at(b).word - clicked);
		if (offA != offB)
			return offA < offB;
		return pieces.at(a).text.size() > pieces.at(b).text.size();
	});

	for (int anchor : std::as_const(order)) {
		const QString &word = pieces.at(anchor).text;
		if (qAbs(pieces.at(anchor).word - clicked) > 2)
			break;
		// A single character says too little on its own.
		if (word.size() < 2 && pieces.size() > 1)
			continue;
		Place best;
		for (int i = 0; i < lines.size(); ++i) {
			const QString &line = lines.at(i).text;
			for (int column = line.indexOf(word); column >= 0; column = line.indexOf(word, column + 1)) {
				// The words before and after it in the PDF, in the source
				// around this place (which may run over line ends).
				QString before = line.left(column).right(contextLength);
				for (int k = i - 1; k >= 0 && before.size() < contextLength; --k)
					before = (lines.at(k).text + QLatin1Char(' ') + before).right(contextLength);
				QString after = line.mid(column + word.size(), contextLength);
				for (int k = i + 1; k < lines.size() && after.size() < contextLength; ++k)
					after = (after + QLatin1Char(' ') + lines.at(k).text).left(contextLength);

				int score = 0;
				int end = before.size();
				for (int t = anchor - 1; t >= 0 && end > 0; --t) {
					const int found = before.lastIndexOf(pieces.at(t).text, end - before.size() - 1);
					if (found < 0)
						continue; // not in the source (a symbol, a number from \ref)
					score += 2;
					end = found;
				}
				int start = 0;
				for (int t = anchor + 1; t < pieces.size(); ++t) {
					const int found = after.indexOf(pieces.at(t).text, start);
					if (found < 0)
						continue;
					score += 2;
					start = found + pieces.at(t).text.size();
				}
				// A whole word is a better match than a part of one.
				const bool startsWord = column == 0 || !line.at(column - 1).isLetterOrNumber();
				const int wordEnd = column + word.size();
				const bool endsWord = wordEnd >= line.size() || !line.at(wordEnd).isLetterOrNumber();
				if (startsWord && endsWord)
					score += 1;

				// Text that TeX typesets late lies before the line SyncTeX gave.
				const int distance = i <= targetIndex ? targetIndex - i : 3 * (i - targetIndex);
				if (score > best.score || (score == best.score && distance < best.distance)) {
					best.index = i;
					best.column = column;
					best.length = word.size();
					best.score = score;
					best.distance = distance;
				}
			}
		}
		if (best.index < 0)
			continue;
		// Without a neighbouring word to confirm it, a word found on another
		// line could be any of its occurrences: stay where SyncTeX pointed.
		if (best.score < 2 && pieces.size() > 1 && best.index != targetIndex)
			continue;
		// A neighbour stands in for a clicked word the source does not
		// have; it needs more of the surrounding words to be believed.
		if (pieces.at(anchor).word != clicked && best.score < 4)
			continue;

		// TeXstudio marked what it took for the clicked words; unmark it.
		for (int i = 0; i < 64; ++i)
			view->removeTemporaryHighlight();
		const SourceLine &found = lines.at(best.index);
		if (!found.file.isEmpty()) {
			view = plugin->load(found.file);
			if (!view || !view->editor || !view->editor->document())
				return nullptr;
		}
		const int middle = best.column + best.length / 2;
		view->editor->setCursorPosition(found.number, middle, false);
		QDocumentCursor highlight(view->editor->document(), found.number, middle);
		highlight.movePosition(1, QDocumentCursor::StartOfWord, QDocumentCursor::MoveAnchor);
		highlight.movePosition(1, QDocumentCursor::EndOfWord, QDocumentCursor::KeepAnchor);
		if (!highlight.hasSelection()) {
			highlight = QDocumentCursor(view->editor->document(), found.number, best.column);
			highlight.movePosition(best.length, QDocumentCursor::NextCharacter, QDocumentCursor::KeepAnchor);
		}
		view->temporaryHighlight(highlight);
		return view;
	}
	return nullptr;
}
