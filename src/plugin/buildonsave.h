// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_BuildOnSave
#define Header_TxsPlugin_BuildOnSave

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>

class TxsPlugin;

/*!
 * Keep the PDF preview current without a separate build step.
 *
 * Saving a TeX file (the Save action, or :w through TxsPlugin) runs Build &
 * View when the text has changed since the last build. The document is also
 * built once when the application starts. Nothing happens while another
 * command is still running.
 */
class BuildOnSave : public QObject
{
	Q_OBJECT

public:
	explicit BuildOnSave(TxsPlugin *plugin);

public slots:
	void afterUserSave();

private:
	void buildWhenReady(int attemptsLeft);
	bool buildAndView(bool onlyIfChanged);

	TxsPlugin *plugin;
	QHash<QString, QByteArray> builtText; ///< file name -> hash of the text last built
};

#endif
