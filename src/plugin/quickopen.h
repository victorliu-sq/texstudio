// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_QuickOpen
#define Header_TxsPlugin_QuickOpen

#include <QObject>
#include <QStringList>

class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class TxsPlugin;

/*!
 * Go to File: Command-P shows a search box over the middle of the editor.
 *
 * With nothing typed it lists the files used most recently (the plugin keeps
 * its own list, newest first, across restarts). Typing narrows the list to
 * the files of the current project (the folder of the Files panel) and the
 * recent files whose name or path matches every word typed. Up and Down
 * choose, Return opens, Escape closes.
 *
 * Print Source Code, which had Command-P, moves to Control-Shift-Command-P.
 */
class QuickOpen : public QObject
{
	Q_OBJECT

public:
	explicit QuickOpen(TxsPlugin *plugin);

	void show();
	//! How well path matches the words of query: 0 for no match, higher is better.
	static int score(const QString &query, const QString &relativePath);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void noteCurrentFile();
	void refill();
	void openCurrent();
	void hide();
	void place();
	QString projectRoot() const;
	QStringList projectFiles() const;

	TxsPlugin *plugin;
	QFrame *panel = nullptr;
	QLineEdit *input = nullptr;
	QLabel *caption = nullptr;
	QListWidget *list = nullptr;
	QStringList recent;   // newest first
	QStringList project;  // files of the project, read when the box opens
	QString root;
};

#endif
