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
 *
 * Builds always compile one main file, as in Overleaf. The first main file
 * that is built becomes TeXstudio's explicit root document and stays it:
 * saving a file outside that project's folder builds nothing, so wandering
 * into another paper does not switch the preview. The main file changes only
 * through "Set as Main File" in the Files panel (or TeXstudio's own
 * Options > Root Document menu), and it is remembered with the session.
 */
class BuildOnSave : public QObject
{
	Q_OBJECT

public:
	explicit BuildOnSave(TxsPlugin *plugin);

public slots:
	void afterUserSave();

	bool buildAndView(bool onlyIfChanged);

private:
	void buildWhenReady(int attemptsLeft);
	bool fixMainFile(const QString &fileName);

	TxsPlugin *plugin;
	QHash<QString, QByteArray> builtText; ///< file name -> hash of the text last built
};

#endif
