// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_FilesPanel
#define Header_TxsPlugin_FilesPanel

#include <QElapsedTimer>
#include <QObject>
#include <QString>

class QKeyEvent;
class TxsPlugin;

/*!
 * Keyboard access to the Files tree in the side panel.
 *
 *  - Command-Shift-E opens the side panel if needed and moves to the tree,
 *    always with a row selected; pressed again in the tree, it hides the
 *    side panel. The key used to insert \emph.
 *  - In the tree, typing letters jumps to the next visible entry whose name
 *    contains them (names starting with them first); the typed text is
 *    forgotten after a second. Return opens a file or folds a folder,
 *    Escape returns to the editor.
 *  - The side panel starts on the Files tab.
 */
class FilesPanel : public QObject
{
	Q_OBJECT

public:
	explicit FilesPanel(TxsPlugin *plugin);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void focusOrClose();
	bool keyPress(QKeyEvent *event);

	TxsPlugin *plugin;
	QString searchText;
	QElapsedTimer searchTimer;
};

#endif
