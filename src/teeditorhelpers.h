/*
 * teeditorhelpers.h - editor wide state and small helpers that the control
 * classes share, kept in a small header so each control header can include it.
 */
#pragma once
#include "teeditorcontrol.h"
#include "tetaglistwidget.h"

/// Automatic merge strength: 0 duplicates only, 1 Danbooru-safe merges,
/// 2 standard single-person merges, 3 aggressive (multi-person and generic
/// garment words). Defined in mainwindow.cpp, persisted as `mergeLevel`.
extern int mergeLevel;
extern bool MergeSwitch;
extern QStringList custom_tags;
extern teCustomControlList* custom_controls;
extern QSet<QString> all_colors;

bool is_color(const QString& color_word);
QStringList extract_colors(std::shared_ptr<teTag> tag);
/// The colour slot of a tag: (index of the first colour word, how many words it
/// spans - a shade such as "light" in front of it belongs to the slot).
QPair<int,int> is_color(const teTag& tag,int offset=0);

/// Prepositions that turn a clothes tag into an action phrase.
inline const QSet<QString> preposwords{
    qsl("in"),qsl("on"),qsl("under"),qsl("from"),qsl("through"),qsl("into"),
    qsl("onto"),qsl("inside"),qsl("beneath"),qsl("underneath"),qsl("at"),
    qsl("beside"),qsl("between"),qsl("across"),qsl("around"),qsl("against"),
    qsl("past"),qsl("toward"),qsl("towards")
};

/// Object list vocabulary (used by its filter()).
    inline QSet<QString> object1 {qsl("cum"),qsl("erection"),qsl("tentacle"),qsl("egg"),qsl("slime"),qsl("worm"),qsl("insect"),qsl("penis"),qsl("penetration")};
    inline QSet<QString> bodyparts{qsl("pussy"),qsl("ass"),qsl("body"),qsl("face"),qsl("mouth"),qsl("breasts"),qsl("uterus"),qsl("clothes"),qsl("panties"),qsl("penis"),qsl("nipples"),qsl("urethra"),qsl("stomach"),qsl("pantyhose"),qsl("shoes"),qsl("cervix")};
