// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsCustom
#define Header_TxsCustom

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>

class Texstudio;
class PDFDocument;
class QKeyEvent;

/*!
 * Local additions that make TeXstudio behave more like Overleaf.
 *
 * Everything lives in src/custom so that merging upstream TeXstudio stays
 * easy: upstream files only create this object and declare it a friend.
 * The object attaches itself to existing actions, widgets and signals:
 *
 *  - saving a TeX file (Cmd-S or Vim's :w) builds and shows the PDF when the
 *    text has changed since the last build;
 *  - the document is built once when the application starts;
 *  - a chapter opened without its main file finds and loads that main file;
 *  - the embedded PDF viewer gets a labelled Recompile button, starts with the
 *    text-selection tool instead of the magnifier, and jumps to the source on
 *    a double click;
 *  - Cmd-Shift-E moves to the Files tree and, pressed again there, hides the
 *    side panel; in the tree, typing finds a file, Return opens it and Escape
 *    returns to the editor;
 *  - Cmd-Return jumps from the source to the PDF, and the side panel opens on
 *    the Files tab.
 */
class TxsCustom : public QObject
{
	Q_OBJECT

public:
	explicit TxsCustom(Texstudio *txs);

public slots:
	//! Call after the user saved a document.
	void afterUserSave();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void setupShortcuts();
	void focusOrCloseFiles();
	bool filesKeyPress(QKeyEvent *event);
	void buildWhenReady(int attemptsLeft);
	bool buildAndView(bool onlyIfChanged);
	bool ensureRootDocument();
	void customizeViewer(PDFDocument *viewer);

	Texstudio *txs;
	bool enabled;
	QHash<QString, QByteArray> builtText; ///< file name -> hash of the text last built
	QString searchText;                   ///< letters typed in the Files tree
	QElapsedTimer searchTimer;
};

#endif
