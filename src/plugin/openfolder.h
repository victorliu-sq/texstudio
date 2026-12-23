// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_OpenFolder
#define Header_TxsPlugin_OpenFolder

#include <QObject>

class TxsPlugin;

/*!
 * File > Open... (Command-O) takes a folder as well as a file.
 *
 * Choosing a folder switches to that project: its main file is found
 * (main.tex, or else the .tex file with \documentclass; a choice is offered
 * when there are several), the files of the previous project are closed, the
 * main file is opened and fixed as the file every build compiles, the Files
 * panel shows the folder, and the document is built and previewed. Choosing
 * a file opens it as before.
 */
class OpenFolder : public QObject
{
	Q_OBJECT

public:
	explicit OpenFolder(TxsPlugin *plugin);

	//! Ask for a file or a folder and open it.
	void choose();
	//! Open folder; returns false when nothing was opened.
	bool open(const QString &folder);

private:
	QStringList mainFiles(const QString &folder) const;

	TxsPlugin *plugin;
};

#endif
