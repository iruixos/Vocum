// The real window, using a temporary engine protocol peer and private settings.
// Only the test adapter supplies tray availability or intercepts browser links.
#define main vocum_gui_main
#include "../ui/main.cpp"
#undef main
#include "../ui/art.hpp"
#include "../ui/update_view.hpp"
#include <QAbstractItemView>
#include <QDesktopServices>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QScrollBar>
#include <QStackedWidget>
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
        auto *credits = get<QLabel>(panel, "projectCredits");
        check(credits->openExternalLinks() && credits->textInteractionFlags().testFlag(Qt::LinksAccessibleByKeyboard),
              "accessible GitHub links");
        credits->setFocus();
        for (const auto &profile : {"Zazen9", "darkharasho"}) {
            const QString url = QString("https://github.com/%1/").arg(profile);
            check(credits->text().contains("href='" + url + "'>" + profile + "</a>"), "correct GitHub credits");
        }
        press(panel, "navCompatibility");
        check(!get<QLabel>(panel, "cachyosLogo")->pixmap().isNull(), "CachyOS logo loaded");
        press(panel, "openWiki");
        check(links.last == QUrl("https://vocum.app/wiki/"), "website wiki link");
        press(panel, "openIssue");
        check(links.last == QUrl("https://github.com/iruixos/Vocum/issues/new"), "new issue link");
        press(panel, "navAbout");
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
            get(picker, "swatch1")->toggle();
            check(QColor(edit->text()) == QColor(highlights[1].hex), "accessible highlight toggle");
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
    get(d, "theme-aero")->toggle();
    check(currentStyle().id == Theme::Aero, "accessible theme toggle previews glass");
    get(d, "navVoice")->toggle();
    check(get(d, "callPreset")->isVisible(), "accessible Voice toggle reveals controls");
    get(d, "navThemes")->toggle();
    check(get(d, "theme-aero")->isVisible(), "accessible Themes toggle reveals controls");
    for (const auto &s : themeList()) {
        press(d, "theme-" + themeSlug(s.id));
        check(currentStyle().id == s.id, "theme preview");
        check(get(d, "chooseHighlight")->isVisible() == s.developer(), "highlight visibility");
        grab(&window, "orbit-" + themeSlug(s.id));
        if (s.id == Theme::Skyline) grab(d, "settings-skyline");
        if (s.id == Theme::Aero) {
            check(window.testAttribute(Qt::WA_TranslucentBackground) &&
                      d->testAttribute(Qt::WA_TranslucentBackground), "glass surfaces prepared");
            check(!aeroBlur(window) && !aeroBlur(*d), "offscreen uses the opaque Aero fallback");
            grab(d, "settings-aero");
            press(d, "navVoice");
            grab(d, "settings-aero-voice");
            press(d, "navAppearance");
            grab(d, "settings-aero-appearance");
            press(d, "navThemes");
        }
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

void testAeroSelection(QComboBox *combo, const QString &name) {
    combo->showPopup();
    auto *view = combo->view();
    check(QTest::qWaitFor([&] { return view->isVisible(); }), "Aero drop-down opened");
    const auto item = view->model()->index(1, 0);
    view->setCurrentIndex(item);
    view->scrollTo(item);
    settle();
    grab(view, name);
    const auto rect = view->visualRect(item);
    const auto image = view->viewport()->grab(rect).toImage();
    int blue = 0, ink = 0;
    for (int y = 2; y < image.height() - 2; ++y) {
        for (int x = 2; x < image.width() - 2; ++x) {
            auto color = image.pixelColor(x, y);
            if (color.blue() > 234 && color.green() > 205 && color.red() > 155 && color.red() < 230) ++blue;
            if (color.red() < 50 && color.green() < 80 && color.blue() < 110) ++ink;
        }
    }
    if (blue <= image.width() * image.height() / 3 || ink < 10)
        std::fprintf(stderr, "%s %d x %d, %d light blue pixels, %d dark pixels\n",
                     qPrintable(name), image.width(), image.height(), blue, ink);
    check(blue > image.width() * image.height() / 3 && ink >= 10, "Aero list has a light selection and dark text");
    combo->hidePopup();
    settle();
}

void testAero(VocumWindow &window, bool blur) {
    auto verify = [&](QWidget &w, bool expected) {
        check(QTest::qWaitFor([&] { return aeroBlur(w) == expected; }), "compositor support and theme agree");
        settle();
        auto shot = w.grab().toImage();
        const int alpha = shot.pixelColor(shot.width() / 2, shot.height() - 5).alpha();
        check(expected ? alpha >= 110 && alpha < 255 : alpha == 255, "glass alpha or opaque fallback");
        check(shot.pixelColor(shot.width() / 2, shot.height() / 2).alpha() == 255, "opaque content");
    };
    auto snapshot = [](QWidget &w, const QString &name) {
        grab(&w, name);
        if (qEnvironmentVariableIsSet("TEST_VOCUM_SCENE")) {
            QFile stamp(QDir::homePath() + "/scene-" + name);
            check(stamp.open(QFile::WriteOnly), "scene marker");
            stamp.close();
            check(QTest::qWaitFor([&] { return !stamp.exists(); }, 10000), "scene captured");
        }
    };
    check(currentStyle().id == Theme::Aero, "starts in Aero");
    verify(window, blur);
    snapshot(window, "aero-orbit");
    testAeroSelection(get<QComboBox>(&window, "noiseFilter"), "aero-panel-popup");
    auto *dialog = settings(window);
    press(dialog, "navVoice");
    testAeroSelection(get<QComboBox>(dialog, "voiceSensitivity"), "aero-sensitivity-popup");
    testAeroSelection(get<QComboBox>(dialog, "settingsModel"), "aero-model-popup");
    press(dialog, "navThemes");
    verify(*dialog, blur);
    snapshot(*dialog, "aero-settings");
    for (const auto &s : themeList()) {
        press(dialog, "theme-" + themeSlug(s.id));
        verify(window, s.id == Theme::Aero && blur);
        verify(*dialog, s.id == Theme::Aero && blur);
    }
    press(dialog, "cancelSettings");
    check(currentStyle().id == Theme::Aero, "cancel restores Aero");
    verify(window, blur);
    window.hide();
    settle();
    check(!aeroBlur(window), "hidden windows release blur before the next show");
    window.show();
    verify(window, blur);
    dialog = settings(window);
    verify(*dialog, blur);
    press(dialog, "layoutDock");
    press(dialog, "saveSettings");
    verify(window, blur);
    snapshot(window, "aero-dock");
    press(&window, "toggleDock");
    snapshot(window, "aero-compact");
    dialog = settings(window);
    press(dialog, "navThemes");
    press(dialog, "theme-dark");
    press(dialog, "saveSettings");
    verify(window, false);
    QFile marker(QDir::homePath() + "/passed-aero");
    check(marker.open(QFile::WriteOnly), "glass test marker");
    std::puts(blur ? "PASS translucent surfaces, switching, cancel, hide, Dock and native blur"
                   : "PASS fully opaque Aero fallback, switching, cancel, hide and Dock");
}

void testMarks(VocumWindow &window) {
    auto *updates = get<QDialog>(&window, "vocumUpdates");
    auto image = [](QWidget *owner) {
        auto *mark = get<QWidget>(owner, "updateMark");
        const qreal scale = mark->devicePixelRatioF();
        QImage result(mark->size() * scale, QImage::Format_ARGB32_Premultiplied);
        result.setDevicePixelRatio(scale);
        result.fill(Qt::transparent);
        QPainter actual(&result);
        mark->render(&actual, {}, {}, QWidget::DrawChildren);
        actual.end();
        QImage expected(result.size(), result.format());
        expected.setDevicePixelRatio(scale);
        expected.fill(Qt::transparent);
        QPainter p(&expected);
        paintMark(p, QRectF(mark->rect()).adjusted(1, 4, -1, -4), currentStyle());
        p.end();
        if (result != expected) {
            int diff = 0, maxDifference = 0;
            for (int y = 0; y < result.height(); ++y)
                for (int i = 0; i < result.width() * 4; ++i) {
                    const int delta = std::abs(int(result.constScanLine(y)[i]) - int(expected.constScanLine(y)[i]));
                    if (delta) ++diff;
                    maxDifference = std::max(maxDifference, delta);
                }
            std::fprintf(stderr, "%s DPR %.2f: %d colour differences, max %d\n",
                         currentStyle().name, scale, diff, maxDifference);
        }
        check(result == expected, "updater and panel draw the same theme mark");
        return result;
    };
    QList<QImage> seen;
    for (const auto &style : themeList()) {
        auto *d = settings(window);
        press(d, "navThemes");
        press(d, "theme-" + themeSlug(style.id));
        for (const auto &page : {"Compatibility", "About", "Voice"}) {
            press(d, QString("nav") + page);
            auto *area = qobject_cast<QScrollArea *>(d->findChild<QStackedWidget *>()->currentWidget());
            check(area && area->horizontalScrollBar()->maximum() == 0, "settings fit horizontally");
            if (d->width() >= 776 && d->height() >= 650 && QString(page) != "Voice") {
                if (area->verticalScrollBar()->maximum())
                    std::fprintf(stderr, "scroll %s %s: %d px\n", style.name, page, area->verticalScrollBar()->maximum());
                check(area->verticalScrollBar()->maximum() == 0, "About and Compatibility fit at default size");
            }
            if (style.id == Theme::Aero || style.developer())
                grab(d, themeSlug(style.id) + "-" + QString(page).toLower());
        }
        press(d, "saveSettings");
        updates->show();
        settle();
        const auto mark = image(updates);
        check(!seen.contains(mark), "update mark follows theme changes on a reused dialog");
        seen.append(mark);
        grab(updates, "updates-" + themeSlug(style.id));
        updates->close();
        for (const auto &result : {"updated", "restored"}) {
            auto *confirmation = updateResult(&window, VOCUM_VERSION, result);
            check(image(confirmation) == mark, "result mark matches update window");
            delete confirmation;
        }
    }
    auto *d = settings(window);
    press(d, "navThemes");
    press(d, "theme-the-developer");
    testPicker(d, true);
    press(d, "saveSettings");
    check(!seen.contains(image(updates)), "Developer custom highlight updates logo");
    std::puts("PASS reused update dialog and confirmation marks in all 8 themes, highlight and page fit");
}

void testCompare(VocumWindow &window) {
    auto *mic = get<QComboBox>(&window, "inputMicrophone");
    auto *monitor = get<QCheckBox>(&window, "monitorOutput");
    auto *primary = get<QPushButton>(&window, "primary");
    auto waitListen = [&] {
        check(QTest::qWaitFor([&] { return monitor->isChecked() && monitor->isEnabled(); }), "listening started");
    };
    auto idle = [&] {
        check(QTest::qWaitFor([&] { return mic->isEnabled() && !monitor->isChecked(); }), "standby restored");
    };
    auto behavior = [](const char *mode) {
        QFile config(QDir::homePath() + "/behavior");
        check(config.open(QFile::WriteOnly), "GPU test behavior");
        config.write(mode);
    };
    auto chooser = [&](const char *mode) {
        behavior(mode);
        auto *d = settings(window);
        press(d, "navMicrophone");
        auto *choice = get<QComboBox>(d, "processingGpu");
        check(QTest::qWaitFor([&] { return choice->count() == 3; }), "loaded devices or saved fallback");
        return d;
    };
    auto *d = chooser("");
    auto *choice = get<QComboBox>(d, "processingGpu");
    check(choice->currentIndex() == 0 && choice->itemText(1) != choice->itemText(2), "automatic, distinct PCI IDs");
    choice->setCurrentIndex(2);
    const auto id = choice->currentData().toString();
    grab(d, "settings-gpu");
    press(d, "cancelSettings");
    check(!QSettings().contains("processingGpu"), "cancelled GPU selection");
    d = chooser("");
    get<QComboBox>(d, "processingGpu")->setCurrentIndex(2);
    press(d, "openVoice");
    auto *volume = get<QSlider>(d, "voiceVolume");
    auto *warning = get<QLabel>(d, "boostWarning");
    volume->setValue(12);
    check(!warning->isVisible(), "no boost warning at 12");
    volume->setValue(13);
    check(warning->isVisible(), "first boost warning at 13");
    QTest::keyClick(volume, Qt::Key_End);
    check(volume->value() == 24 && warning->isVisible(), "+24 dB ceiling");
    press(d, "callPreset");
    grab(d, "settings-boost");
    press(d, "resetVolume");
    check(!warning->isVisible(), "boost warning clears");
    press(d, "settingsListen");
    waitListen();
    check(!get<QComboBox>(d, "processingGpu")->isEnabled(), "processing card locked during a preview");
    press(d, "saveSettings");
    idle();
    check(QSettings().value("processingGpu").toString() == id, "saved selected GPU");
    d = chooser("reverse");
    choice = get<QComboBox>(d, "processingGpu");
    check(choice->currentIndex() == 1 && choice->currentData() == id, "GPU survives reordered cards");
    press(d, "cancelSettings");
    d = chooser("one");
    choice = get<QComboBox>(d, "processingGpu");
    check(choice->currentData() == id && choice->currentText().contains("unavailable"), "missing selection visible");
    press(d, "saveSettings");
    check(QSettings().value("processingGpu").toString() == id, "unavailable choice retained");
    behavior("");
    check(monitor->isEnabled(), "raw button enabled while idle");
    monitor->click();
    waitListen();
    check(!mic->isEnabled() && primary->text().contains("Start filtering"), "raw input, filter off");
    grab(&window, "raw-input");
    d = settings(window);
    press(d, "navVoice");
    check(get<QComboBox>(d, "listenSource")->currentData().toBool(), "raw selection synced");
    press(d, "cancelSettings");
    waitListen();
    primary->click();
    waitListen();
    check(primary->text().contains("Stop filtering"), "switch to virtual mic while listening");
    d = settings(window);
    press(d, "navVoice");
    auto *source = get<QComboBox>(d, "listenSource");
    check(!source->currentData().toBool(), "filtering starts with processed monitoring");
    source->setCurrentIndex(1);
    waitListen();
    grab(d, "raw-during-call");
    press(d, "cancelSettings");
    waitListen();
    primary->click();
    idle();
    d = settings(window);
    press(d, "navVoice");
    source = get<QComboBox>(d, "listenSource");
    source->setCurrentIndex(1);
    press(d, "settingsListen");
    waitListen();
    source->setCurrentIndex(0);
    waitListen();
    check(!source->currentData().toBool(), "cold raw preview switched to filtered preview");
    press(d, "cancelSettings");
    idle();
    monitor->click();
    waitListen();
    monitor->click();
    idle();
    std::puts("PASS raw panel and Settings, filtered handoff, headphone source rollback, GPU drafts and +24 dB warnings");
}

void testPreview(VocumWindow &window) {
    auto *monitor = get<QCheckBox>(&window, "monitorOutput");
    auto *mic = get<QComboBox>(&window, "inputMicrophone");
    auto *model = get<QComboBox>(&window, "noiseFilter");
    auto *strength = get<QSlider>(&window, "suppression");
    auto *echo = get(&window, "echoCancellation");
    auto waitListen = [&](bool wanted) {
        check(QTest::qWaitFor([&] { return monitor->isEnabled() && monitor->isChecked() == wanted; }),
              "monitor acknowledgement");
    };
    auto open = [&] {
        auto *d = settings(window);
        press(d, "navVoice");
        return d;
    };
    auto *d = open();
    check(get(d, "settingsListen")->isEnabled(), "listen available on standby");
    press(d, "navMicrophone");
    get<QComboBox>(d, "settingsInput")->setCurrentIndex(1);
    press(d, "openVoice");
    get<QSlider>(d, "voiceVolume")->setValue(8);
    press(d, "settingsListen");
    waitListen(true);
    check(!QSettings().contains("input"), "standby preview never saves the microphone");
    press(d, "cancelSettings");
    check(QTest::qWaitFor([&] { return mic->isEnabled(); }) && mic->currentData() == "sample" &&
          !monitor->isChecked() && !QSettings().contains("voiceProcessing"), "standby preview closed");
    press(&window, "primary");
    waitListen(false);
    d = open();
    press(d, "callPreset");
    get<QSlider>(d, "voiceVolume")->setValue(6);
    get<QSlider>(d, "settingsStrength")->setValue(51);
    get<QComboBox>(d, "settingsModel")->setCurrentIndex(1);
    press(d, "settingsEcho");
    press(d, "voiceLowCut");
    press(d, "settingsListen");
    waitListen(true);
    check(strength->value() == 51 && echo->isChecked() && model->currentData() == "classic", "live draft");
    check(!QSettings().contains("voiceProcessing") && !QSettings().contains("model") &&
          !QSettings().contains("strength") && !QSettings().contains("cancelEcho"), "draft stays out of storage");
    check(QTest::qWaitFor([&] { return get<QLabel>(d, "voiceStatus")->text().contains("Gain +4"); }),
          "preview receives level events");
    grab(d, "voice-listening");
    d->close();
    settle();
    waitListen(false);
    check(strength->value() == 85 && !echo->isChecked() && model->currentData() == "temporal",
          "X restores the live filter");
    monitor->click();
    waitListen(true);
    d = open();
    check(get(d, "settingsListen")->isChecked(), "settings reflects existing monitor");
    press(d, "settingsListen");
    waitListen(false);
    get<QSlider>(d, "voiceVolume")->setValue(-12);
    QTest::keyClick(d, Qt::Key_Escape);
    settle();
    waitListen(true);
    check(!QSettings().contains("voiceProcessing"), "Escape keeps saved voice options");
    d = open();
    press(d, "settingsListen");
    waitListen(false);
    get<QSlider>(d, "voiceVolume")->setValue(9);
    press(d, "resetVolume");
    check(get<QSlider>(d, "voiceVolume")->value() == 0, "volume reset");
    get<QSlider>(d, "voiceVolume")->setValue(-4);
    press(d, "callPreset");
    get<QSlider>(d, "settingsStrength")->setValue(78);
    get<QComboBox>(d, "settingsModel")->setCurrentIndex(1);
    press(d, "settingsEcho");
    grab(d, "voice-aero-live");
    press(d, "saveSettings");
    const auto stored = QSettings().value("voiceProcessing").toByteArray();
    auto saved = parseVoice(QJsonDocument::fromJson(stored).object());
    check(saved && saved->volumeDb == -4 && saved->autoGain && QSettings().value("cancelEcho").toBool() &&
           QSettings().value("model") == "classic" && QSettings().value("strength").toInt() == 78,
          "save commits already-previewed audio");
    d = open();
    press(d, "restoreDefaults");
    check(strength->value() == 85 && !echo->isChecked(), "defaults preview");
    press(d, "cancelSettings");
    check(strength->value() == 78 && echo->isChecked() && model->currentData() == "classic" &&
          QSettings().value("voiceProcessing").toByteArray() == stored, "cancel restores committed draft");
    d = open();
    get(d, "settingsListen")->click();
    d->reject(); // no event processing between request and closing the window
    settle();
    waitListen(false);
    press(&window, "primary");
    check(QTest::qWaitFor([&] { return mic->isEnabled(); }), "live preview stopped");
    d = open();
    press(d, "navMicrophone");
    get<QComboBox>(d, "settingsInput")->setCurrentIndex(1);
    press(d, "openVoice");
    press(d, "settingsListen");
    waitListen(true);
    get<QSlider>(d, "voiceVolume")->setValue(-9);
    press(d, "saveSettings");
    check(QTest::qWaitFor([&] { return mic->isEnabled(); }) && !monitor->isChecked(),
          "saving ends a standby preview");
    saved = parseVoice(QJsonDocument::fromJson(QSettings().value("voiceProcessing").toByteArray()).object());
    check(saved && saved->volumeDb == -9 && mic->currentData() == "other" && QSettings().value("input") == "other",
          "standby Save commits the staged microphone and voice settings");
    d = open();
    get<QSlider>(d, "voiceVolume")->setValue(12);
    get(d, "settingsListen")->click();
    d->reject(); // Quit during startup, before the worker can send ready.
    settle();
    check(QTest::qWaitFor([&] { return mic->isEnabled(); }) && !monitor->isChecked(),
          "cancel during standby startup releases the microphone");
    d = open();
    check(get<QSlider>(d, "voiceVolume")->value() == -9, "early cancel preserves the last saved volume");
    press(d, "cancelSettings");
    std::puts("PASS standby Listen, draft, live model, echo, gain, volume, X, Escape, save, late acknowledgement and early cancel");
}

void testSettings(VocumWindow &window) {
    auto *d = settings(window);
    for (const auto &page : {"Microphone", "Voice", "Startup", "Updates", "Compatibility", "About"}) {
        press(d, QString("nav") + page);
        if (QString(page) == "Microphone")
            check(QTest::qWaitFor([&] { return get<QComboBox>(d, "processingGpu")->count() == 3; }), "GPU list");
        grab(d, "settings-" + QString(page).toLower());
    }
    testLinks(d);
    press(d, "navVoice");
    check(get<QComboBox>(d, "voiceSensitivity")->currentIndex() == 0 && !get(d, "voiceGain")->isChecked() &&
          !get(d, "voiceLowCut")->isChecked(), "voice features opt in");
    press(d, "callPreset");
    check(get<QComboBox>(d, "voiceSensitivity")->currentIndex() == 1 && get(d, "voiceGain")->isChecked() &&
          !get(d, "settingsEcho")->isChecked() && get<QSlider>(d, "voiceTarget")->value() == -22,
          "call preset keeps playback disabled");
    grab(d, "settings-calls");
    get<QComboBox>(d, "voiceSensitivity")->setCurrentIndex(2);
    auto *threshold = get<QSlider>(d, "voiceThreshold");
    check(threshold->isVisible(), "manual opening threshold visible");
    threshold->setValue(-51);
    get<QSlider>(d, "voiceTarget")->setValue(-24);
    press(d, "voiceLowCut");
    grab(d, "settings-voice-manual");
    check(get(d, "settingsEcho")->isVisible() && !d->findChild<QWidget *>("navFilter"), "shared Voice and Filter page");
    press(d, "navMicrophone");
    press(d, "refreshInputs");
    check(QTest::qWaitFor([d] { return get(d, "refreshInputs")->isEnabled(); }), "refresh returned");
    auto *source = get<QComboBox>(d, "settingsInput");
    check(source->count() == 2, "microphone list");
    source->setCurrentIndex(1);
    grab(d, "long-input");
    press(d, "navVoice");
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
    check(!QSettings().contains("voiceProcessing"), "voice draft cancelled");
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
    press(d, "navVoice");
    check(get<QComboBox>(d, "settingsModel")->isEnabled() && get(d, "settingsEcho")->isEnabled(),
          "live filter controls");
    get<QSlider>(d, "settingsStrength")->setValue(76);
    press(d, "navVoice");
    press(d, "callPreset");
    press(d, "voiceLowCut");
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
    const auto options = parseVoice(QJsonDocument::fromJson(QSettings().value("voiceProcessing").toByteArray()).object());
    check(options == VoiceSettings{Sensitivity::Automatic, true, true}, "voice settings persisted");
    d = settings(window);
    press(d, "navVoice");
    auto *status = get<QLabel>(d, "voiceStatus");
    check(QTest::qWaitFor([&] { return status->text().contains("Threshold -53") &&
                                       status->text().contains("Gain +4"); }), "live voice telemetry");
    grab(d, "settings-voice-live");
    auto *voice = static_cast<SettingsDialog *>(d);
    voice->setVoiceLevels({{"levelDb", -4}, {"input", 1.}, {"gainDb", -6}, {"limiting", true}});
    check(get<QLabel>(d, "voiceWarning")->isVisible() && status->text().contains("Limiting"), "peak warning");
    press(d, "voiceGain");
    press(d, "cancelSettings");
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
    check(get(&window, "monitorOutput")->isEnabled() &&
          get<QComboBox>(&window, "inputMicrophone")->isEnabled() != live, "session preserved across all Dock sizes");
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
    const auto windowIcons = vocum::waylandIcons();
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
                check(QTest::qWaitFor([&] { return !watchdog->isActive() && model->isEnabled() && start->isEnabled(); }), "helper released");
                check(window.isVisible() && monitor->isEnabled() && !monitor->isChecked() &&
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
        if (scenario == "--compare" || scenario == "--marks") {
            if (scenario == "--compare") testCompare(window);
            else testMarks(window);
            app.quit();
            return;
        }
        if (scenario == "--preview") {
            testPreview(window);
            app.quit();
            return;
        }
        if (scenario == "--aero") {
            testAero(window, app.arguments().contains("--blur"));
            app.quit();
            return;
        }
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
            check(monitor->isEnabled() && model->isEnabled(), "same filtering session");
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
            check(get<QComboBox>(d, "voiceSensitivity")->currentIndex() == 1 && get(d, "voiceGain")->isChecked()
                  && get(d, "voiceLowCut")->isChecked(), "saved voice options");
            press(d, "restoreDefaults");
            check(get<QComboBox>(d, "voiceSensitivity")->currentIndex() == 0 && !get(d, "voiceGain")->isChecked()
                  && !get(d, "voiceLowCut")->isChecked(), "voice defaults");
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
            check(static_cast<SettingsDialog *>(d)->choices().audio.voice == VoiceSettings{}, "bad voice preference ignored");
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
        check(model->isEnabled() && echo->isEnabled(), "live model and echo");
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
