// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_PdfJump
#define Header_TxsPlugin_PdfJump

#include <QStringList>

class LatexEditorView;
class TxsPlugin;

/*!
 * Put the cursor on the word that was double clicked in the PDF.
 *
 * SyncTeX only knows a line, and for text that TeX typesets later than it
 * reads it the line is somewhere else: text in the argument of a macro
 * (\textcolor{blue}{...}, \footnote{...}, a caption) gets the line of the
 * closing brace, and the title, abstract and keywords get the line of
 * \maketitle. TeXstudio then looks for the clicked words on that one line,
 * with a fuzzy match that settles for something else when they are not there.
 *
 * view is already on the line SyncTeX gave. words are the words of the PDF
 * around the click, in reading order, and words[clicked] is the one under the
 * mouse. They are looked for on that line and the lines around it, and in the
 * files those lines \input, comments left out; the cursor goes to the place
 * where the clicked word stands among the same neighbours.
 *
 * Returns the editor the cursor is in now (another one when the word is in an
 * \input file), or nullptr, with nothing changed, when it was not found.
 */
LatexEditorView *jumpToClickedWord(TxsPlugin *plugin, LatexEditorView *view, const QStringList &words, int clicked);

/*!
 * Put the cursor on the heading of a section. title is its entry in the list
 * of sections of the PDF ("2.1 Ray Tracing Algorithm"); the \section,
 * \subsection, ... line with that title is looked for in the main file and
 * the files it inputs. Returns the editor it is in, or nullptr when no heading
 * has that title (the abstract, the references).
 */
LatexEditorView *jumpToHeading(TxsPlugin *plugin, const QString &title);

#endif
