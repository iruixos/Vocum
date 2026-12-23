// This translation unit is only built for offscreen tests. Run via panel.py so
// enginePath() resolves to the adjacent temporary protocol fixture.
#define main vocum_gui_main
#include "../ui/main.cpp"
#undef main

namespace {
void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL %s\n", what);
        std::exit(1);
    }
}
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    check(QFileInfo(enginePath()).canonicalFilePath() == qEnvironmentVariable("TEST_VOCUM_ENGINE"),
          "test engine not installed");
    app.setApplicationName("VocumBeta");
    app.setOrganizationName("Vocum");
    app.setApplicationVersion(VOCUM_VERSION);
    app.setStyle("Fusion");
    VocumWindow window(QIcon(":/vocum/vocum.svg"));
    window.resize(550, 840);
    window.show();
    auto model = window.findChild<QComboBox*>("noiseFilter");
    auto echo = window.findChild<QCheckBox*>("echoCancellation");
    auto monitor = window.findChild<QCheckBox*>("monitorOutput");
    auto start = window.findChild<QPushButton*>("primary");
    auto login = window.findChild<QComboBox*>("loginMode");
    auto slider = window.findChild<QSlider*>();
    check(model && echo && monitor && start && login && slider, "panel controls");
    auto grab = [&window](const QString& name) {
        check(window.grab().save(QDir::homePath()+"/"+name+".png"),"snapshot");
    };
    QTimer clock;
    int stage = 0;
    bool returning = app.arguments().contains("--return");
    QObject::connect(&clock, &QTimer::timeout, &window, [&] {
        if (stage == 0 && start->isEnabled()) {
            check(login->currentIndex() == 0 && slider->value() == 85, "stable preferences leaked");
            if (returning) {
                check(model->currentData() == "classic" && echo->isChecked(), "saved options");
                app.quit();
                return;
            }
            check(model->currentData() == "temporal" && !echo->isChecked(), "initial model and echo");
            grab("preview-beta");
            start->click();
            ++stage;
        } else if (stage == 1 && monitor->isEnabled()) {
            check(!model->isEnabled() && !echo->isEnabled(), "running state");
            grab("temporal");
            start->click();
            ++stage;
        } else if (stage == 2 && model->isEnabled()) {
            model->setCurrentIndex(1);
            echo->click();
            start->click();
            ++stage;
        } else if (stage == 3 && monitor->isEnabled()) {
            const auto labels = window.findChildren<QLabel*>();
            if (std::none_of(labels.begin(), labels.end(), [](QLabel* label) {
                return label->text() == "Playback connected";
            })) return;
            grab("echo");
            monitor->click();
            ++stage;
        } else if (stage == 4 && monitor->isChecked() && monitor->isEnabled()) {
            const auto labels = window.findChildren<QLabel*>();
            check(std::any_of(labels.begin(), labels.end(), [](QLabel* label){
                return label->text() == "Paused while listening";
            }), "missing echo pause notice");
            grab("monitor");
            start->click();
            ++stage;
        } else if (stage == 5 && model->isEnabled()) {
            check(!monitor->isChecked() && echo->isChecked(), "listening reset");
            app.quit();
        }
    });
    QTimer::singleShot(12000, &app, [] { check(false,"panel timeout"); });
    clock.start(60);
    return app.exec();
}
