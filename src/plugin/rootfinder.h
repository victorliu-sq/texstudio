// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_RootFinder
#define Header_TxsPlugin_RootFinder

class TxsPlugin;

/*!
 * Make sure the file that would be compiled is a complete document.
 *
 * A chapter opened on its own is only buildable through its main file. Look
 * for a .tex file with \documentclass that includes it, in its directory and
 * up to two levels above, and load that file in the background.
 *
 * Returns false while the main file is not known. That can be temporary: the
 * link from chapter to main file may only exist after parsing, so callers
 * that can wait should try again.
 */
bool ensureRootDocument(TxsPlugin *plugin);

#endif
