#ifndef FUNC_H
#define FUNC_H
#include <QString>
#include <functional>
class QBoxLayout;
class QWidget;
inline const int MainWindowWidgetCount=3;
extern int mainWindowSplitterLength[MainWindowWidgetCount];
int findWidgetIndexInLayout(QBoxLayout* layout, QWidget* widget);
extern QRect mainwindowGeometry;

/// Last folders used by the merge pairing window ("mergeARoot" / "mergeBRoot").
/// A is only a fallback: the folder the editor has open wins when there is one.
extern QString mergeARoot;
extern QString mergeBRoot;
/// Configuration lives beside the executable, independent of the shell's cwd.
QString appConfigPath();
/// Crash-recovery snapshot beside the executable, next to config and wiki.json.
QString appRuntimeStatePath();

/// DS-05: the rename dialog's "auto paste" check box (config.json).
extern bool datasetAutoPaste;

// Font registration is moved into common/ui/fonts.* with S5, and is shared by both programs.
#include "fonts.h"
#include "tagmarks.h"   // TagMarkOverride: user-defined icon/coloring

/// Per-tag icon/colour overrides, edited by the settings dialog and stored in
/// config.json ("tagDecorations"). Applied by TagMarkRegistry after its rules.
extern QVector<TagMarkOverride> tagDecorations;

/**
 * @brief Pushes the per-tag overrides into the decoration registry.
 *
 * config.json is the user's last word on a tag's look; the registry only applies
 * it. Call after the overrides changed, then refresh the views - the registry has
 * no way to announce a change.
 */
void applyTagDecorations();

/**
 * @brief Whether the right-hand tag edit popup follows the pointer for every tag.
 *
 * Off by default. Off means the popup is a preview for what the row cannot show
 * (a sentence tag or a tag whose text is elided), and only while the pointer is
 * over the *selected* one; on means the original behaviour - it opens on a click and
 * follows the pointer across every row. Stored in config.json as "tagEditPopup".
 */
extern bool tagEditPopupAlways;

/**
 * @brief setStyleSheet() only when the sheet really changes.
 *
 * Qt re-parses a stylesheet on every call, which costs on the order of a
 * millisecond for these small editor widgets. The editors set the same sheet for
 * the same state over and over - per control, per tag and per image switch - and
 * that is what made switching images slow.
 */
void setStyleSheetOnce(QWidget* widget,const QString& sheet);

/**
 * @brief Sets a widget's "linked / not linked" text colour.
 *
 * A setStyleSheet() on a QComboBox costs about 6 ms (Qt re-parses the sheet and
 * re-polishes the combo together with its popup view). The palette would be free,
 * but it is invisible for these widgets: the editors' page sheet sets
 * `*{color:white}` for everything inside it, and a sheet colour always wins over
 * a palette one - which is exactly why a captured tag stopped turning green.
 * The colour therefore goes into the widget's own sheet (which does win), and
 * only when it actually changes.
 */
void setStateTextColor(QWidget* widget,const QColor& color);

/**
 * @brief A small blue dash: the delimiter between two tag *groups* on one line.
 *
 * Inside a group the buttons are alternatives of one thing and must stay packed
 * (`open | closed | mouth`); two groups side by side are two meanings and need the
 * dash, or the whole line reads as one long strip. A plain label with its own
 * colour, because the editor pages and the LiteWindow popups do not share one
 * stylesheet.
 */
QWidget* makeGroupSeparator(QWidget* parent = nullptr);

/**
 * @brief The same delimiter, drawn as a short vertical line between two columns.
 *
 * The colour dialogs put several tag groups side by side; between columns a dash
 * would sit at an odd angle, so the delimiter turns with the layout: a 1px blue
 * line, vertically centred, in a 5px slot.
 */
QWidget* makeColumnSeparator(QWidget* parent = nullptr);

/**
 * @brief The delimiter for two stacked sections: a 1px blue line across the row.
 */
QWidget* makeRowSeparator(QWidget* parent = nullptr);

int load_config();

int save_config();

/// The tag wiki proxy currently in effect: the in-memory setting when set,
/// otherwise the `wikiProxy` value in config.json (adopting it into memory).
/// Empty means no proxy is configured, so requests go direct.
QString configuredWikiProxy();

/// Remembers a proxy discovered by scanning local ports. It is written to
/// config.json as `wikiProxy` and to wikiSettings only when no proxy is
/// configured yet; an already recorded proxy always wins. Returns the proxy
/// in effect afterwards. Call this only after a request has actually succeeded
/// through the proxy.
QString rememberDetectedWikiProxy(const QString& detected);

/// Called on the GUI thread whenever the shared proxy is written by a detected
/// proxy (update check / wiki / tag download). The wiki manager uses it to keep
/// its Proxy line edit in sync.
using WikiProxyChangedHandler = std::function<void(const QString&)>;
void setWikiProxyChangedHandler(WikiProxyChangedHandler handler);
class teTag;
std::string joinTag(const teTag& tag);

class EditorControl;
/// The custom-tag controls of the "custom" editor, in *insertion* order.
/// A QMap would sort them alphabetically and lose the user's arrangement.
using teCustomControlList = QVector<QPair<QString,EditorControl*>>;
/// Points at the custom editor's control list; owned by teEditor_custom.
extern teCustomControlList* custom_controls;

bool isOpenBracket(const std::string &s);
bool isCloseBracket(const std::string &s);

struct editorListLayout{
    QVector<QScrollArea*> pages;
    QVector<QStringList> editors;
};
extern editorListLayout editorlistlayout;
/// Fills in editors missing from a loaded/default layout (and forces the
/// decoration page into the second column).
void editorLayoutFix(editorListLayout& layout);

template<typename Container,typename T> requires requires(Container c){(*c.begin())->lock();}
int sharedIndexInWeakContainer(const Container& container, const std::shared_ptr<T>& target) {
    for (int i = 0; i < container.size(); ++i) {
        const std::weak_ptr<T>& wp = container[i];
        if (!wp.owner_before(target) && !target.owner_before(wp)) {
            return i;
        }
    }
    return -1;
}
class MainWindow;

// The log (target / macro) has been moved into common/log along with the tag layer, and is shared by the two programs.
#include "log.h"

/// Convenience wrappers kept so existing call sites stay readable.
#define qsl(x) QStringLiteral(x)
double getWindowScale(HWND hwnd);

#endif // FUNC_H
