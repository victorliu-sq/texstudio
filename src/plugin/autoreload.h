// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_AutoReload
#define Header_TxsPlugin_AutoReload

class TxsPlugin;

/*!
 * Reload files that another program changed on disk without asking.
 *
 * Other tools edit the sources while TeXstudio has them open. A document
 * with unsaved changes of its own is still not overwritten: TeXstudio reports
 * the conflict as it always did.
 */
void enableAutoReload(TxsPlugin *plugin);

#endif
