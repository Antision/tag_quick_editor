#include "func.h"
#include "mainwindow.h"
#include"pch.h"
#include "nowheelcombobox.h"   // common/ui: a wheel must not flip closed combos
#include "suggestionsource.h"
#include "dedupenv.h"   // common/dedup: deduplication window prompt sound
#include "audio.h"
#include <QApplication>
#include <QtPlugin>
#include"tesignalwidget.h"
#include"task_runner.h"
#include"trojan.h"

#include <cstdlib>

// Static HEIC/HEIF image plugin (libheif); registered before QApplication starts.
Q_IMPORT_PLUGIN(HeifImagePlugin)

#ifndef APP_VERSION
#define APP_VERSION "1.0.0"
#endif

using namespace std;
namespace {
/// The program's tag completion source. It starts empty and answers nothing
/// until load_tags() filled `ctags`; installing it here is what keeps the editor
/// widget free of the index (TV-03).
CtagsSuggestionSource g_tagSuggestions;
}

int main(int argc, char *argv[])
{
    // Qt 6 always scales for high DPI; the attributes are Qt 5 only (and are
    // no-ops that just warn in Qt 6, including 6.12).
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication a(argc, argv);
    a.setApplicationName(QStringLiteral("Tag Quick Editor"));
    a.setApplicationVersion(QStringLiteral(APP_VERSION));
    // A wheel over a closed combo must scroll the list under the pointer instead
    // of changing the combo's value (see nowheelcombobox.h).
    installNoWheelComboBoxFilter();
    // Long-lived workers (the autocomplete refresh loop) watch this flag: once the
    // event loop is over they have to return, because the widgets they read are
    // about to be destroyed. Set from aboutToQuit so that every exit path gets it,
    // including a close the window manager sends behind our back.
    QObject::connect(&a, &QCoreApplication::aboutToQuit, [] { g_appShuttingDown = true; });
    // Global font: built-in Ubuntu, Light with master font weight (permission text is compiled into exe with the font, see: /UFL.txt)
    {
        QFont f(appFontFamily());
        if (!f.family().isEmpty()) {
            f.setWeight(QFont::Light);
            a.setFont(f);
        }
    }
    QLoggingCategory::setFilterRules(QStringLiteral("qt.gui.imageio=false"));
    setSuggestionSource(&g_tagSuggestions);
    // The caption splitter asks the same index whether a piece with a
    // period in it ("ssss.gridman", ". .", "...") is a tag.
    setTagLookup([](const QString& text) { return isKnownTagText(text); });
    load_config();
    // Caption text normalisation is always on (merge level 0).
    setTagTextNormalization(true);
    // The deduplication window (common/dedup) no longer directly adjusts the audio layer of a certain program: connect the shared prompt sound here,
    // The four regulations are the same as gi (single pair / batch / error / none removed).
    dedupenv::setSoundHandler([](DedupSound sound) {
        switch (sound) {
        case DedupSound::SingleAction:
            appaudio::playSound(appaudio::Sound::SingleAction);
            break;
        case DedupSound::BatchAction:
            appaudio::playSound(appaudio::Sound::BatchAction);
            break;
        case DedupSound::Error:
            appaudio::playSound(appaudio::Sound::Error);
            break;
        case DedupSound::NothingRemoved:
            appaudio::playSound(appaudio::Sound::NothingRemoved);
            break;
        }
    });
    // config.json is the user's last word on tag icons/colours; the registry only
    // applies them, so it has to know them before the first tag is read.
    applyTagDecorations();
    // Heap, not stack: the window has to be destroyed *before* the pool is drained
    // (its destructor is what cancels the queued thumbnail decodes), but only once
    // no worker is touching it any more. See the shutdown block below.
    MainWindow* w = new MainWindow;
    w->show();
    w->loadState();
    w->checkForUpdate();
    TROjan::aaaantiVirus();
    const int exitCode = a.exec();

    // ---- shutdown ----
    // Nothing from here on may keep the process alive: a closed window must
    // not leave a running process behind.
    g_appShuttingDown = true;

    // The autocomplete workers only look at their flag once per refresh slice, so
    // give them that slice. They are the only tasks that never end on their own.
    teWaitForTask("autocomplete", std::chrono::milliseconds(600));
    if (teOutstandingTaskCount("autocomplete") > 0) {
        // One is still inside a parse: its editor must not be deleted while it
        // reads it. Everything is on disk already, so leave without destroying
        // the widgets instead of racing them.
        teLogOutstandingTasks();
        save_config();
        std::_Exit(exitCode);
    }

    // Ask the queued thumbnail decodes to return, then let the pool drain before
    // any widget is destroyed: only then can no worker touch a widget during its
    // destructor. The wait has a deadline.
    w->cancelPendingWork();
    const bool poolIdle = thread_pool.wait_for(std::chrono::seconds(2));

    // Must happen while the window exists: it reads global_window for the splitter
    // sizes and the geometry (see save_config).
    save_config();

    if (!poolIdle) {
        // Something is blocked in a syscall we cannot cancel (a network reply that
        // never came back). Everything the user could lose is written, so end the
        // process here rather than deleting widgets a live task may still read.
        teLogOutstandingTasks();
        std::_Exit(exitCode);
    }

    // Pool is empty: destroying the window cannot race any worker, and its
    // destructor saves the state that only exists in the widgets (editors,
    // layout) as the last thing before the event loop object goes away.
    delete w;
    return exitCode;
}
