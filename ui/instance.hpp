#pragma once

class KDBusService;
class QWidget;

namespace vocum {

KDBusService *claimGuiInstance();
void connectGuiActivation(KDBusService *service, QWidget &panel);

}
