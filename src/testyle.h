#ifndef TESTYLE_H
#define TESTYLE_H

/*
 * Style sheets are centrally managed.
 *
 * This program used to scatter QSS in more than a dozen places: R"()" literals were stuffed in the constructor, stuffed in the signal control,
 * There is even a single stylesheet.cpp just to hold a string (also called "liststyle"). The result is
 * If you want to change the color of one place, it takes grep half a project, and some styles are hard-coded to only serve a certain control, so change them elsewhere.
 * That's not right.
 *
 * Now put `res/style/*.qss` in the style sheet (edited into qrc) and take it by name:
 *
 *   widget->setStyleSheet(teStyle::sheet("list"));
 * widget->setStyleSheet(teStyle::list(11)); // A few copies of parameters that need to be filled in
 *
 * Reading only happens once and is cached (QSS parsing is the expensive step, this is pure I/O).
 * The name is the file name with .qss:res/style/list.qss -> teStyle::sheet("list") removed.
 *
 * Agreement: The style that can be written into .ui is written into .ui (the effect can be directly seen in designer),
 * Only parameters that are "known at runtime" or "shared by many controls" are put here.
 */
#include <QString>

namespace teStyle {

/// The stylesheet stored in :/style/<name>.qss. Empty when there is no such file.
const QString& sheet(const QString& name);

/**
 * @brief controls.qss + secondarybutton.qss.
 *
 * The secondary button's own colours are a separate file because the add widget
 * (a window with its own legacy palette) hosts the same buttons but never gets
 * controls.qss. Anywhere that applies controls.qss and can contain a
 * SecondaryButton requests this instead.
 */
QString controls();

/**
 * @brief The tag list sheet (list.qss), with the word font size filled in.
 *
 * It is a template because the font size follows the tag list's own text size,
 * which the caller knows and the sheet cannot.
 */
QString list(int wordFontSizePt);

/**
 * @brief The scroll bar (arrow + slider + buttons at both ends).
 *
 * The TagListView in the main window is QListView. It has no original format, so the scroll bar uses
 * Qt The default arrow is almost invisible in dark theme. This style only adjusts the scroll bar and does not change the list border and
 * Font size; list() Put it in front of list.qss, ref list and the editor page keep the original style.
 */
QString scrollbar();

} // namespace teStyle

#endif // TESTYLE_H
