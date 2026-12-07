// SPDX-License-Identifier: GPL-2.0-or-later
#include "plugin/shortcuts.h"

#include "plugin/plugin.h"
#include "texstudio.h"

#include <QAction>

void installShortcuts(TxsPlugin *plugin)
{
	if (QAction *view = plugin->managedAction(QStringLiteral("main/tools/view"))) {
		QList<QKeySequence> shortcuts = view->shortcuts();
		for (const QKeySequence &extra : {QKeySequence(Qt::CTRL | Qt::Key_Return), QKeySequence(Qt::CTRL | Qt::Key_Enter)}) {
			if (!shortcuts.contains(extra))
				shortcuts << extra;
		}
		view->setShortcuts(shortcuts);
	}
}

void releaseShortcut(TxsPlugin *plugin, const QKeySequence &sequence)
{
	const QList<QAction *> actions = plugin->window()->findChildren<QAction *>();
	for (QAction *action : actions) {
		QList<QKeySequence> shortcuts = action->shortcuts();
		if (shortcuts.removeAll(sequence) > 0)
			action->setShortcuts(shortcuts);
	}
}
