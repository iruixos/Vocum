// The real window, using a temporary engine protocol peer and private settings.
// Only the test adapter supplies tray availability or intercepts browser links.
#define main vocum_gui_main
#include "../ui/main.cpp"
#undef main
#include "../ui/art.hpp"
#include "../ui/update_view.hpp"
#include <QAbstractItemView>
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTest>
#include <QTextBrowser>
#include <QUrl>
#include <QtMath>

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
        const auto *repo = get(panel, "openRepository");
        const auto *button = get(panel, "openAttributions");
        check(repo->parentWidget() == button->parentWidget() && repo->geometry().right() < button->x() &&
                  repo->geometry().center().y() == button->geometry().center().y(), "Attributions beside GitHub");
        check(!panel->findChild<QLabel *>("projectCredits"), "credits moved out of About");
        links.last.clear();
        press(panel, "openAttributions");
        auto *dialog = get<QDialog>(panel, "vocumAttributions");
        check(qApp->activeModalWidget() == dialog && links.last.isEmpty(), "open credits locally");
        QString credits;
        for (auto *entry : dialog->findChildren<QLabel *>("projectCredits")) {
            check(entry->openExternalLinks() && entry->textInteractionFlags().testFlag(Qt::LinksAccessibleByKeyboard),
                  "accessible attribution links");
            credits += entry->text();
        }
        for (const auto &project : {"Zazen9/accordance", "salute-developers/giga-edge-enhance",
                                    "Zazen9/Vocom", "darkharasho/axi-design"})
            check(credits.contains(QString("https://github.com/") + project), "linked project credit");
        for (const auto &profile : {"Zazen9", "darkharasho"}) {
            const QString url = QString("https://github.com/%1/").arg(profile);
            check(credits.contains("href='" + url + "'>" + profile + "</a>"), "correct GitHub credits");
        }
        grab(dialog, "attributions");
        press(dialog, "openNotices");
        check(links.last == QUrl(beta ? "https://github.com/iruixos/Vocum/blob/beta/1.3/THIRD-PARTY.md" :
                                 "https://github.com/iruixos/Vocum/blob/main/THIRD-PARTY.md"), "full notices");
        press(dialog, "closeAttributions");
        check(qApp->activeModalWidget() == panel && !panel->findChild<QDialog *>("vocumAttributions") &&
                  get(panel, "navAbout")->isChecked(), "close returns to About");
        press(panel, "openAttributions");
        QTest::keyClick(get<QDialog>(panel, "vocumAttributions"), Qt::Key_Escape);
        settle();
        check(qApp->activeModalWidget() == panel && get(panel, "navAbout")->isChecked(), "Escape returns to About");
        std::puts("PASS About, local Attributions, contributor and project links, notices, Close and Escape");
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
        settle();
        auto *swatches = picker->findChild<QScrollArea *>();
        if (picker->width() >= 822 && picker->height() >= 474)
            check(swatches && !swatches->horizontalScrollBar()->maximum() && !swatches->verticalScrollBar()->maximum(),
                  "colour picker fits at default size");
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

void checkPeakReadings(Panel *panel, const QString &input, const QString &filtered) {
    int meters = 0;
    for (auto *child : panel->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
        if (!child->accessibleName().endsWith("peak in dBFS")) continue;
        const auto &reading = child->accessibleName().startsWith("Input") ? input : filtered;
        check(child->accessibleDescription() == reading + " dBFS", "dBFS independent of the theme");
        ++meters;
    }
    check(meters == 3, "including compact meter");
}

void testThemes(VocumWindow &window) {
    auto *panel = static_cast<Panel *>(get<QWidget>(&window, "controlPanel"));
    auto *d = settings(window);
    grab(d, "settings-appearance");
    check(get(d, "layoutOrbit")->isChecked() && !get(d, "minimiseToTray")->isChecked(), "first run defaults");
    check(!d->findChild<QAbstractButton *>("layoutStudio"), "only Orbit and Dock");
    press(d, "browseThemes");
    const QStringList slugs{"dark", "skyline", "the-developer", "retro-terminal", "aero", "vapourwave",
                            "synthesizer", "northern-lights", "celestial", "singularity", "reference", "mastering", "spectrum"};
    check(themeList().size() == size_t(slugs.size()), "thirteen themes");
    for (int i = 0; i < slugs.size(); ++i) {
        const auto &s = themeList()[i];
        check(int(s.id) == i && themeSlug(s.id) == slugs[i] && themeFromSlug(slugs[i]) == s.id,
              "unique theme IDs and stable slugs");
        auto tiles = d->findChildren<QAbstractButton *>("theme-" + slugs[i]);
        check(tiles.size() == 1 && tiles.first()->isCheckable() && tiles.first()->isEnabled() &&
              tiles.first()->accessibleName() == s.name, "one accessible tile per theme");
    }
    grab(d, "settings-themes");
    auto *dark = get(d, "theme-dark");
    auto *spectrum = get(d, "theme-spectrum");
    auto *accent = get<QComboBox>(d, "spectrumAccent");
    check(spectrum->geometry() == dark->geometry() && !accent->isVisible(), "shared Dark and Spectrum tile");
    const auto clickHalf = [&](double x, int y, QAbstractButton *which) {
        const QPoint pos(qRound(x * dark->width()), y);
        auto *hit = dark->parentWidget()->childAt(dark->pos() + pos);
        check(hit == which, "pointer lands on the visible diagonal half");
        QTest::mouseClick(hit, Qt::LeftButton, Qt::NoModifier, pos);
        settle();
        check(which->isChecked(), "click chooses that half");
    };
    clickHalf(.50, 56, spectrum);
    check(accent->isVisible() && accent->count() == 5 && accent->currentText() == "Purple", "Spectrum defaults");
    grab(d, "settings-spectrum");
    for (const auto &a : spectrumAccents) {
        accent->setCurrentText(a.name);
        settle();
        check(currentStyle().hotInk == QColor(a.link) && qApp->palette().highlight().color() == QColor(a.fill) &&
              currentStyle().colors.focus == QColor("#8cdcff"), "match Verity selection, link and focus colours");
    }
    check(QString(spectrumAccent("../invalid").name) == "Purple", "fallback for unrecognised accent");
    accent->setCurrentText("Purple");
    clickHalf(.50, 10, dark);
    clickHalf(.78, dark->height() - 14, spectrum);
    clickHalf(.18, dark->height() - 14, dark);
    QTest::keyClick(dark, Qt::Key_Right);
    check(spectrum->isChecked() && spectrum->hasFocus(), "keyboard enters Spectrum");
    QTest::keyClick(spectrum, Qt::Key_Left);
    check(dark->isChecked() && dark->hasFocus(), "keyboard returns to Dark");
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
        check(accent->isVisible() == (s.id == Theme::Spectrum), "only Spectrum shows Plasma accents");
        grab(&window, "orbit-" + themeSlug(s.id));
        panel->setLevels(.001, .0001);
        checkPeakReadings(panel, "-60.0", "-80.0");
        panel->setLevels(.000001, 0.);
        checkPeakReadings(panel, "<-99", "−∞");
        panel->setLevels(0., 0.);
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
    auto *updates = get<QWidget>(&window, "updateView");
    check(!updates->isWindow() && !updates->isVisible(), "updater starts without a separate window");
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
        for (const auto &page : {"Appearance", "Themes", "Microphone", "Voice", "Mic check", "Startup", "Updates",
                                 "Compatibility", "About"}) {
            press(d, QString("nav") + page);
            auto *area = qobject_cast<QScrollArea *>(d->findChild<QStackedWidget *>()->currentWidget());
            check(area && area->horizontalScrollBar()->maximum() == 0, "settings fit horizontally");
            if (d->width() >= 776 && d->height() >= 650) {
                if (area->verticalScrollBar()->maximum())
                    std::fprintf(stderr, "scroll %s %s: %d px\n", style.name, page, area->verticalScrollBar()->maximum());
                check(area->verticalScrollBar()->maximum() == 0, "all standard pages fit at default size");
                auto *side = get<QWidget>(d, "navigation");
                check(side->parentWidget()->rect().contains(side->geometry()), "sidebar fits at default size");
                if (style.developer() && QString(page) == "Themes") {
                    auto *chip = get(d, "chooseHighlight");
                    check(chip->isVisible() && area->viewport()->rect().contains(
                              QRect(chip->mapTo(area->viewport(), QPoint()), chip->size())),
                          "highlight fully visible without scrolling");
                }
            }
            if (style.id == Theme::Aero || style.developer() || (style.instrument() && QString(page) == "Voice"))
                grab(d, themeSlug(style.id) + "-" + QString(page).toLower());
            if (QString(page) == "Voice") {
                auto *mode = get<QComboBox>(d, "voiceSensitivity");
                const int initial = mode->currentIndex();
                mode->setCurrentIndex(2);
                press(d, "voiceGain");
                if (d->width() >= 776 && d->height() >= 650)
                    check(!area->verticalScrollBar()->maximum(), "manual sensitivity and automatic gain fit");
                if (style.developer()) grab(d, "the-developer-manual");
                mode->setCurrentIndex(initial);
                press(d, "voiceGain");
            }
            if (QString(page) == "About") {
                press(d, "openAttributions");
                auto *credits = get<QDialog>(d, "vocumAttributions");
                auto *scroll = credits->findChild<QScrollArea *>();
                check(scroll && scroll->horizontalScrollBar()->maximum() == 0, "credits fit horizontally");
                if (credits->height() >= 650) check(!scroll->verticalScrollBar()->maximum(), "credits fit by default");
                if (style.id == Theme::Aero || style.developer()) grab(credits, themeSlug(style.id) + "-attributions");
                credits->resize(420, 340);
                const bool compact = QTest::qWaitFor([&] {
                    const auto *button = get(credits, "closeAttributions");
                    return !scroll->horizontalScrollBar()->maximum() && scroll->verticalScrollBar()->maximum() > 0 &&
                           credits->rect().contains(QRect(button->mapTo(credits, QPoint()), button->size()));
                }, 2500);
                if (!compact)
                    std::fprintf(stderr, "credits %s %d×%d viewport %d×%d scrolling %d/%d\n", style.name,
                                 credits->width(), credits->height(), scroll->viewport()->width(), scroll->viewport()->height(),
                                 scroll->horizontalScrollBar()->maximum(), scroll->verticalScrollBar()->maximum());
                check(compact, "compact credits scroll with a reachable Close button");
                press(credits, "closeAttributions");
            }
        }
        press(d, "goUpdates");
        check(get(d, "navUpdates")->isChecked() && updates->isVisible() && updates->window() == d &&
              qApp->activeModalWidget() == d, "About opens the embedded updater");
        check(!d->findChild<QPushButton *>("settingsUpdates") && get(d, "openReleases")->isVisible(),
              "manual installation guidance directly in Settings");
        const auto mark = image(updates);
        check(!seen.contains(mark), "update mark follows theme changes on the embedded page");
        if (style.instrument()) {
            check(QFile::exists(":/vocum/vocum-ribbon-" + themeSlug(style.id) + ".png"),
                  "themed ribbon is part of the executable");
            const auto tile = window.windowIcon();
            check(!tile.isNull() && tile.cacheKey() == updates->windowIcon().cacheKey(),
                  "updater and window use the same icon");
            for (int size : {16, 22, 24, 32, 48, 64, 128, 256}) {
                const auto icon = tile.pixmap(QSize(size, size), 1.).toImage();
                check(icon.size() == QSize(size, size), "themed icon at the requested size");
                int bright = 0;
                for (int y = 0; y < size; ++y)
                    for (int x = 0; x < size; ++x) {
                        const auto pixel = icon.pixel(x, y);
                        bright += qAlpha(pixel) > 192 && qGray(pixel) > 100;
                    }
                check(bright > size * size / 14, "ribbon is visible against tray background");
                if (qEnvironmentVariableIsSet("TEST_VOCUM_SCREENSHOTS"))
                    check(icon.save(QDir::homePath() + "/icon-" + themeSlug(style.id) + "-" +
                                    QString::number(size) + ".png"), "icon snapshot");
            }
        }
        seen.append(mark);
        grab(d, "updates-" + themeSlug(style.id));
        for (const auto &result : {"updated", "restored"}) {
            auto *confirmation = updateResult(d, VOCUM_VERSION, result);
            check(image(confirmation) == mark, "result mark matches update page");
            delete confirmation;
        }
        press(d, "saveSettings");
        check(!updates->isVisible() && !updates->isWindow(), "page survives closing Settings");
    }
    auto *d = settings(window);
    press(d, "navThemes");
    press(d, "theme-the-developer");
    testPicker(d, true);
    press(d, "navUpdates");
    check(!seen.contains(image(updates)), "Developer custom highlight updates logo");
    press(d, "saveSettings");
    QFile marker(QDir::homePath() + "/passed-settings");
    check(marker.open(QFile::WriteOnly), "Settings test marker");
    std::puts("PASS all nine Settings pages, embedded Updates and confirmation marks across 13 themes");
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
    check(strength->value() == 51 && echo->isChecked() && model->currentData() == "temporal", "live draft");
    check(!QSettings().contains("voiceProcessing") && !QSettings().contains("model") &&
          !QSettings().contains("strength") && !QSettings().contains("cancelEcho"), "draft stays out of storage");
    check(QTest::qWaitFor([&] { return get<QLabel>(d, "voiceStatus")->text().contains("Gain +4"); }),
          "preview receives level events");
    grab(d, "voice-listening");
    d->close();
    settle();
    waitListen(false);
    check(strength->value() == 85 && !echo->isChecked() && model->currentData() == "cadence",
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
           QSettings().value("model") == "temporal" && QSettings().value("strength").toInt() == 78,
          "save commits already-previewed audio");
    d = open();
    press(d, "restoreDefaults");
    check(strength->value() == 85 && !echo->isChecked(), "defaults preview");
    press(d, "cancelSettings");
    check(strength->value() == 78 && echo->isChecked() && model->currentData() == "temporal" &&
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
    for (const auto &page : {"Microphone", "Voice", "Mic check", "Startup", "Updates", "Compatibility", "About"}) {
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
    auto *outputLevel = get<QLabel>(d, "voiceOutputLevel");
    voice->setVoiceLevels({{"levelDb", -72}, {"output", .0001}});
    check(outputLevel->text() == "-80 dBFS", "quiet output remains measurable");
    voice->setVoiceLevels({{"levelDb", -100}, {"output", .000001}});
    check(outputLevel->text() == "<-99 dBFS", "very quiet output is distinct from digital silence");
    voice->setVoiceLevels({{"levelDb", -100}, {"output", 0.}});
    check(outputLevel->text() == "Silent", "zero output is silent");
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
    const bool live = currentStyle().developer() || currentStyle().instrument();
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
    if (currentStyle().developer()) {
        auto *panel = static_cast<Panel *>(get<QWidget>(&window, "controlPanel"));
        panel->setLevels(.00367, .0001);
        grab(&window, "quiet-" + theme);
        panel->setLevels(.00367, 0.);
        grab(&window, "silent-" + theme);
    }
    if (currentStyle().instrument()) grab(&window, "live-" + theme);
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

void testThemeSave(VocumWindow &window, const QString &slug, bool restart) {
    const auto theme = themeFromSlug(slug);
    check(themeSpec(theme).instrument() || theme == Theme::Spectrum, "registered theme");
    const auto initial = restart ? theme : Theme::Aero;
    check(currentStyle().id == initial, "theme restored on launch");
    if (restart) {
        for (const QString other : {"the-developer", "aero"}) {
            auto *d = settings(window);
            press(d, "navThemes");
            check(get(d, "theme-" + slug)->isChecked(), "saved gallery selection");
            if (theme == Theme::Spectrum) {
                auto *accent = get<QComboBox>(d, "spectrumAccent");
                check(accent->currentText() == "Coral" && currentStyle().hotInk == QColor("#ffa7b3"),
                      "Spectrum accent restored on launch");
                accent->setCurrentText("Blue");
            }
            press(d, "theme-" + other);
            check(currentStyle().id == themeFromSlug(other), "return to an existing theme");
            press(d, "cancelSettings");
            check(currentStyle().id == theme, "restore theme after preview");
            if (theme == Theme::Spectrum)
                check(currentStyle().hotInk == QColor("#ffa7b3"), "restore Spectrum accent after preview");
        }
        return;
    }
    for (const QString exit : {"cancel", "escape", "close", "save"}) {
        auto *d = settings(window);
        press(d, "navThemes");
        press(d, "theme-" + slug);
        check(currentStyle().id == theme && !aeroBlur(window) && !aeroBlur(*d), "instrument preview without blur");
        if (theme == Theme::Spectrum) get<QComboBox>(d, "spectrumAccent")->setCurrentText("Coral");
        if (exit == "save") press(d, "saveSettings");
        else if (exit == "cancel") press(d, "cancelSettings");
        else if (exit == "escape") QTest::keyClick(d, Qt::Key_Escape);
        else d->close();
        settle();
        const auto expected = exit == "save" ? theme : initial;
        check(currentStyle().id == expected && QSettings().value("theme").toString() == themeSlug(expected),
              "close, cancel and Escape roll back, Save persists");
    }
}

void testLiveThemes(VocumWindow &window, bool change) {
    auto *monitor = get(&window, "monitorOutput");
    auto *echo = get(&window, "echoCancellation");
    press(&window, "primary");
    check(QTest::qWaitFor([&] { return echo->accessibleDescription() == "Playback connected"; }), "live echo");
    for (bool listen : {false, true}) {
        if (listen) {
            press(&window, "monitorOutput");
            check(QTest::qWaitFor([&] { return monitor->isEnabled() && monitor->isChecked(); }), "Listen started");
        }
        auto *d = settings(window);
        press(d, "navThemes");
        for (const auto &s : themeList()) {
            if (!s.instrument()) continue;
            if (change) press(d, "theme-" + themeSlug(s.id));
            check(monitor->isChecked() == listen && echo->isChecked() &&
                  get<QSlider>(&window, "suppression")->value() == 85 &&
                  get<QComboBox>(&window, "inputMicrophone")->currentData() == "sample" &&
                  get<QComboBox>(&window, "noiseFilter")->currentData() == "cadence",
                  "live preview preserves monitored input, model, echo and strength");
        }
        press(d, listen ? "saveSettings" : "cancelSettings");
        check(monitor->isChecked() == listen, "existing Listen belongs to the main window");
    }
    press(&window, "monitorOutput");
    check(QTest::qWaitFor([&] { return monitor->isEnabled() && !monitor->isChecked(); }), "Listen stopped");
    press(&window, "primary");
    check(QTest::qWaitFor([&] { return get<QComboBox>(&window, "inputMicrophone")->isEnabled(); }), "stop filtering");
}

void testConsoleMeter() {
    const auto empty = currentStyle().colors.meterEmpty;
    const auto bar = [](bool smooth, bool filtered, double level) {
        QImage img(520, 19, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter p(&img);
        paintMeter(p, {10, 4, 500, 10}, filtered, level, smooth);
        p.end();
        return img;
    };
    const auto smooth = bar(true, true, 1.);
    for (auto [x, color] : {std::pair{10, "#55db98"}, {325, "#55db98"}, {395, "#ffda70"},
                            {445, "#ffda70"}, {470, "#ff6060"}, {509, "#ff6060"}})
        check(smooth.pixelColor(x, 9) == QColor(color), "Mastering meter stops");
    check(smooth.pixelColor(360, 9).red() > 154 && smooth.pixelColor(360, 9).red() < 181 &&
          smooth.pixelColor(458, 9).green() > 125 && smooth.pixelColor(458, 9).green() < 186, "interpolation");
    for (bool continuous : {false, true}) {
        const auto off = bar(continuous, true, 0.);
        const auto neutral = bar(continuous, false, 1.);
        for (double level : {.03, .64, .78, .9, 1.}) {
            const auto partial = bar(continuous, true, level);
            int lit = 0;
            for (int x = 10; x < 510; ++x) {
                const auto color = partial.pixelColor(x, 9);
                const auto unlit = off.pixelColor(x, 9);
                check(!unlit.alpha() || unlit == empty, "no false signal in silence");
                if (!color.alpha() || color == empty) continue;
                // Rasterising a segment starts at a fractional x. Compare with
                // adjacent full-bar samples to allow subpixel stop rounding.
                const auto left = smooth.pixelColor(qMax(10, x - 1), 9);
                const auto right = smooth.pixelColor(qMin(509, x + 1), 9);
                auto between = [](int c, int a, int b) { return qMin(a,b) <= c && c <= qMax(a,b); };
                check(between(color.red(), left.red(), right.red()) &&
                      between(color.green(), left.green(), right.green()) &&
                      between(color.blue(), left.blue(), right.blue()), "unchanged full-width scale under clipping");
                check(neutral.pixelColor(x, 9) != color, "neutral input");
                check(x < 10 + level * 500 + 5, "lit fraction");
                ++lit;
            }
            check(lit > (continuous ? 490 : 315) * level, "lit meter visible");
        }
    }
}

void testInstruments(VocumWindow &window) {
    auto *panel = static_cast<Panel *>(get<QWidget>(&window, "controlPanel"));
    auto *dial = panel->strength;
    if (QApplication::platformName() == "offscreen") {
        // A hidden window receives a final zero when its worker stops.
        // Reopening it must never restore a stale peak or repaint silence.
        panel->setLevels(0, 0);
        settle();
        const auto quiet = dial->grab().toImage();
        panel->setLevels(1, 1);
        settle();
        window.hide();
        panel->setLevels(0, 0);
        window.show();
        settle();
        check(dial->grab().toImage() == quiet, "stopping in the tray clears the dial");
        struct Counter : QObject {
            int paints = 0;
            bool eventFilter(QObject *, QEvent *event) override {
                if (event->type() == QEvent::Paint) ++paints;
                return false;
            }
        } counter;
        panel->installEventFilter(&counter);
        for (int i = 0; i < 5; ++i) {
            panel->setLevels(0, 0);
            settle();
        }
        check(!counter.paints, "stable silence should not repaint the panel");
        panel->setLevels(.5, .5);
        settle();
        check(counter.paints > 0, "changing peaks still repaint the panel");
        panel->setLevels(0, 0);
    }
    auto *d = settings(window);
    press(d, "navThemes");
    for (const auto &s : themeList()) {
        if (!s.instrument()) continue;
        const auto name = themeSlug(s.id);
        press(d, "theme-" + name);
        if (s.id == Theme::Mastering) testConsoleMeter();
        testDial(dial);
        QTest::keyClick(dial, Qt::Key_Left);
        check(dial->value() == 84, "one-point increment");
        QTest::keyClick(dial, Qt::Key_PageUp);
        check(dial->value() == 94, "ten-point increment");
        QTest::keyClick(dial, Qt::Key_PageDown);
        check(dial->value() == 84, "ten-point decrement");
        const auto scale = std::min({dial->width() / 270., dial->height() / 244., 1.55});
        const QPointF center(dial->width() * .5, dial->height() * .5 + 11 * scale);
        const auto point = [&](int value) {
            const auto a = qDegreesToRadians(-136. + 2.72 * value);
            return center + QPointF(std::sin(a), -std::cos(a)) * (100 * scale);
        };
        for (int value : {0, 1, 50, 85, 99, 100}) {
            QTest::mouseClick(dial, Qt::LeftButton, {}, point(value).toPoint());
            check(dial->value() == value, "dial handle and hit test agree");
            for (double peak : {0., 1.}) {
                panel->setLevels(peak * .5, peak);
                const QImage dialImage = dial->grab().toImage();
                const auto grip = (point(value) * dialImage.devicePixelRatio()).toPoint();
                check(dialImage.pixelColor(grip) == s.colors.ink && dial->value() == value,
                      "handle location unaffected by peaks");
                if (peak == 0)
                    checkPeakReadings(panel, "−∞", "−∞");
                else
                    checkPeakReadings(panel, "-6.0", "0.0");
                if (qEnvironmentVariableIsSet("TEST_VOCUM_SCREENSHOTS") && dialImage.devicePixelRatio() == 1)
                    grab(dial, QString("dial-%1-%2-%3").arg(name).arg(value).arg(peak == 0 ? "quiet" : "peak"));
            }
        }
        QTest::mouseClick(dial, Qt::LeftButton, {}, (center + QPointF(0, 100 * scale)).toPoint());
        check(dial->value() == 100, "lower gap retains the previous value");
        dial->setValue(85);
        press(d, "navAppearance");
        if (!get(d, "reduceMotion")->isChecked()) press(d, "reduceMotion");
        panel->setLevels(0, 0);
        const auto idle = dial->grab().toImage();
        panel->setLevels(1, 1);
        check(!allowsMotion(*panel) && idle == dial->grab().toImage(), "art still with motion disabled");
        press(d, "reduceMotion");
        press(d, "navThemes");
    }
    d->resize(715, 435);
    auto font = d->font();
    font.setPixelSize(19);
    d->setFont(font);
    settle();
    auto *area = qobject_cast<QScrollArea *>(d->findChild<QStackedWidget *>()->currentWidget());
    check(area && !area->horizontalScrollBar()->maximum(), "large font gallery fits");
    for (const auto &s : themeList()) {
        auto *tile = get(d, "theme-" + themeSlug(s.id));
        auto *first = get(d, "theme-dark");
        const auto i = s.id == Theme::Spectrum ? 0 : int(s.id);
        check(qAbs(first->width() - tile->width()) <= 2 &&
              qAbs(tile->x() - first->x() - (i % 3) * (first->width() + 9)) <= 4 &&
              tile->y() == first->y() + (i / 3) * (first->height() + 9), "four equal rows of three");
        const auto caption = tile->fontMetrics().boundingRect(QRect(0, 0, tile->width() - 18, tile->height()),
                Qt::AlignCenter | Qt::TextWordWrap, tile->text());
        check(caption.width() <= tile->width() - 16 && caption.height() <= tile->height() - 32,
              "whole tile caption at large font");
    }
    const auto focus = [&](const QString &id) {
        auto *button = get(d, id);
        button->setFocus(Qt::TabFocusReason);
        settle();
        grab(d, "focus-" + id);
        const auto pos = button->mapTo(area->viewport(), button->rect().center());
        if (!area->viewport()->rect().contains(pos))
            std::fprintf(stderr, "gallery %d x %d, scroll %d/%d, %s at %d,%d\n", area->viewport()->width(),
                         area->viewport()->height(), area->verticalScrollBar()->value(),
                         area->verticalScrollBar()->maximum(), qPrintable(id), pos.x(), pos.y());
        check(button->hasFocus(), qPrintable("keyboard focuses " + id));
        check(area->viewport()->rect().contains(button->mapTo(area->viewport(), button->rect().center())),
              qPrintable("keyboard reaches the scrolled control " + id));
        return button;
    };
    QTest::keyClick(focus("theme-singularity"), Qt::Key_Space);
    check(currentStyle().id == Theme::Singularity, "keyboard selects the fourth row");
    grab(d, "gallery-large");
    QTest::keyClick(focus("theme-the-developer"), Qt::Key_Space);
    focus("chooseHighlight");
    grab(d, "highlights-large");
    press(d, "cancelSettings");
    std::puts("PASS gallery keyboard and large type, dial endpoints, peaks, reduced motion and Mastering meter");
}

void testSharedChoices(VocumWindow &window) {
    auto *dialog = get<QWidget>(&window, "updateView");
    auto *hold = get(dialog, "keepVersion");
    auto *pause = get<QComboBox>(dialog, "pauseChecks");
    auto *interval = get<QComboBox>(dialog, "updateInterval");
    check(QTest::qWaitFor([&] { return hold->isVisibleTo(dialog); }), "linked to Verity");
    auto *editor = settings(window);
    press(editor, "navUpdates");
    auto *area = qobject_cast<QScrollArea *>(editor->findChild<QStackedWidget *>()->currentWidget());
    check(area && !area->horizontalScrollBar()->maximum(), "linked options fit horizontally");
    check(get(dialog, "automaticUpdates")->isChecked() && interval->currentData() == 12 &&
              !get(dialog, "includePrereleases")->isChecked() && !hold->isChecked(), "Verity choices");
    press(dialog, "includePrereleases");
    press(dialog, "keepVersion");
    int index = pause->findData("fortnight");
    check(index > 0 && !get(dialog, "checkUpdates")->isEnabled(), "hold blocks a stale check");
    pause->setCurrentIndex(index);
    press(editor, "saveSettings");
    check(QTest::qWaitFor([&] { return pause->findData("resume") > 0; }), "shared save");
    editor = settings(window);
    press(editor, "navUpdates");
    check(get(dialog, "includePrereleases")->isChecked() && hold->isChecked() &&
              !get(dialog, "checkUpdates")->isEnabled(), "saved hold");
    grab(editor, "linked-choices");
    press(editor, "cancelSettings");
}

void testVersionPicker(VocumWindow &window) {
    auto *dialog = get<QWidget>(&window, "updateView");
    auto *choose = get(dialog, "chooseVersion");
    auto *versions = get<QComboBox>(dialog, "updateVersions");
    auto *legacy = get(dialog, "useLegacyV3");
    auto *prepare = get(dialog, "prepareVersion");
    auto *install = get<QPushButton>(dialog, "installUpdate");
    auto *title = get<QLabel>(dialog, "updateTitle");
    check(QTest::qWaitFor([&] { return choose->isVisibleTo(dialog); }), "updater attached");
    const QString suffix = "-" + themeSlug(currentStyle().id);
    QTest::keyClick(get(&window, "vocumVersion"), Qt::Key_Return);
    settle();
    auto *editor = get<QDialog>(&window, "vocumSettings");
    check(qApp->activeModalWidget() == editor && get(editor, "navUpdates")->isChecked() &&
              editor == dialog->window() && dialog->isVisible(), "version opens Settings on Updates");
    auto fit = [&] {
        auto *area = qobject_cast<QScrollArea *>(editor->findChild<QStackedWidget *>()->currentWidget());
        check(area && !area->horizontalScrollBar()->maximum(), "embedded updater fits horizontally");
        if (editor->height() >= 650) check(!area->verticalScrollBar()->maximum(), "updater fits vertically");
    };
    fit();
    grab(editor, "updates-home" + suffix);
    auto *confirmation = updateResult(editor, VOCUM_VERSION, "updated");
    confirmation->show();
    settle();
    auto *notes = get<QTextBrowser>(confirmation, "updateNotes");
    check(confirmation->parentWidget() == editor && qApp->activeModalWidget() == confirmation &&
              !notes->toPlainText().contains("unavailable for this build"), "read the packaged notes in Settings");
    const int available = qMin(editor->height(), editor->screen()->availableGeometry().height() - 60);
    if (notes->verticalScrollBar()->maximum() && confirmation->height() < available)
        std::fprintf(stderr, "Notes height %d, limit %d, viewport %d, scroll %d\n",
                     confirmation->height(), available, notes->viewport()->height(), notes->verticalScrollBar()->maximum());
    check(!notes->verticalScrollBar()->maximum() || confirmation->height() >= available,
          "notes scroll only if the parent has no more room");
    grab(confirmation, "installed" + suffix);
    press(confirmation, "closeConfirmation");
    check(qApp->activeModalWidget() == editor && dialog->isVisible(), "return from release notes");
    press(dialog, "chooseVersion");
    check(QTest::qWaitFor([&] { return versions->isVisible(); }), "manual list received");
    check(legacy->isVisible() && !legacy->isChecked() && !prepare->isEnabled(), "v3 must be opt-in");
    check(!versions->itemIcon(versions->currentIndex()).isNull() &&
          versions->currentText().contains("Latest stable"), "stable caption");
    fit();
    grab(editor, "versions-stable" + suffix);
    versions->showPopup();
    settle();
    grab(versions->view()->window(), "versions-menu" + suffix);
    versions->hidePopup();
    QTest::keyClick(versions, Qt::Key_Down);
    check(versions->currentText().contains("1.2.3"), "older stable");
    QTest::keyClick(versions, Qt::Key_Down);
    check(versions->currentText().contains("1.3.0beta6") && !legacy->isVisible() && prepare->isEnabled(),
          "skip heading, exact edition");
    versions->setCurrentIndex(versions->count() - 1);
    check(versions->currentText().contains("1.3.0beta1") && !prepare->isEnabled(), "v3 preview consent");
    press(dialog, "useLegacyV3");
    check(prepare->isEnabled(), "explicit edition change");
    const auto selectedItem = versions->currentData();
    const auto icon = versions->itemIcon(versions->currentIndex()).cacheKey();
    press(editor, "navThemes");
    press(editor, "theme-skyline");
    press(editor, "navUpdates");
    check(versions->currentData() == selectedItem && versions->itemIcon(versions->currentIndex()).cacheKey() != icon &&
              legacy->isChecked(), "theme change redraws the picker without changing the selection");
    press(editor, "navThemes");
    press(editor, "theme" + suffix);
    press(editor, "navUpdates");
    press(dialog, "refreshVersions");
    check(QTest::qWaitFor([&] { return versions->isVisible(); }), "fresh list");
    check(versions->currentText().contains("1.3.0beta1") && !legacy->isChecked() && !prepare->isEnabled(),
          "refresh restores selection without restoring consent");
    press(dialog, "useLegacyV3");
    fit();
    grab(editor, "versions-preview" + suffix);
    press(dialog, "prepareVersion");
    check(QTest::qWaitFor([&] { return install->isVisible(); }), "second approval");
    check(!install->isDefault() && !get(dialog, "resumeFilter")->isVisible() && title->text().contains("Downgrade"),
          "explicit restart, capture stays off");
    fit();
    grab(editor, "versions-ready" + suffix);
    press(dialog, "chooseVersion");
    check(QTest::qWaitFor([&] { return get(dialog, "refreshVersions")->isVisible(); }), "error and retry");
    check(!versions->isVisible() && !prepare->isVisible(), "failed refresh cannot use stale choices");
    press(dialog, "backToUpdates");
    check(install->isVisible() && install->isEnabled(), "Back retains the prepared version");
    press(editor, "navAppearance");
    press(editor, "reduceMotion");
    press(editor, "navUpdates");
    QTimer::singleShot(0, editor, [editor] {
        auto *warning = qobject_cast<QMessageBox *>(qApp->activeModalWidget());
        check(warning && warning->parentWidget() == editor, "restart warns before losing a draft");
        warning->reject();
    });
    press(dialog, "installUpdate");
    check(qApp->activeModalWidget() == editor && install->isVisible() && get(editor, "reduceMotion")->isChecked(),
          "cancelling a restart preserves the offer and settings draft");
    press(editor, "cancelSettings");
    check(!dialog->isVisible() && QSettings().value("updates/includePrereleases").toBool(), "Later keeps channel");
    press(&window, "vocumVersion");
    press(dialog, "includePrereleases");
    check(!install->isVisible(), "an unsaved opt-out blocks preview installation");
    press(dialog->window(), "cancelSettings");
    press(&window, "vocumVersion");
    check(install->isVisible() && !get(dialog->window(), "reduceMotion")->isChecked(), "Cancel restores offer and draft");
    press(dialog, "includePrereleases");
    press(dialog->window(), "saveSettings");
    press(&window, "vocumVersion");
    check(!install->isVisible() && !QSettings().value("updates/includePrereleases").toBool(),
          "saving an opt-out discards the manually selected preview");
    // Finish a manual preview check *after* Cancel and a fresh open. A
    // stale response must not promote a preview into the stable channel.
    editor = qobject_cast<QDialog *>(dialog->window());
    press(dialog, "includePrereleases");
    press(dialog, "automaticUpdates");
    check(!QSettings().value("updates/automatic").toBool() && !QSettings().value("updates/includePrereleases").toBool(),
          "draft options remain private to Settings");
    auto *manual = get(dialog, "checkUpdates");
    auto *version = get(&window, "vocumVersion");
    manual->click();
    get(editor, "cancelSettings")->click();
    version->click();
    editor = qobject_cast<QDialog *>(qApp->activeModalWidget());
    check(editor && editor == dialog->window(), "reopen during download");
    check(QTest::qWaitFor([&] { return manual->isVisible(); }), "discard stale preview after Cancel");
    check(!install->isVisible() && !version->toolTip().contains("ready") &&
          !get(dialog, "includePrereleases")->isChecked() && !get(dialog, "automaticUpdates")->isChecked(),
          "cancelled opt-in cannot expose an install action");

    manual->click();
    get(editor, "navAppearance")->click();
    check(QTest::qWaitFor([&] { return version->text().contains("50%"); }), "background progress in the footer");
    press(editor, "reduceMotion");
    press(editor, "navUpdates");
    check(get<QLabel>(dialog, "status")->text().contains("50%") && !manual->isVisible(), "progress in Settings");
    fit();
    grab(editor, "download" + suffix);
    press(editor, "navThemes");
    QFile marker(QDir::homePath() + "/finish-download" + suffix);
    check(marker.open(QFile::WriteOnly), "allow fixture to finish downloading");
    marker.close();
    check(QTest::qWaitFor([&] { return version->toolTip().contains("ready"); }), "ready while on another page");
    check(qApp->activeModalWidget() == editor && get(editor, "navThemes")->isChecked() &&
              get(editor, "reduceMotion")->isChecked(), "delivery preserves current page and draft");
    press(editor, "navUpdates");
    check(install->isVisible() && !install->isDefault(), "review pending download");
    press(editor, "deferUpdate");
    check(!install->isVisible() && dialog->isVisible() && version->toolTip().contains("ready"),
          "Later stays inside Settings");
    press(editor, "deferUpdate");
    check(install->isVisible(), "Review download restores the restart choice");
    press(editor, "cancelSettings");
    check(!qApp->activeModalWidget(), "download never reopens a dismissed editor");
}

void testTray(VocumWindow &window) {
    check(!window.close() && !window.isVisible(), "X hides active filter");
    auto *tray = window.findChild<QSystemTrayIcon *>();
    check(window.hasTray() && tray && tray->isVisible(), "tray is visible");
    for (auto *a : tray->contextMenu()->actions())
        if (a->text() == "Open " + appTitle()) a->trigger();
    check(window.isVisible() && get(&window, "monitorOutput")->isEnabled(), "reopen after X");
    auto *editor = settings(window);
    const bool reduced = get(editor, "reduceMotion")->isChecked();
    press(editor, "reduceMotion");
    for (auto *action : tray->contextMenu()->actions())
        if (action->text() == "Updates…") action->trigger();
    settle();
    check(qApp->activeModalWidget() == editor && get(editor, "navUpdates")->isChecked() &&
              get<QWidget>(editor, "updateView")->isVisible(), "tray reuses Settings");
    press(editor, "navAppearance");
    check(get(editor, "reduceMotion")->isChecked() != reduced, "tray navigation preserves edits");
    press(editor, "cancelSettings");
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
    if (argc == 2 && QByteArray(argv[1]) == "--profile-name") {
        std::puts(qPrintable(vocum::profileName()));
        return 0;
    }
    QApplication app(argc, argv);
    check(QFileInfo(enginePath()).canonicalFilePath() == qEnvironmentVariable("TEST_VOCUM_ENGINE"),
          "test engine not installed");
    app.setApplicationName(vocum::profileName());
    app.setOrganizationName("Vocum");
    app.setApplicationVersion(VOCUM_VERSION);
    app.setStyle("Fusion");
    const auto windowIcons = vocum::waylandIcons();
    app.setQuitOnLastWindowClosed(false);
    const auto scenario = app.arguments().value(1);
    trayPresent = scenario != "--return" && scenario != "--no-tray" && scenario != "--dock-geometry";
    VocumWindow window(QIcon(":/vocum/vocum.svg"), scenario == "--missing-login" || scenario == "--login-settings",
                       scenario == "--tray-host" ? +[] { return QSystemTrayIcon::isSystemTrayAvailable(); }
                                                 : &simulatedTrayAvailable);
    window.show();
    auto *model = get<QComboBox>(&window, "noiseFilter");
    auto *echo = get<QCheckBox>(&window, "echoCancellation");
    auto *monitor = get<QCheckBox>(&window, "monitorOutput");
    auto *start = get<QPushButton>(&window, "primary");
    auto *slider = get<QSlider>(&window, "suppression");
    QTimer::singleShot(0, &app, [&] {
        if (scenario == "--privacy") {
            check(QTest::qWaitFor([&] { return start->isEnabled(); }), "devices for migration");
            check(model->count() == 2 && model->findData("classic") < 0 && model->currentData() == "cadence" &&
                  QSettings().value("model") == "cadence" && slider->value() == 69, "retired selection migrated");
            auto *mute = get(&window, "muteMic");
            check(!mute->isEnabled(), "mute unavailable on standby");
            start->click();
            check(QTest::qWaitFor([&] { return mute->isEnabled(); }), "mute enabled for filtering");
            auto muted = [&](bool yes) {
                check(QTest::qWaitFor([&] { return mute->isEnabled() && mute->property("muted").toBool() == yes; }),
                      "mute acknowledged");
                check(monitor->isEnabled() != yes, "Listen disabled while muted");
            };
            mute->click();
            muted(true);
            grab(&window, "muted");
            for (auto *a : window.findChild<QSystemTrayIcon *>()->contextMenu()->actions())
                if (a->text() == "Unmute microphone") a->trigger();
            muted(false);
            QTest::keyClick(&window, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
            muted(true);
            auto *d = settings(window);
            press(d, "navMic check");
            check(!get(d, "recordCheck")->isEnabled(), "mic check disabled in a call");
            check(get<QLabel>(d, "streamTiming")->text().contains("0.78"), "processing time visible");
            QTest::keyClick(d, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
            muted(false);
            grab(d, "live-timing");
            press(d, "cancelSettings");
            start->click();
            check(QTest::qWaitFor([&] { return model->isEnabled() && !mute->isEnabled() &&
                                              start->text().contains("Start"); }), "call stopped");
            d = settings(window);
            press(d, "navVoice");
            get<QComboBox>(d, "voiceSensitivity")->setCurrentIndex(1);
            auto *nearby = get(d, "voiceNearby");
            check(nearby->isVisible() && !nearby->isChecked(), "nearby preference off by default");
            press(d, "voiceNearby");
            press(d, "cancelSettings");
            d = settings(window);
            press(d, "navMic check");
            grab(d, "mic-check");
            press(d, "recordCheck");
            check(QTest::qWaitFor([&] { return get(d, "playOriginal")->isEnabled(); }), "check ready");
            check(get<QLabel>(d, "checkResults")->text().contains("17.3 dB quieter"), "matched levels visible");
            grab(d, "mic-check-results");
            press(d, "playOriginal");
            check(QTest::qWaitFor([&] { return !get(d, "playOriginal")->isEnabled(); }), "playing original");
            press(d, "playFiltered");
            check(QTest::qWaitFor([&] { return !get(d, "playFiltered")->isEnabled(); }), "playing filtered");
            press(d, "stopReplay");
            check(QTest::qWaitFor([&] { return !get(d, "stopReplay")->isEnabled(); }), "replay stopped");
            press(d, "navVoice");
            check(QTest::qWaitFor([&] { return start->text().contains("Start"); }), "leave clears recording");
            press(d, "navMic check");
            check(!get(d, "playOriginal")->isEnabled(), "no replay after dismissal");
            press(d, "cancelSettings");
            app.quit();
            return;
        }
        if (scenario == "--login-settings") {
            auto *retry = get<QTimer>(&window, "loginRetry");
            check(QTest::qWaitFor([&] { return retry->isActive(); }), "login waiting for a saved input");
            auto *d = settings(window);
            check(!retry->isActive(), "opening settings cancels unattended microphone startup");
            check(!get(d, "settingsListen")->isEnabled() && !start->isEnabled(), "no substitute microphone");
            press(d, "cancelSettings");
            check(!retry->isActive() && QSettings().value("input") == "other", "login choice retained");
            app.quit();
            return;
        }
        if (scenario == "--draft-reconnect") {
            check(QTest::qWaitFor([&] { return start->isEnabled(); }), "initial microphones");
            auto *d = settings(window);
            press(d, "navMicrophone");
            auto *input = get<QComboBox>(d, "settingsInput");
            input->setCurrentIndex(input->findData("other"));
            auto refresh = [&](const QByteArray &behavior) {
                QFile config(QDir::homePath() + "/behavior");
                check(config.open(QFile::WriteOnly) && config.write(behavior) == behavior.size(), "input change");
                config.close();
                press(d, "refreshInputs");
                check(QTest::qWaitFor([&] { return get(d, "refreshInputs")->isEnabled(); }), "rescan");
            };
            refresh("only-sample");
            check(input->count() == 1 && input->currentIndex() == -1 && !get(d, "settingsListen")->isEnabled() &&
                  !get(d, "loginMode2")->isEnabled(), "no silent switch to a different input");
            refresh("");
            check(input->currentData() == "other" && get(d, "settingsListen")->isEnabled(),
                  "reconnected draft selection restored");
            refresh("only-sample");
            press(d, "saveSettings");
            check(QSettings().value("input") == "sample", "unavailable draft cannot replace the saved mic");
            app.quit();
            return;
        }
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
        if (scenario == "--theme-save" || scenario == "--theme-restart") {
            testThemeSave(window, app.arguments().value(2), scenario == "--theme-restart");
            app.quit();
            return;
        }
        if (scenario == "--theme-control" || scenario == "--theme-live") {
            testLiveThemes(window, scenario == "--theme-live");
            app.quit();
            return;
        }
        if (scenario == "--instruments") {
            testInstruments(window);
            app.quit();
            return;
        }
        if (scenario == "--shared-choices") {
            testSharedChoices(window);
            app.quit();
            return;
        }
        if (scenario == "--picker-defaults") {
            auto *view = get<QWidget>(&window, "updateView");
            check(QTest::qWaitFor([&] { return get(view, "chooseVersion")->isVisibleTo(view); }),
                  "updater attached to fresh profile");
            QTest::keyClick(get(&window, "vocumVersion"), Qt::Key_Return);
            settle();
            auto *editor = get<QDialog>(&window, "vocumSettings");
            check(get(view, "automaticUpdates")->isChecked() == !beta &&
                  !get(view, "includePrereleases")->isChecked() &&
                  get<QComboBox>(view, "updateInterval")->currentData().toInt() == 6, "channel defaults");
            grab(editor, "updates-defaults");
            press(editor, "cancelSettings");
            app.quit();
            return;
        }
        if (scenario == "--picker") {
            testVersionPicker(window);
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
        if (scenario == "--cadence" || scenario == "--cadence-cpu") {
            const bool cpu = scenario == "--cadence-cpu";
            check(model->count() == 2 && model->findText("Cadence") == model->findData("cadence"),
                  "two filters and stable Cadence identity");
            if (!cpu) {
                auto *d = settings(window);
                press(d, "navVoice");
                auto *choice = get<QComboBox>(d, "settingsModel");
                choice->setCurrentIndex(choice->findData("cadence"));
                check(model->currentData() == "cadence" && get<QLabel>(d, "modelHint")->text().contains("CPU"),
                      "Cadence draft and processor hint");
                grab(d, "settings-cadence");
                press(d, "navMicrophone");
                check(!get<QCheckBox>(d, "lowLatency")->isChecked(), "standard buffering by default");
                press(d, "lowLatency");
                check(QTest::qWaitFor([&] { return get<QComboBox>(d, "processingGpu")->count() == 3; }),
                      "GPU scan completed on microphone page");
                grab(d, "settings-latency");
                press(d, "cancelSettings");
                check(model->currentData() == "temporal" && !QSettings().contains("lowLatency"), "cancel draft");
                d = settings(window);
                press(d, "navMicrophone");
                press(d, "lowLatency");
                press(d, "navVoice");
                get<QComboBox>(d, "settingsModel")->setCurrentIndex(model->findData("cadence"));
                press(d, "saveSettings");
            }
            check(QSettings().value("lowLatency").toBool() && QSettings().value("model") == "cadence" &&
                  model->currentData() == "cadence", "saved Cadence and low latency");
            start->click();
            check(QTest::qWaitFor([&] { return monitor->isEnabled(); }), "Cadence starts");
            grab(&window, cpu ? "cadence-cpu" : "cadence");
            check(model->isEnabled() != cpu, "CUDA-only alternatives locked without GPU");
            auto *d = settings(window);
            press(d, "navMicrophone");
            check(!get<QCheckBox>(d, "lowLatency")->isEnabled(), "lock buffer request during capture");
            press(d, "navVoice");
            auto *choice = get<QComboBox>(d, "settingsModel");
            check(choice->isEnabled() != cpu && choice->currentData() == "cadence", "Cadence session in Settings");
            if (cpu) {
                press(d, "restoreDefaults");
                check(choice->currentData() == "cadence", "defaults preserve CPU-only session");
            } else {
                choice->setCurrentIndex(choice->findData("temporal"));
                check(model->currentData() == "temporal", "live change from Cadence");
            }
            press(d, "cancelSettings");
            check(model->currentData() == "cadence", "cancel restores Cadence");
            start->click();
            check(QTest::qWaitFor([&] { return model->isEnabled(); }), "models available after stopping");
            app.quit();
            return;
        }
        if (scenario == "--return") {
            check(model->currentData() == "temporal" && echo->isChecked() && !monitor->isChecked(), "saved audio");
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
            check(model->currentData() == "cadence" && !echo->isChecked(), "audio defaults");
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
                    if (a->text() == "Quit " + appTitle()) a->trigger();
            }
            return;
        }
        check(model->currentData() == "cadence" && !echo->isChecked(), "initial model and echo");
        check(window.close() && !window.isVisible(), "default X exits even with tray");
        window.show();
        grab(&window, "preview-beta");
        testLinks(&window);
        testDial(slider);
        testThemes(window);
        testSettings(window);
        start->click();
        check(QTest::qWaitFor([&] { return monitor->isEnabled(); }), "Cadence started");
        check(model->isEnabled() && echo->isEnabled(), "live model and echo");
        grab(&window, "cadence");
        testDock(window);
        testTray(window);
        start->click();
        check(QTest::qWaitFor([&] { return model->isEnabled(); }), "Cadence stopped");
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
        check(QTest::qWaitFor([&] { return model->isEnabled(); }), "Temporal stopped");
        check(!monitor->isChecked() && echo->isChecked(), "listening reset");
        press(&window, "toggleDock");
        app.quit();
    });
    QTimer::singleShot(35000, &app, [] { check(false, "panel timeout"); });
    return app.exec();
}
