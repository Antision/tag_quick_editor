#ifndef TEEDITOR_DERIVE_H
#define TEEDITOR_DERIVE_H

#include "teeditor.h"
#include "tesignalwidget.h"

class EditorControl;

class teEditor_custom:public teEditor{
public:
    QVBoxLayout*mainLayout=new QVBoxLayout(this);
    QFlowLayout*flowLayout=new QFlowLayout;
    QFlowLayoutReorderer*controlReorderer=nullptr;
    teEditor_custom(TagListView*in_taglistwidget,QString&& name=QStringLiteral("custom"),QString*styleSheet=nullptr,QWidget*parent=nullptr);
    teCustomControlList string_controls;
    customControlWidget controlWidget;
    EditorControl* findControl(const QString& str) const;
    void removeControl(const QString& str);
    void addControl(const QString & str);
    /// Replaces the whole control set so that the visual order matches `order`.
    void setControls(const QStringList& order);
    /// Rewrites string_controls from the current layout order (after a drag).
    void syncOrderFromLayout();
    /// Re-asks the hosting layout for room after a style/font change: the tag
    /// buttons take their height from the editor column's style sheet, and that
    /// sheet is applied *after* the editor was built (see the override).
    bool event(QEvent* event) override;
    /// Lets go of the global `custom_controls` pointer, which save_config() reads.
    /// A rebuilt editor layout deletes editors, and a pointer into a destroyed
    /// editor made the next configuration save read freed memory.
    ~teEditor_custom();
};

class teEditor_pretreat:public teEditor_standard{
public:
    teEditor_pretreat(TagListView*in_taglistwidget,QString&& name=QStringLiteral("pretreat"),QWidget*parent=nullptr);
    ~teEditor_pretreat(){}
};

class teEditor_hair_and_eyes : public teEditor_standard
{
public:
    teEditor_hair_and_eyes(TagListView*in_taglistwidget,QString&& name=QStringLiteral("hair and eyes"),QWidget*parent=nullptr);
    ~teEditor_hair_and_eyes(){}
};


class teEditor_clothes:public teEditor_standard
{
public:
    teEditor_clothes(TagListView*in_taglistwidget,QString &&name=QStringLiteral("clothes"), QWidget *parent=nullptr);
};

class teEditor_nsfw:public teEditor_standard
{
public:
    teEditor_nsfw(TagListView*in_taglistwidget,QString &&name=QStringLiteral("nsfw"), QWidget *parent=nullptr);
    /// NSFW mode off keeps the editor and every control alive and working, but
    /// hides the caption of buttons that are not captured (and the title text).
    /// The real button texts / composed tags stay untouched.
    void setTextMasked(bool masked);
    bool textMasked() const { return m_textMasked; }
    /// Ordinary check boxes reset their own stylesheet when the editor is
    /// cleared for the next picture; re-apply the mask so it survives switches.
    void clear() override;
private:
    bool m_textMasked=false;
};
#endif // TEEDITOR_DERIVE_H
