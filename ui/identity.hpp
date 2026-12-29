#pragma once

#include <QString>
#include <string_view>

namespace vocum {
// Keep release identity independent of the launcher name or installation
// path. A signed AppImage can replace the other channel at the same path.
inline constexpr bool beta = std::string_view(VOCUM_VERSION).find("beta") != std::string_view::npos;
inline QString profileName() { return beta ? QStringLiteral("VocumBeta") : QStringLiteral("Vocum"); }
inline QString appTitle() { return beta ? QStringLiteral("Vocum Beta") : QStringLiteral("Vocum"); }
inline QString loginFlag(bool filter) {
    return (filter ? QStringLiteral("--login-filter-") : QStringLiteral("--login-")) +
           (beta ? QStringLiteral("beta") : QStringLiteral("stable"));
}
}
