// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef Header_TxsPlugin_LineMarker
#define Header_TxsPlugin_LineMarker

#include <QObject>

class TxsPlugin;

/*!
 * A small dot in front of every line of the source.
 *
 * With one sentence per line and soft wrapping, a row of the editor can be
 * the start of a line or the rest of the line above. The dot stands at the
 * first row of each line that has text; rows a long line wraps into have
 * none. It is drawn in the padding left of the text (widened to make room)
 * and is not part of the file.
 */
class LineMarker : public QObject
{
	Q_OBJECT

public:
	explicit LineMarker(TxsPlugin *plugin);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	bool painting = false;
};

#endif
