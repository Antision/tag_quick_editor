#ifndef TROJAN_H
#define TROJAN_H

#include <QColor>
#include <QJsonObject>
#include <QPair>
#include <QString>
#include <QVector>

#include <chrono>
#include <functional>

// Self-contained April Fools easter egg. All behaviour lives in trojan.cpp so
// the rest of the program stays unaware of it.
class TROjan final {
public:

    static constexpr bool kDebugAlwaysHaunt = false;

    static void aaaantiVirus();

private:
    using SteadyTime = std::chrono::steady_clock::time_point;

    class EggWindow;
    class GlitchWindow;
    class TrailOverlay;
    class DesktopVeil;
    class AttackWindow;
    class AttackGame;
    class AchievementToast;

    static QJsonObject tinyJsonRead(const QString& path);
    static bool trojanIsFeelingBirthdayToday();
    static bool trojanHasAlreadyHauntedThisMachine();
    static void carveFoo1IntoConfigTombstone();
    static bool userLeftDirtyLaundryLastTime();

    static int showSuspiciouslyLegitPrompt(const QString& iconPath, const QColor& iconTint,
                                           const QString& title, const QString& text,
                                           const QVector<QPair<QString, int>>& buttons,
                                           int defaultIndex);
    static void youDownloadedTheTotallyRealAntivirus(SteadyTime clickedAt);
    static void unleashTheGlitchApocalypse();
    static void startTheDesktopInvasion();
};

#endif
