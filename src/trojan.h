#ifndef TROJAN_H
#define TROJAN_H

#include <QColor>
#include <QJsonObject>
#include <QPair>
#include <QString>
#include <QVector>

#include <chrono>
#include <functional>

class TROjan final {
public:

    static constexpr bool kDebugAlwaysHaunt = false;

    static void aaaantiVirus();

private:
    using SteadyTime = std::chrono::steady_clock::time_point;

    class EggWindow;      
    class GlitchWindow;   
    class TrailOverlay;   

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
    static void trojanLeavesWithAPoliteTrail();
};

#endif 
