#include "app/CommandLine.h"
#include "app/ImageOutput.h"
#include "app/Settings.h"
#include "app/Shadow.h"
#include "app/Updater.h"
#include "capture/Hyprland.h"
#include "editor/Annotation.h"
#include "editor/EditorModel.h"

#include <QApplication>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

class CoreTests : public QObject {
    Q_OBJECT

private:
    static QImage testImage(int w = 400, int h = 300)
    {
        QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        QPainter p(&image);
        p.fillRect(40, 40, 100, 60, Qt::black); // Something to blur
        return image;
    }

private slots:
    void versionComparison()
    {
        QVERIFY(Updater::isNewer(QStringLiteral("1.10"), QStringLiteral("1.9")));
        QVERIFY(Updater::isNewer(QStringLiteral("v1.1.3"), QStringLiteral("1.1.2")));
        QVERIFY(!Updater::isNewer(QStringLiteral("1.0"), QStringLiteral("1")));
        QVERIFY(!Updater::isNewer(QStringLiteral("1.1.2"), QStringLiteral("1.1.2")));
        QVERIFY(!Updater::isNewer(QStringLiteral("1.1.1"), QStringLiteral("1.1.2")));
    }

    void uniqueNames()
    {
        QTemporaryDir dir;
        const QDateTime when(QDate(2026, 11, 30), QTime(19, 42, 7));
        const QString first = ImageFile::uniquePath(dir.path(), when);
        QCOMPARE(QFileInfo(first).fileName(), QStringLiteral("Screenshot 2026-11-30 at 19.42.07.png"));
        QVERIFY(ImageFile::write(testImage(), first));
        QCOMPARE(QFileInfo(ImageFile::uniquePath(dir.path(), when)).fileName(), QStringLiteral("Screenshot 2026-11-30 at 19.42.07 2.png"));
        QImage back(first);
        QCOMPARE(back.size(), QSize(400, 300));
    }

    void shadowAddsMarginsAndKeepsPixels()
    {
        const QImage image = testImage(200, 100);
        const QImage shadowed = Shadow::apply(image, 2.0);
        QCOMPARE(shadowed.width(), 200 + 2 * 128);
        QCOMPARE(shadowed.height(), 100 + 88 + 176);
        // The image itself is untouched, and the corner far from the shadow is transparent.
        QCOMPARE(shadowed.pixelColor(128 + 50, 88 + 50), image.pixelColor(50, 50));
        QCOMPARE(qAlpha(shadowed.pixel(0, 0)), 0);
        // Below the image there is shadow.
        QVERIFY(qAlpha(shadowed.pixel(128 + 100, 88 + 100 + 30)) > 20);
    }

    void blurHidesDetail()
    {
        const QImage image = testImage();
        const QImage blurred = EditorRenderer::makeBlurred(image);
        QCOMPARE(blurred.size(), image.size());
        // Black-on-white edges no longer survive at full contrast.
        QVERIFY(qGray(blurred.pixel(40, 70)) > 30);
        QVERIFY(qGray(blurred.pixel(139, 70)) > 30);
    }

    void annotationsRenderAndHitTest()
    {
        auto arrow = Annotation::arrow({10, 10}, {200, 150}, AnnotationColor::Red, 8);
        QVERIFY(arrow.hitTest({105, 80}, 4));
        QVERIFY(!arrow.hitTest({300, 10}, 4));
        auto box = Annotation::shape(Annotation::Kind::Box, QRectF(QPointF(200, 50), QPointF(100, 20)), AnnotationColor::Blue, 4);
        QCOMPARE(box.rect, QRectF(100, 20, 100, 30));
        box.move({5, 5});
        QCOMPARE(box.rect.topLeft(), QPointF(105, 25));
        QVERIFY(!EditorRenderer::arrowPath({0, 0}, {0.5, 0}, 8).elementCount());
    }

    void modelCropUndoAndSteps()
    {
        EditorModel model(testImage(), 2.0, false);
        QVERIFY(!model.hasEdits());
        model.addStep({20, 20});
        model.addStep({60, 20});
        QCOMPARE(model.nextStepNumber(), 3);
        model.setSelectedId(model.annotations().first().id);
        model.deleteSelection();
        QCOMPARE(model.nextStepNumber(), 3); // Counts from the highest left.
        model.undo();
        QCOMPARE(model.annotations().size(), 2);
        model.redo();
        QCOMPARE(model.annotations().size(), 1);

        model.choose(EditorTool::Crop);
        model.setDraftCrop(QRectF(10, 10, 100, 50));
        QCOMPARE(model.render(false).size(), QSize(100, 50)); // A pending crop counts.
        model.applyCrop();
        QCOMPARE(model.crop().value(), QRectF(10, 10, 100, 50));
        QVERIFY(model.tool() == EditorTool::Arrow);
        model.undo();
        QVERIFY(!model.crop().has_value());
    }

    void modelToolsAndColors()
    {
        EditorModel model(testImage(), 1.0, true);
        QVERIFY(!model.showsAllTools());
        model.choose(EditorTool::Blur); // Its key reveals the extra tools.
        QVERIFY(model.showsAllTools());
        model.setShowsAllTools(false); // Hiding them puts the tool down.
        QVERIFY(model.tool() == EditorTool::Arrow);
        model.setColor(AnnotationColor::Green);
        model.choose(EditorTool::Highlight);
        QVERIFY(model.color() == AnnotationColor::Yellow); // The highlighter keeps its own color.
        model.choose(EditorTool::Pen);
        QVERIFY(model.color() == AnnotationColor::Green);
        model.toggleShadow();
        QVERIFY(model.hasEdits());
        QCOMPARE(model.render(true).size(), testImage().size());
        model.toggleShadow();
        QVERIFY(model.render(true).width() > testImage().width());
    }

    void exportMatchesAnnotations()
    {
        EditorModel model(testImage(), 1.0, false);
        model.add(Annotation::shape(Annotation::Kind::Highlight, QRectF(200, 200, 50, 50), AnnotationColor::Blue, 4));
        model.add(Annotation::shape(Annotation::Kind::Blur, QRectF(30, 30, 120, 80), AnnotationColor::Red, 4));
        const QImage out = model.render(false);
        QVERIFY(out.pixelColor(225, 225) != QColor(Qt::white));
        QVERIFY(qGray(out.pixel(45, 45)) > 20); // The black block's corner is blurred away.
    }

    void settingsFallBackToSystemFile()
    {
        QTemporaryDir dir;
        const QString system = dir.filePath(QStringLiteral("system.conf"));
        {
            QSettings s(system, QSettings::IniFormat);
            s.setValue(QStringLiteral("General/afterCapture"), QStringLiteral("thumbnail"));
            s.setValue(QStringLiteral("General/captureSound"), QStringLiteral("liquid"));
            s.setValue(QStringLiteral("General/saveFolder"), QStringLiteral("~/Shots"));
        }
        Settings settings(dir.filePath(QStringLiteral("user.conf")), system);
        QVERIFY(settings.afterCapture() == AfterCapture::Thumbnail);
        QCOMPARE(settings.saveFolder(), QDir::homePath() + QStringLiteral("/Shots"));
        settings.setCaptureSound(QStringLiteral("none"));
        QCOMPARE(settings.captureSound(), QStringLiteral("none")); // The user's choice wins.
        QVERIFY(settings.addsShadow());                             // Built-in default.
        for (int i = 0; i < 7; ++i)
            settings.addRecent(QStringLiteral("/tmp/%1.png").arg(i));
        QCOMPARE(settings.recents().size(), 5);
        QCOMPARE(settings.recents().first(), QStringLiteral("/tmp/6.png"));
    }

    void themeSetting()
    {
        QTemporaryDir dir;
        const QString system = dir.filePath(QStringLiteral("system.conf"));
        Settings plain(dir.filePath(QStringLiteral("plain.conf")));
        QVERIFY(plain.theme() == Theme::LiquidGlass); // Built-in default.
        {
            QSettings s(system, QSettings::IniFormat);
            s.setValue(QStringLiteral("Appearance/theme"), QStringLiteral("Dossier"));
        }
        Settings settings(dir.filePath(QStringLiteral("user.conf")), system);
        QVERIFY(settings.theme() == Theme::Dossier); // A distribution default, any case.
        settings.setTheme(Theme::LiquidGlass);
        QVERIFY(settings.theme() == Theme::LiquidGlass); // The user's choice wins.
        {
            QSettings s(dir.filePath(QStringLiteral("legacy.conf")), QSettings::IniFormat);
            s.setValue(QStringLiteral("Appearance/theme"), QStringLiteral("nightgrid"));
        }
        QVERIFY(Settings(dir.filePath(QStringLiteral("legacy.conf"))).theme() == Theme::Dossier); // 1.1.3's name.
    }

    void commandLine()
    {
        CommandRequest r;
        QString error;
        QVERIFY(CommandLine::parse({"screening", "--region", "--delay", "3", "--after", "nothing"}, &r, &error));
        QVERIFY(r.command == CommandRequest::Command::Capture);
        QVERIFY(r.action == CaptureAction::Area);
        QCOMPARE(r.delaySeconds, 3);
        QVERIFY(r.after.value() == AfterCapture::Nothing);

        QVERIFY(CommandLine::parse({"screening", "--clipboard-only"}, &r, &error));
        QVERIFY(r.action == CaptureAction::ClipboardOnly);
        QVERIFY(CommandLine::parse({"screening", "--window", "--clipboard-only"}, &r, &error));
        QVERIFY(r.action == CaptureAction::Window);
        QVERIFY(r.clipboardOnly);

        QVERIFY(CommandLine::parse({"screening", "--trigger", "display"}, &r, &error));
        QVERIFY(r.action == CaptureAction::Display);

        QVERIFY(CommandLine::parse({"screening", "/tmp/a.png"}, &r, &error));
        QVERIFY(r.command == CommandRequest::Command::OpenEditor);
        QCOMPARE(r.file, QStringLiteral("/tmp/a.png"));

        QVERIFY(CommandLine::parse({"screening"}, &r, &error));
        QVERIFY(r.command == CommandRequest::Command::Default);
        QVERIFY(!CommandLine::parse({"screening", "--region", "--window"}, &r, &error));

        // The D-Bus options round-trip.
        QVERIFY(CommandLine::parse({"screening", "-f", "-o", "/tmp/x.png", "--no-shadow"}, &r, &error));
        CommandRequest back;
        QVERIFY(CommandRequest::fromCaptureOptions(toString(r.action), r.captureOptions(), &back, &error));
        QVERIFY(back.action == CaptureAction::Display);
        QCOMPARE(back.output, QStringLiteral("/tmp/x.png"));
        QCOMPARE(back.shadow.value(), false);
        QVERIFY(!CommandRequest::fromCaptureOptions(QStringLiteral("sideways"), {}, &back, &error));
    }

    void hyprlandWindows()
    {
        // Trimmed from hyprctl -j monitors / clients: two monitors, the second right of the first.
        const QByteArray monitors = R"([
            {"id": 0, "name": "DP-1", "x": 0, "y": 0, "width": 2560, "height": 1440, "scale": 1.0,
             "activeWorkspace": {"id": 1, "name": "1"}, "specialWorkspace": {"id": 0, "name": ""}},
            {"id": 1, "name": "HDMI-A-1", "x": 2560, "y": 0, "width": 3840, "height": 2160, "scale": 2.0,
             "activeWorkspace": {"id": 2, "name": "2"}, "specialWorkspace": {"id": -98, "name": "special:magic"}}
        ])";
        const QByteArray clients = R"([
            {"mapped": true, "hidden": false, "at": [10, 50], "size": [1260, 1380], "workspace": {"id": 1},
             "floating": false, "monitor": 0, "class": "kitty", "title": "tiled", "pinned": false, "fullscreen": 0, "focusHistoryID": 0},
            {"mapped": true, "hidden": false, "at": [400, 300], "size": [800, 600], "workspace": {"id": 1},
             "floating": true, "monitor": 0, "class": "pavucontrol", "title": "floating", "pinned": false, "fullscreen": 0, "focusHistoryID": 2},
            {"mapped": true, "hidden": false, "at": [0, 0], "size": [500, 500], "workspace": {"id": 3},
             "floating": false, "monitor": 0, "class": "x", "title": "other workspace", "pinned": false, "fullscreen": 0, "focusHistoryID": 1},
            {"mapped": true, "hidden": true, "at": [0, 0], "size": [500, 500], "workspace": {"id": 1},
             "floating": false, "monitor": 0, "class": "x", "title": "hidden", "pinned": false, "fullscreen": 0, "focusHistoryID": 3},
            {"mapped": true, "hidden": false, "at": [2600, 40], "size": [1800, 1000], "workspace": {"id": 2},
             "floating": false, "monitor": 1, "class": "firefox", "title": "right", "pinned": false, "fullscreen": 0, "focusHistoryID": 4},
            {"mapped": true, "hidden": false, "at": [2700, 100], "size": [900, 700], "workspace": {"id": -98, "name": "special:magic"},
             "floating": true, "monitor": 1, "class": "term", "title": "scratchpad", "pinned": false, "fullscreen": 0, "focusHistoryID": 5}
        ])";
        const QList<Hyprland::Window> windows = Hyprland::parseWindows(clients, monitors);
        QStringList titles;
        for (const auto &w : windows)
            titles << w.title;
        // Topmost first: the scratchpad, then floating over tiled; other workspaces and hidden windows left out.
        QCOMPARE(titles, (QStringList{QStringLiteral("scratchpad"), QStringLiteral("floating"),
                                      QStringLiteral("tiled"), QStringLiteral("right")}));
        QCOMPARE(windows.at(0).monitor, QStringLiteral("HDMI-A-1"));
        QCOMPARE(windows.at(0).rect, QRect(140, 100, 900, 700)); // Relative to its monitor
        QCOMPARE(windows.at(1).rect, QRect(400, 300, 800, 600));
        QVERIFY(Hyprland::parseWindows("not json", monitors).isEmpty());
    }
};

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    CoreTests tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "tst_core.moc"
