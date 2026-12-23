// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_Sentences
#define Header_TxsPlugin_Sentences

#include <QObject>
#include <QStringList>

class TxsPlugin;

/*!
 * One Sentence per Line: a button at the end of the Review toolbar and an
 * entry in the Edit menu.
 *
 * Breaks the lines of the current file (of the selected lines, when there is
 * a selection) after every sentence, so that each sentence stands on its own
 * line. A single line break is a space to TeX, so the PDF stays the same.
 * One undo step takes it back.
 *
 * Left alone: the preamble, comments and lines with a comment, verbatim,
 * listings, mathematics, tables and pictures, and full stops that do not end
 * a sentence (e.g., i.e., et al., Fig., initials, a full stop before \cite or
 * \ref, or before a word that starts in lower case).
 */
class Sentences : public QObject
{
	Q_OBJECT

public:
	explicit Sentences(TxsPlugin *plugin);

	void splitCurrentFile();
	//! line broken into its sentences; one entry when there is nothing to break.
	static QStringList splitLine(const QString &line);

private:
	TxsPlugin *plugin;
};

#endif
