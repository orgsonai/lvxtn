#include "UpscalePlan.h"

#include <algorithm>

namespace UpscalePlan {

QStringList shaders(const QString &kind, int level)
{
    if (level < 0 || level >= levels)
        return {};
    if (kind == QLatin1String("film")) {
        return {level == 0 ? QStringLiteral("FSRCNNX_x2_16-0-4-1.glsl") : QStringLiteral("FSRCNNX_x2_8-0-4-1.glsl")};
    }
    if (kind == QLatin1String("anime")) {
        // 直してから大きくする。順番に意味がある
        return level == 0
            ? QStringList{QStringLiteral("Anime4K_Restore_CNN_M.glsl"), QStringLiteral("Anime4K_Upscale_CNN_x2_M.glsl")}
            : QStringList{QStringLiteral("Anime4K_Restore_CNN_S.glsl"), QStringLiteral("Anime4K_Upscale_CNN_x2_S.glsl")};
    }
    return {};
}

bool tooSlow(qint64 dropped, double fps, double speed, double seconds)
{
    // 1 割落ちると、動きが引っかかって見える。コマ数が分からない時は 24 とみなす
    const double frames = (fps > 0 ? fps : 24) * std::max(0.1, speed) * seconds;
    return double(dropped) > std::max(3.0, frames * 0.1);
}

} // namespace UpscalePlan
