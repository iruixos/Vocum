// The real window, using a temporary engine protocol peer and private settings.
// Only the test adapter supplies tray availability or intercepts browser links.
#define main vocum_gui_main
#include "../ui/main.cpp"
#undef main
#include <QDesktopServices>
#include <QLabel>
#include <QLineEdit>
#include <QScrollBar>
#include <QTest>
#include <QTextBrowser>
#include <QUrl>

namespace {
using namespace vocum;
bool trayPresent = true;
bool simulatedTrayAvailable() {
    return trayPresent;
}

void check(bool ok, const char *what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", what);
        std::exit(1);
    }
}
template <class T = QAbstractButton> T *get(QWidget *owner, const QString &id) {
    auto *item = owner->findChild<T *>(id);
    check(item, qPrintable("missing " + id));
    return item;
}
void settle() {
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    for (int i = 0; i < 4; ++i)
        qApp->processEvents();
}
void grab(QWidget *widget, const QString &name) {
    settle();
    if (qEnvironmentVariableIsSet("TEST_VOCUM_SCREENSHOTS")) {
        check(widget->grab().save(QDir::homePath() + "/" + name + ".png"), "snapshot");
    }
}
void press(QWidget *owner, const QString &id) {
    auto *button = get(owner, id);
    check(button->isEnabled() && button->isVisible(), qPrintable("inactive " + id));
    button->click();
    settle();
}
QDialog *settings(VocumWindow &window) {
    press(&window, "openSettings");
    auto *d = get<QDialog>(&window, "vocumSettings");
    check(qApp->activeModalWidget() == d, "settings modal");
    return d;
}
class Links final : public QTextBrowser {
  public:
    QUrl last;
    void doSetSource(const QUrl &url, QTextDocument::ResourceType) override { last = url; }
};
void testLinks(QWidget *panel) {
    Links links;
    QDesktopServices::setUrlHandler("https", &links, "setSource");
    press(panel, "vocumCredit");
    check(links.last == QUrl("https://vocum.app/"), "Vocum link");
    press(panel, "brandCredit");
    check(links.last == QUrl("https://iruixos.com"), "iruixos link");
    if (panel->objectName() == "vocumSettings") {
        const auto *meaning = get<QLabel>(panel, "vocumMeaning");
        check(meaning->isVisible() &&
                  meaning->text() == QStringLiteral("In Latin, vocum (vōcum) is the genitive plural form of vōx "
                                                    "(\"voice,\" \"sound,\" or \"word\"), "
                                                    "meaning \"of voices\" or \"of words\"."),
              "Latin etymology and macrons");
        press(panel, "openWiktionary");
        check(links.last == QUrl("https://en.wiktionary.org/wiki/vox#Latin"), "Latin Wiktionary entry");
        press(panel, "openRepository");
        check(links.last == QUrl("https://github.com/iruixos/Vocum"), "project repository");
    }
    QDesktopServices::unsetUrlHandler("https");
}
void testPicker(QDialog *dialog, bool save) {
    QTimer::singleShot(0, dialog, [save] {
        auto *picker = qApp->activeModalWidget();
        check(picker && picker->objectName() == "highlightPicker", "colour modal");
        auto *edit = get<QLineEdit>(picker, "customHex");
        for (const auto &invalid : {"#fff", "#11112222", "red", "bad", "123456", "#ﬀ44444", " #123456"}) {
            edit->setText(invalid);
            check(!get(picker, "applyColour")->isEnabled(), "invalid hex must not save");
        }
        if (save) {
            for (int i = 0; i < int(std::size(highlights)); ++i) {
                press(picker, "swatch" + QString::number(i));
                const auto &s = currentStyle();
                check(s.selection == QColor(highlights[i].hex) && s.selection == QColor(edit->text()),
                      "exact preset");
                check(s.developer() && s.buttonInk() == contrastInk(s.selection), "highlight foreground");
                if (i == 13) grab(picker, "highlight-picker");
            }
            edit->setText("#083F68");
            check(currentStyle().selection == QColor("#083f68"), "custom preview");
            press(picker, "defaultColour");
            check(currentStyle().selection == QColor("#ffc53d"), "restore gold");
            press(picker, "swatch15");
        } else
            edit->setText("#0099e2");
        press(picker, save ? "applyColour" : "cancelColour");
    });
    press(dialog, "chooseHighlight");
}

void testThemes(VocumWindow &window) {
    auto *d = settings(window);
    grab(d, "settings-appearance");
    check(get(d, "layoutOrbit")->isChecked() && !get(d, "minimiseToTray")->isChecked(), "first run defaults");
    check(!d->findChild<QAbstractButton *>("layoutStudio"), "only Orbit and Dock");
    press(d, "browseThemes");
    check(themeList().size() == 8, "eight themes");
    grab(d, "settings-themes");
    for (const auto &s : themeList()) {
        press(d, "theme-" + themeSlug(s.id));
        check(currentStyle().id == s.id, "theme preview");
        check(get(d, "chooseHighlight")->isVisible() == s.developer(), "highlight visibility");
        grab(&window, "orbit-" + themeSlug(s.id));
        if (s.id == Theme::Skyline) grab(d, "settings-skyline");
    }
    press(d, "theme-the-developer");
    grab(d, "settings-developer");
    testPicker(d, false);
    check(currentStyle().selection == QColor("#ffc53d"), "picker cancel");
    testPicker(d, true);
    check(currentStyle().selection == QColor("#9b1b30"), "garnet");
    grab(&window, "orbit-garnet");
    grab(d, "settings-garnet");
    QTest::keyClick(d, Qt::Key_Escape);
    settle();
    check(currentStyle().id == Theme::Dark, "escape restores colours");
    check(!QSettings().contains("developerHighlight"), "draft not persisted");
}

void testSettings(VocumWindow &window) {
    auto *d = settings(window);
    for (const auto &page : {"Microphone", "Filter", "Startup", "Updates", "About"}) {
        press(d, QString("nav") + page);
        grab(d, "settings-" + QString(page).toLower());
    }
    testLinks(d);
    press(d, "navMicrophone");
    press(d, "refreshInputs");
    check(QTest::qWaitFor([d] { return get(d, "refreshInputs")->isEnabled(); }), "refresh returned");
    auto *source = get<QComboBox>(d, "settingsInput");
    check(source->count() == 2, "microphone list");
    source->setCurrentIndex(1);
    grab(d, "long-input");
    press(d, "navFilter");
    get<QComboBox>(d, "settingsModel")->setCurrentIndex(1);
    press(d, "settingsEcho");
    get<QSlider>(d, "settingsStrength")->setValue(12);
    press(d, "navAppearance");
    press(d, "layoutDock");
    press(d, "reduceMotion");
    get<QComboBox>(d, "meterStyle")->setCurrentIndex(1);
    press(d, "navStartup");
    check(get(d, "loginMode0")->isChecked(), "isolated login default");
    press(d, "loginMode2");
    press(d, "minimiseToTray");
    press(d, "cancelSettings");
    auto *sourceMain = get<QComboBox>(&window, "inputMicrophone");
    check(sourceMain->currentData() == "sample" && get<QSlider>(&window, "suppression")->value() == 85,
          "audio edits cancelled");
    check(!get(&window, "echoCancellation")->isChecked() && loginMode() == LoginMode::Off,
          "echo and login cancelled");
    check(!get(&window, "toggleDock")->isVisible() && !QSettings().contains("minimiseToTray"),
          "layout and tray cancelled");
    d = settings(window);
    press(d, "navStartup");
    press(d, "loginMode1");
    press(d, "minimiseToTray");
    grab(d, "settings-tray");
    press(d, "saveSettings");
    check(loginMode() == LoginMode::Open && QSettings().value("minimiseToTray").toBool(), "login and tray saved");
    check(!window.close() && !window.isVisible(), "idle X hides to tray");
    window.show();
    settle();
}

void testDial(QSlider *strength) {
    QTest::keyClick(strength, Qt::Key_End);
    check(strength->value() == 100, "keyboard maximum");
    QTest::keyClick(strength, Qt::Key_Down, Qt::ShiftModifier);
    check(strength->value() == 95, "shift increment");
    QTest::keyClick(strength, Qt::Key_Home);
    check(strength->value() == 0, "keyboard minimum");
    const auto center = strength->rect().center();
    QTest::mouseClick(strength, Qt::LeftButton, {}, center - QPoint(0, 100));
    check(qAbs(strength->value() - 50) <= 1, "outer ring");
    QTest::mousePress(strength, Qt::LeftButton, {}, center);
    QTest::mouseMove(strength, center - QPoint(0, 32));
    QTest::mouseRelease(strength, Qt::LeftButton, {}, center - QPoint(0, 32));
    check(strength->value() > 60, "vertical drag");
    QTest::mouseDClick(strength, Qt::LeftButton, {}, center);
    check(strength->value() == 85, "double-click reset");
}

void testDock(VocumWindow &window) {
    auto *d = settings(window);
    press(d, "navFilter");
    check(!get<QComboBox>(d, "settingsModel")->isEnabled() && !get(d, "settingsEcho")->isEnabled(),
          "settings filter lock");
    get<QSlider>(d, "settingsStrength")->setValue(76);
    press(d, "navMicrophone");
    check(!get<QComboBox>(d, "settingsInput")->isEnabled() && !get(d, "refreshInputs")->isEnabled(),
          "settings input lock");
    press(d, "navAppearance");
    press(d, "layoutDock");
    press(d, "saveSettings");
    check(get(&window, "toggleDock")->isVisible() && get(&window, "primary")->text() == "Stop",
          "live layout switch");
    auto *strength = get<QSlider>(&window, "suppression");
    check(strength->value() == 76, "save sends strength");
    strength->setValue(85);
    grab(&window, "dock");
    testLinks(&window);
    const auto large = window.size();
    press(&window, "toggleDock");
    check(window.height() < 120 && !get(&window, "vocumCredit")->isVisible(), "compact Dock");
    grab(&window, "dock-compact");
    press(&window, "toggleDock");
    check(window.size() == large && get(&window, "vocumCredit")->isVisible(), "Dock restore");
    d = settings(window);
    press(d, "navThemes");
    for (const auto &s : themeList()) {
        press(d, "theme-" + themeSlug(s.id));
        grab(&window, "dock-" + themeSlug(s.id));
    }
    press(d, "theme-the-developer");
    testPicker(d, true);
    press(d, "navAppearance");
    press(d, "reduceMotion");
    get<QComboBox>(d, "meterStyle")->setCurrentIndex(1);
    press(d, "saveSettings");
    check(!allowsMotion(window), "manual reduced motion");
    grab(&window, "dock-garnet");
    check(get(&window, "monitorOutput")->isEnabled(), "filter survived theme and layout changes");
}

void checkDockBounds(VocumWindow &window, bool compact) {
    settle();
    auto *panel = get<QWidget>(&window, "controlPanel");
    auto *scroll = window.findChild<QScrollArea *>(Qt::FindDirectChildrenOnly);
    check(scroll && !scroll->horizontalScrollBar()->maximum() && !scroll->verticalScrollBar()->maximum(),
          "Dock must fit its viewport");
    const auto fits = [&](const char *id, bool visible) {
        auto *w = get<QWidget>(panel, id);
        const QRect bounds(w->mapTo(&window, QPoint()), w->size());
        check(w->isVisible() == visible && (!visible || (!bounds.isEmpty() && window.rect().contains(bounds))),
              qPrintable(QString("Dock bounds for %1 at %2 × %3").arg(id).arg(window.width()).arg(window.height())));
    };
    for (const auto *name : {"primary", "suppression", "percentage", "monitorOutput", "openSettings", "toggleDock"})
        fits(name, true);
    for (const auto *name : {"inputMicrophone", "noiseFilter", "echoCancellation", "hideToTray", "vocumCredit",
                             "brandCredit", "vocumVersion"})
        fits(name, !compact);
}

void testDockGeometry(VocumWindow &window) {
    const bool live = currentStyle().developer();
    const auto theme = themeSlug(currentStyle().id);
    const auto activate = [](QWidget *widget) {
        if (QGuiApplication::platformName() == "wayland") {
            // Qt 6.8's Wayland plugin can silently substitute an exposure
            // check for qWaitForWindowActive. Require the actual focus change.
            check(QTest::qWaitFor([widget] { return widget->isVisible() && widget->isActiveWindow(); }),
                  qPrintable("test window activated: " + widget->objectName()));
            // Allow the native surface to present after the activation event.
            QTest::qWait(50);
        }
        settle();
    };
    activate(&window);
    if (live) {
        press(&window, "primary");
        check(QTest::qWaitFor([&] { return get(&window, "monitorOutput")->isEnabled(); }), "live Dock fixture");
    }
    auto *d = settings(window);
    activate(d);
    press(d, "layoutDock");
    press(d, "saveSettings");
    activate(&window);
    // Checking immediately inside QDialog::finished misses KWin's next configure.
    for (bool compact : {false, true}) {
        if (compact) press(&window, "toggleDock");
        const QSize target(808, compact ? 82 : 301);
        check(window.size() == target, "Dock matches the design size after activation");
        checkDockBounds(window, compact);
        grab(&window, (compact ? "strip-" : "desktop-") + theme);
        d = settings(window);
        activate(d);
        check(window.size() == target, "Settings did not resize the inactive Dock");
        press(d, "cancelSettings");
        activate(&window);
        check(window.size() == target, "Dock survived second focus handoff");
        checkDockBounds(window, compact);
    }
    window.hide();
    settle();
    window.show();
    activate(&window);
    check(window.size() == QSize(808, 82), "compact Dock still folded after reopening");
    press(&window, "toggleDock");
    check(window.size() == QSize(808, 301), "expanded Dock restored");
    d = settings(window);
    activate(d);
    press(d, "saveSettings");
    activate(&window);
    check(window.size() == QSize(808, 301), "saving Settings preserved the expanded Dock");
    checkDockBounds(window, false);
    for (const QSize size : {QSize(438, 650), QSize(525, 840)}) {
        window.resize(size);
        checkDockBounds(window, false);
        check(window.size() == size, "taller custom Dock height respected");
        grab(&window, "narrow-" + theme + "-" + QString::number(size.width()));
        press(&window, "toggleDock");
        check(window.width() == size.width() && window.height() < 145, "two-row compact Dock");
        checkDockBounds(window, true);
        press(&window, "toggleDock");
        check(window.size() == size, "restore custom Dock geometry");
    }
    // A saved height may be larger than a new display after a scale change.
    const int displayHeight = window.screen()->availableGeometry().height();
    window.resize(525, displayHeight + 40);
    press(&window, "toggleDock");
    press(&window, "toggleDock");
    check(window.width() == 525 && window.height() <= displayHeight, "expanded Dock fits a shorter screen");
    checkDockBounds(window, false);
    window.resize(808, 301);
    checkDockBounds(window, false);
    check(get(&window, "monitorOutput")->isEnabled() == live, "session preserved across all Dock sizes");
    d = settings(window);
    activate(d);
    press(d, "layoutOrbit");
    press(d, "saveSettings");
    activate(&window);
    check(window.size() == QSize(438, 650) && !get(&window, "toggleDock")->isVisible(),
          qPrintable(QString("return to Orbit at %1 × %2").arg(window.width()).arg(window.height())));
    QFile done(QDir::homePath() + "/passed-" + theme);
    check(done.open(QFile::WriteOnly), "Dock test result");
}

void testTray(VocumWindow &window) {
    check(!window.close() && !window.isVisible(), "X hides active filter");
    auto *tray = window.findChild<QSystemTrayIcon *>();
    check(window.hasTray() && tray && tray->isVisible(), "tray is visible");
    for (auto *a : tray->contextMenu()->actions())
        if (a->text() == "Open Vocum Beta") a->trigger();
    check(window.isVisible() && get(&window, "monitorOutput")->isEnabled(), "reopen after X");
    press(&window, "hideToTray");
    check(!window.isVisible(), "manual hide");
    trayPresent = false;
    QMetaObject::invokeMethod(window.findChild<QTimer *>("checkTray"), "timeout");
    check(window.isVisible() && !window.hasTray() && !get(&window, "hideToTray")->isEnabled(),
          "tray loss restores window");
    trayPresent = true;
    QMetaObject::invokeMethod(window.findChild<QTimer *>("checkTray"), "timeout");
    check(window.hasTray(), "tray recovery");
}
} // namespace

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    check(QFileInfo(enginePath()).canonicalFilePath() == qEnvironmentVariable("TEST_VOCUM_ENGINE"),
          "test engine not installed");
    app.setApplicationName("VocumBeta");
    app.setOrganizationName("Vocum");
    app.setApplicationVersion(VOCUM_VERSION);
    app.setStyle("Fusion");
    app.setQuitOnLastWindowClosed(false);
    const auto scenario = app.arguments().value(1);
    trayPresent = scenario != "--return" && scenario != "--no-tray" && scenario != "--dock-geometry";
    VocumWindow window(QIcon(":/vocum/vocum.svg"), scenario == "--missing-login",
                       scenario == "--tray-host" ? +[] { return QSystemTrayIcon::isSystemTrayAvailable(); }
                                                 : &simulatedTrayAvailable);
    window.show();
    auto *model = get<QComboBox>(&window, "noiseFilter");
    auto *echo = get<QCheckBox>(&window, "echoCancellation");
    auto *monitor = get<QCheckBox>(&window, "monitorOutput");
    auto *start = get<QPushButton>(&window, "primary");
    auto *slider = get<QSlider>(&window, "suppression");
    QTimer::singleShot(0, &app, [&] {
        if (scenario == "--missing-login" || scenario == "--missing-device") {
            auto *inputs = get<QComboBox>(&window, "inputMicrophone");
            check(QTest::qWaitFor([&] { return inputs->isEnabled(); }), "alternate inputs found");
            check(inputs->currentIndex() < 0 && !start->isEnabled(), "missing mic needs a choice");
            if (scenario == "--missing-login") {
                check(QSettings().value("input") == "missing", "login preserved original selection");
                inputs->setCurrentIndex(0);
                inputs->activated(0);
                check(start->isEnabled() && QSettings().value("input") == "sample", "manual login recovery");
            } else {
                check(inputs->count() == 3 && inputs->itemText(0) != inputs->itemText(1) &&
                          inputs->itemText(2) == "usb", "invalid and duplicate devices");
                auto *dialog = settings(window);
                check(!get(dialog, "loginMode2")->isEnabled(), "login requires a real mic");
                get<QComboBox>(dialog, "settingsInput")->setCurrentIndex(1);
                check(get(dialog, "loginMode2")->isEnabled(), "login unlocked after choice");
                press(dialog, "saveSettings");
                check(start->isEnabled() && QSettings().value("input") == "other", "explicit replacement");
            }
            app.quit();
            return;
        }
        if (scenario == "--watchdog") {
            check(QTest::qWaitFor([&] { return start->isEnabled(); }), "discovery before recovery tests");
            check(get<QComboBox>(&window, "inputMicrophone")->currentData() == "other" && slider->value() == 85,
                  "system default preferred and invalid saved strength reset");
            auto *watchdog = get<QTimer>(&window, "audioWatchdog");
            auto *listening = get<QTimer>(&window, "monitorWatchdog");
            auto *message = get<QLabel>(&window, "audioIssue");
            auto launch = [&](QByteArray mode) {
                QFile behavior(QDir::homePath() + "/behavior");
                check(behavior.open(QIODevice::WriteOnly) && behavior.write(mode) == mode.size(), "engine fixture");
                behavior.close();
                start->click();
                check(!model->isEnabled() && watchdog->isActive(), "startup watchdog armed");
            };
            auto recovered = [&](const char *reason) {
                check(QTest::qWaitFor([&] { return model->isEnabled() && start->isEnabled(); }), "helper released");
                check(window.isVisible() && !monitor->isEnabled() && !monitor->isChecked() &&
                          !watchdog->isActive() && !listening->isActive(), "idle state restored");
                check(message->text().contains(reason) && message->isVisible() == (*reason != 0), reason);
            };
            launch("hang");
            check(QTest::qWaitFor([] { return QFile::exists(QDir::homePath() + "/hung"); }), "startup stall");
            check(watchdog->interval() == 30000, "CUDA startup allowance");
            QMetaObject::invokeMethod(watchdog, "timeout");
            recovered("too long to start");
            launch("silent");
            check(QTest::qWaitFor([&] { return monitor->isEnabled(); }), "running fixture");
            window.hide();
            check(watchdog->interval() == 12000, "stream heartbeat");
            QMetaObject::invokeMethod(watchdog, "timeout");
            recovered("stopped responding");
            launch("lost-ack");
            check(QTest::qWaitFor([&] { return monitor->isEnabled(); }), "listening fixture");
            monitor->click();
            check(!monitor->isEnabled() && listening->isActive(), "waiting for listening acknowledgement");
            QMetaObject::invokeMethod(listening, "timeout");
            recovered("Listening could not be confirmed");
            launch("invalid");
            recovered("invalid message");
            launch("oversized");
            recovered("oversized message");
            launch("crash");
            recovered("stopped unexpectedly");
            launch("error");
            recovered("Fixture failed");
            launch("healthy");
            check(QTest::qWaitFor([&] { return monitor->isEnabled(); }), "healthy restart");
            monitor->click();
            check(QTest::qWaitFor([&] { return monitor->isEnabled() && monitor->isChecked(); }), "listening recovered");
            check(!listening->isActive(), "listening acknowledged");
            start->click();
            recovered("");
            app.quit();
            return;
        }
        if (scenario == "--recovery") {
            auto *refresh = get(&window, "refreshMicrophones");
            check(QTest::qWaitFor([&] { return refresh->isVisible() && refresh->isEnabled(); }), "empty scan");
            check(!start->isEnabled(), "empty scan blocks start");
            grab(&window, "no-microphones");
            auto *message = get<QLabel>(&window, "audioIssue");
            check(message->isVisible() && message->text().contains("No input") &&
                      message->mapTo(&window, message->rect().bottomLeft()).y() < window.height(),
                  "compact error visible");
            check(QFile::remove(QDir::homePath() + "/missing"), "fixture reconnect");
            press(&window, "refreshMicrophones");
            check(QTest::qWaitFor([&] { return start->isEnabled(); }), "refresh restores input");
            check(!message->isVisible() && window.height() < 120, "compact height after reconnect");
            auto *d = settings(window);
            press(d, "navMicrophone");
            get<QComboBox>(d, "settingsInput")->setCurrentIndex(1);
            press(d, "saveSettings");
            check(QSettings().value("input") == "other", "input saved from Settings");
            press(&window, "toggleDock");
            grab(&window, "reconnected");
            check(get<QComboBox>(&window, "inputMicrophone")->currentData() == "other", "long input selected");
            app.quit();
            return;
        }
        check(QTest::qWaitFor([&] { return start->isEnabled(); }), "initial scan");
        if (scenario == "--dock-geometry") {
            testDockGeometry(window);
            app.quit();
            return;
        }
        check(slider->value() == 85, "stable preferences leaked");
        if (scenario == "--tray-host") {
            // Optional integration pass on a disposable StatusNotifierWatcher bus.
            check(QTest::qWaitFor([&] { return window.hasTray(); }), "Qt found tray host");
            start->click();
            check(QTest::qWaitFor([&] { return monitor->isEnabled(); }), "tray host filter");
            check(!window.close() && !window.isVisible(), "X kept filtering behind tray icon");
            QFile hidden(QDir::homePath() + "/hidden");
            check(hidden.open(QFile::WriteOnly), "tray test marker");
            hidden.close();
            check(QTest::qWaitFor([&] { return window.isVisible(); }), "desktop activation showed panel");
            check(monitor->isEnabled() && !model->isEnabled(), "same filtering session");
            QFile opened(QDir::homePath() + "/opened");
            check(opened.open(QFile::WriteOnly), "activation marker");
            return;
        }
        if (scenario == "--return") {
            check(model->currentData() == "classic" && echo->isChecked() && !monitor->isChecked(), "saved audio");
            check(window.height() < 120 && get(&window, "toggleDock")->isVisible(), "compact Dock persisted");
            check(currentStyle().id == Theme::Developer && currentStyle().selection == QColor("#9b1b30"),
                  "Developer restored");
            auto *d = settings(window);
            check(get(d, "minimiseToTray")->isChecked() && get(d, "loginMode1")->isChecked(),
                  "saved startup options");
            check(get<QComboBox>(d, "meterStyle")->currentIndex() == 1 && get(d, "reduceMotion")->isChecked(),
                  "saved appearance");
            press(d, "restoreDefaults");
            press(d, "saveSettings");
            check(currentStyle().id == Theme::Dark && !get(&window, "toggleDock")->isVisible(), "restored Orbit");
            check(loginMode() == LoginMode::Off && !QSettings().value("minimiseToTray").toBool(), "startup reset");
            check(model->currentData() == "temporal" && !echo->isChecked(), "audio defaults");
            app.quit();
            return;
        }
        if (scenario == "--migration") {
            check(currentStyle().id == Theme::Dark && currentStyle().slug == QString("dark"),
                  "retired theme fallback");
            auto *d = settings(window);
            press(d, "saveSettings");
            check(QSettings().value("theme").toString() == app.arguments().value(2),
                  "future/retired setting preserved");
            check(!get(&window, "toggleDock")->isVisible(), "no removed layout");
            app.quit();
            return;
        }
        if (scenario == "--no-tray" || scenario == "--quit") {
            check(QSettings().value("minimiseToTray").toBool(), "X option enabled");
            start->click();
            check(QTest::qWaitFor([&] { return monitor->isEnabled(); }), "active close test");
            if (!trayPresent) {
                check(!window.hasTray(), "tray unavailable");
                window.close();
            } else {
                check(!window.close() && !window.isVisible(), "tray hidden on X");
                auto *tray = window.findChild<QSystemTrayIcon *>();
                for (auto *a : tray->contextMenu()->actions())
                    if (a->text() == "Quit Vocum Beta") a->trigger();
            }
            return;
        }
        check(model->currentData() == "temporal" && !echo->isChecked(), "initial model and echo");
        check(window.close() && !window.isVisible(), "default X exits even with tray");
        window.show();
        grab(&window, "preview-beta");
        testLinks(&window);
        testDial(slider);
        testThemes(window);
        testSettings(window);
        start->click();
        check(QTest::qWaitFor([&] { return monitor->isEnabled(); }), "Temporal started");
        check(!model->isEnabled() && !echo->isEnabled(), "running state");
        grab(&window, "temporal");
        testDock(window);
        testTray(window);
        start->click();
        check(QTest::qWaitFor([&] { return model->isEnabled(); }), "Temporal stopped");
        model->setCurrentIndex(1);
        echo->click();
        start->click();
        check(QTest::qWaitFor([&] { return echo->accessibleDescription() == "Playback connected"; }),
              "echo connected");
        grab(&window, "echo");
        monitor->click();
        check(QTest::qWaitFor([&] { return monitor->isEnabled() && monitor->isChecked(); }), "listening");
        check(echo->accessibleDescription() == "Paused while listening", "missing echo pause notice");
        grab(&window, "monitor");
        start->click();
        check(QTest::qWaitFor([&] { return model->isEnabled(); }), "Classic stopped");
        check(!monitor->isChecked() && echo->isChecked(), "listening reset");
        press(&window, "toggleDock");
        app.quit();
    });
    QTimer::singleShot(35000, &app, [] { check(false, "panel timeout"); });
    return app.exec();
}
