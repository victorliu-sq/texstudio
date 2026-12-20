// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_PdfName
#define Header_TxsPlugin_PdfName

/*!
 * Preview the PDF that carries the project's name instead of main.pdf.
 *
 * The compile script (txs-build.sh) leaves outputs/<project>.pdf, so that the
 * file can be told apart from every other main.pdf. The name is the line
 * "% !TeX pdfname = ..." in the first 20 lines of the main file, or else the
 * name of its folder, with every character that is not a letter or a digit
 * turned into "_" (what Overleaf does for its downloads). Where no such file
 * exists, TeXstudio looks for <main>.pdf as before.
 */
void enableProjectPdfName();

#endif
