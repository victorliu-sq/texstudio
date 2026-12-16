// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/autoreload.h"

#include "configmanager.h"
#include "editors.h"
#include "latexeditorview.h"
#include "latexeditorview_config.h"
#include "plugin/plugin.h"
#include "qeditor.h"

#include <QTimer>

static void applyToOpenEditors(TxsPlugin *plugin)
{
	const QList<LatexEditorView *> views = plugin->editors()->editors();
	for (LatexEditorView *view : views) {
		if (!view || !view->editor)
			continue;
		view->editor->setIgnoreExternalChanges(false);
		view->editor->setSilentReloadOnExternalChanges(true);
	}
}

void enableAutoReload(TxsPlugin *plugin)
{
	// Editors opened from now on read these two options.
	plugin->config().editorConfig->monitorFilesForExternalChanges = true;
	plugin->config().editorConfig->silentReload = true;
	// Editors that a restored session opened earlier already read them.
	for (int delay : {0, 2000})
		QTimer::singleShot(delay, plugin, [plugin] { applyToOpenEditors(plugin); });
}
