#pragma once

#include <QString>
#include <functional>

class QObject;

namespace vocum {

enum class LoginMode { Off, Open, Filter };

inline constexpr char flatpakId[] = "com.iruixos.Vocum";
bool inVocumFlatpak();
LoginMode loginMode();
bool allowLegacyFilterLogin();
void bindLegacyLogin();
void requestLoginMode(LoginMode mode, QObject *parent, std::function<void(QString)> finished);

}
