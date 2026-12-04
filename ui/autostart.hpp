#pragma once

#include <QString>

namespace vocum {

enum class LoginMode { Off, Open, Filter };

LoginMode loginMode();
bool setLoginMode(LoginMode mode, QString &error);

}
