// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_PdfViewer
#define Header_TxsPlugin_PdfViewer

#include <QObject>
#include <QStringList>

class PDFDocument;
class PDFWidget;
class QWheelEvent;
class TxsPlugin;

/*!
 * Make the embedded PDF viewer behave like Overleaf's preview:
 *
 *  - a labelled Recompile button at the start of its toolbar;
 *  - a double click jumps to the matching source line;
 *  - it starts with the text selection tool instead of the magnifier;
 *  - the wheel scrolls three times as far as in stock TeXstudio;
 *  - Escape does not close it (Escape is pressed constantly in Vim mode).
 *
 * Viewers are created on demand, so they are picked up when first shown.
 */
class PdfViewerTweaks : public QObject
{
	Q_OBJECT

public:
	explicit PdfViewerTweaks(TxsPlugin *plugin);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void customizeOpenViewers();
	void customizeViewer(PDFDocument *viewer);
	void showOutline(PDFDocument *viewer);
	bool zoomByWheel(PDFWidget *page, QWheelEvent *wheel);

	TxsPlugin *plugin;
	QStringList clickedWords;    ///< the words around the last click that asked for the source
	int clickedWord = 0;         ///< which of them was under the mouse
	double wheelDegrees = 0; ///< Cmd+wheel movement not yet turned into a zoom step
};

#endif
