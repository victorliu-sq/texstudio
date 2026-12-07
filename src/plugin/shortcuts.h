// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_Shortcuts
#define Header_TxsPlugin_Shortcuts

#include <QKeySequence>

class TxsPlugin;

//! Add the plugin's extra shortcuts to existing TeXstudio actions:
//! Command-Return shows the PDF at the cursor, in addition to F7.
void installShortcuts(TxsPlugin *plugin);

//! Remove a key sequence from every action of the main window, so that a
//! plugin feature can claim it.
void releaseShortcut(TxsPlugin *plugin, const QKeySequence &sequence);

#endif
