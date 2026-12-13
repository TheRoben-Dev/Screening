#include "SettingsDialog.h"

#include "Platform.h"
#include "Settings.h"
#include "Sound.h"
#include "Updater.h"
#include "capture/ScreenCapture.h"
#include "capture/TextRecognizer.h"

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Screening Settings"));
    setWindowIcon(QIcon::fromTheme(QStringLiteral(SCREENING_APP_ID)));
    setAttribute(Qt::WA_DeleteOnClose);
    Settings &settings = Settings::instance();
    auto *root = new QVBoxLayout(this);

    // Capture
    auto *capture = new QGroupBox(tr("Capture"));
    auto *form = new QFormLayout(capture);
    auto *folderRow = new QHBoxLayout;
    m_folder = new QLabel;
    m_folder->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *choose = new QPushButton(tr("Choose…"));
    folderRow->addWidget(m_folder, 1);
    folderRow->addWidget(choose);
    form->addRow(tr("Save to:"), folderRow);
    connect(choose, &QPushButton::clicked, this, [this, &settings] {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Save Screenshots To"), settings.saveFolder());
        if (!folder.isEmpty()) {
            settings.setSaveFolder(folder);
            load();
        }
    });

    m_after = new QComboBox;
    m_after->addItem(tr("Open Editor"), QStringLiteral("editor"));
    m_after->addItem(tr("Show Thumbnail"), QStringLiteral("thumbnail"));
    m_after->addItem(tr("Do Nothing"), QStringLiteral("nothing"));
    form->addRow(tr("After capture:"), m_after);
    connect(m_after, &QComboBox::activated, this, [this, &settings] {
        AfterCapture after;
        if (afterCaptureFromString(m_after->currentData().toString(), &after))
            settings.setAfterCapture(after);
    });

    m_animation = new QCheckBox(tr("Play capture animation"));
    m_shadow = new QCheckBox(tr("Add shadow to screenshots"));
    form->addRow(QString(), m_animation);
    form->addRow(QString(), m_shadow);
    connect(m_animation, &QCheckBox::toggled, &settings, &Settings::setPlaysAnimation);
    connect(m_shadow, &QCheckBox::toggled, &settings, &Settings::setAddsShadow);

    m_sound = new QComboBox;
    for (const auto &[id, title] : Sound::choices())
        m_sound->addItem(title, id);
    form->addRow(tr("Capture sound:"), m_sound);
    connect(m_sound, &QComboBox::activated, this, [this, &settings] {
        const QString id = m_sound->currentData().toString();
        settings.setCaptureSound(id);
        Sound::play(id);
    });

    m_login = new QCheckBox(tr("Start at login, in the system tray"));
    form->addRow(QString(), m_login);
    connect(m_login, &QCheckBox::toggled, this, [](bool on) { Platform::setLaunchesAtLogin(on); });
    const QString loginNote = Platform::launchAtLoginNote();
    if (!loginNote.isEmpty()) {
        auto *note = new QLabel(loginNote);
        note->setTextFormat(Qt::PlainText);
        note->setWordWrap(true);
        note->setTextInteractionFlags(Qt::TextSelectableByMouse);
        note->setEnabled(false);
        form->addRow(QString(), note);
    }

    auto *footer = new QLabel(tr("Every capture is saved there and copied to the clipboard."));
    footer->setEnabled(false);
    form->addRow(QString(), footer);
    root->addWidget(capture);

    // Appearance
    auto *appearance = new QGroupBox(tr("Appearance"));
    auto *appearanceForm = new QFormLayout(appearance);
    m_theme = new QComboBox;
    m_theme->addItem(tr("Liquid Glass"), QStringLiteral("liquid-glass"));
    m_theme->addItem(tr("Dossier"), QStringLiteral("dossier"));
    appearanceForm->addRow(tr("Theme:"), m_theme);
    auto *themeNote = new QLabel(tr("Dossier is a dark look: square hairline frames, mono labels, one red signal."));
    themeNote->setWordWrap(true);
    themeNote->setEnabled(false);
    appearanceForm->addRow(QString(), themeNote);
    connect(m_theme, &QComboBox::activated, this, [this, &settings] {
        settings.setTheme(m_theme->currentData().toString() == QLatin1String("dossier") ? Theme::Dossier
                                                                                         : Theme::LiquidGlass);
    });
    root->addWidget(appearance);

    // Clipboard only
    auto *clipboard = new QGroupBox(tr("Copy to Clipboard Only"));
    auto *clipboardForm = new QFormLayout(clipboard);
    m_clipboardMode = new QComboBox;
    m_clipboardMode->addItem(tr("Selection"), QStringLiteral("region"));
    m_clipboardMode->addItem(tr("Window"), QStringLiteral("window"));
    m_clipboardMode->addItem(tr("Entire Screen"), QStringLiteral("fullscreen"));
    clipboardForm->addRow(tr("Captures:"), m_clipboardMode);
    connect(m_clipboardMode, &QComboBox::activated, this, [this, &settings] {
        CaptureMode mode;
        if (captureModeFromString(m_clipboardMode->currentData().toString(), &mode))
            settings.setClipboardMode(mode);
    });
    root->addWidget(clipboard);

    // Shortcuts
    auto *shortcuts = new QGroupBox(tr("Keyboard Shortcuts"));
    auto *shortcutLayout = new QVBoxLayout(shortcuts);
    auto *hint = new QLabel(Platform::shortcutSettingsHint());
    hint->setWordWrap(true);
    shortcutLayout->addWidget(hint);
    auto *table = new QLabel(tr(
        "<table cellspacing='4'>"
        "<tr><td><b>Print</b></td><td>Capture Selection</td><td><code>screening --region</code></td></tr>"
        "<tr><td><b>Shift+Print</b></td><td>Capture Entire Screen</td><td><code>screening --fullscreen</code></td></tr>"
        "<tr><td><b>Meta+Print</b></td><td>Capture Window</td><td><code>screening --window</code></td></tr>"
        "<tr><td><b>Ctrl+Print</b></td><td>Copy to Clipboard Only</td><td><code>screening --clipboard-only</code></td></tr>"
        "<tr><td><b>Meta+Shift+T</b></td><td>Capture Text</td><td><code>screening --text</code></td></tr>"
        "</table>"));
    table->setTextFormat(Qt::RichText);
    shortcutLayout->addWidget(table);
    auto *openShortcuts = new QPushButton(tr("Change Shortcuts…"));
    connect(openShortcuts, &QPushButton::clicked, this, [] { Platform::openShortcutSettings(); });
    shortcutLayout->addWidget(openShortcuts, 0, Qt::AlignLeft);
    root->addWidget(shortcuts);

    // Updates
    auto *updates = new QGroupBox(tr("Updates"));
    auto *updateLayout = new QVBoxLayout(updates);
    if (Updater::isPackaged()) {
        auto *managed = new QLabel(tr("Version %1. Updates come with your system updates.").arg(Updater::currentVersion()));
        managed->setWordWrap(true);
        updateLayout->addWidget(managed);
    } else {
        m_updates = new QCheckBox(tr("Check for updates automatically"));
        connect(m_updates, &QCheckBox::toggled, &settings, &Settings::setChecksForUpdates);
        updateLayout->addWidget(m_updates);
        auto *row = new QHBoxLayout;
        row->addWidget(new QLabel(tr("Version %1").arg(Updater::currentVersion())), 1);
        auto *check = new QPushButton(tr("Check Now"));
        connect(check, &QPushButton::clicked, this, [] { Updater::instance().check(true); });
        row->addWidget(check);
        updateLayout->addLayout(row);
        auto *note = new QLabel(tr("Looks for new releases on GitHub once a day. Nothing about you or your screenshots is sent."));
        note->setWordWrap(true);
        note->setEnabled(false);
        updateLayout->addWidget(note);
    }
    root->addWidget(updates);

    QString about = tr("Capture through %1.").arg(ScreenCapture::backendName(ScreenCapture::backend()));
    if (!TextRecognizer::isAvailable())
        about += QLatin1Char(' ') + tr("Install tesseract to use Capture Text.");
    auto *backend = new QLabel(about);
    backend->setEnabled(false);
    backend->setWordWrap(true);
    root->addWidget(backend);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
    root->addWidget(buttons);

    m_groups = {{capture, capture->title()}, {appearance, appearance->title()}, {clipboard, clipboard->title()},
                {shortcuts, shortcuts->title()}, {updates, updates->title()}};

    load();
    connect(&settings, &Settings::changed, this, &SettingsDialog::load);
}

/// Dossier restyles the dialog with a style sheet: Ink 0 ground, Paper text, square 1 px Rule frames,
/// indexed mono caps group titles, and checked boxes and pressed buttons inverted rather than coloured.
/// Liquid Glass leaves the platform style alone.
void SettingsDialog::applyTheme()
{
    const bool dossier = Settings::instance().theme() == Theme::Dossier;
    if (dossier == m_styledDossier && !styleSheet().isEmpty() == dossier)
        return;
    m_styledDossier = dossier;
    for (int i = 0; i < m_groups.size(); ++i)
        m_groups[i].first->setTitle(dossier ? QStringLiteral("%1   %2").arg(i + 1, 2, 10, QLatin1Char('0')).arg(m_groups[i].second.toUpper())
                                              : m_groups[i].second);
    // Square controls get a fixed height of their own, which the form then makes room for.
    for (QWidget *control : findChildren<QComboBox *>())
        control->setMinimumHeight(dossier ? 28 : 0);
    for (QWidget *control : findChildren<QPushButton *>())
        control->setMinimumHeight(dossier ? 28 : 0);
    for (QWidget *control : findChildren<QCheckBox *>())
        control->setMinimumHeight(dossier ? 30 : 0);
    // The square controls are taller than the platform's, so give the form rows room to breathe.
    for (const auto &group : std::as_const(m_groups))
        if (auto *form = qobject_cast<QFormLayout *>(group.first->layout()))
            form->setVerticalSpacing(dossier ? 10 : -1);
    if (!dossier) {
        setStyleSheet(QString());
        adjustSize();
        return;
    }
    setStyleSheet(QStringLiteral(R"(
        QDialog { background: #050506; }
        QWidget { color: #ECEAE5; font-size: 13px; }
        QLabel:disabled, QCheckBox:disabled { color: #5E5C58; }
        QGroupBox {
            border: none; border-top: 1px solid #3A3A40; border-radius: 0;
            margin-top: 22px; padding-top: 12px;
        }
        QGroupBox::title {
            subcontrol-origin: margin; subcontrol-position: top left; left: 0; padding: 0 12px 0 0;
            background: #050506; color: #5E5C58;
            font-family: "JetBrains Mono"; font-size: 10px; letter-spacing: 2px;
        }
        QPushButton, QComboBox {
            background: transparent; border: 1px solid #3A3A40; border-radius: 0;
            padding: 0 10px;
            font-family: "JetBrains Mono"; font-size: 11px; font-weight: 500; letter-spacing: 1px;
        }
        QPushButton:hover, QComboBox:hover { background: #131316; }
        QPushButton:pressed { background: #ECEAE5; color: #050506; }
        QComboBox::drop-down { border: none; width: 18px; }
        QComboBox QAbstractItemView {
            background: #050506; border: 1px solid #3A3A40; selection-background-color: #ECEAE5;
            selection-color: #050506; outline: 0;
        }
        QCheckBox { spacing: 10px; }
        QCheckBox::indicator { width: 12px; height: 12px; border: 1px solid #5E5C58; border-radius: 0; background: transparent; }
        QCheckBox::indicator:checked { background: #ECEAE5; border-color: #ECEAE5; }
        QDialogButtonBox { dialogbuttonbox-buttons-have-icons: 0; }
        QDialogButtonBox QPushButton { min-width: 72px; }
        code { font-family: "JetBrains Mono"; }
    )"));
    // Square buttons carry text only; the platform icon would sit oddly in a hairline box.
    if (auto *box = findChild<QDialogButtonBox *>())
        for (QAbstractButton *button : box->buttons())
            button->setIcon(QIcon());
    // The restyled controls are taller, so let the window grow to fit them.
    adjustSize();
}

void SettingsDialog::load()
{
    const Settings &settings = Settings::instance();
    m_folder->setText(settings.saveFolder());
    m_after->setCurrentIndex(m_after->findData(toString(settings.afterCapture())));
    const QSignalBlocker a(m_animation), b(m_shadow), c(m_login);
    m_animation->setChecked(settings.playsAnimation());
    m_shadow->setChecked(settings.addsShadow());
    m_sound->setCurrentIndex(std::max(0, m_sound->findData(settings.captureSound())));
    m_login->setChecked(Platform::launchesAtLogin());
    m_clipboardMode->setCurrentIndex(m_clipboardMode->findData(toString(settings.clipboardMode())));
    m_theme->setCurrentIndex(settings.theme() == Theme::Dossier ? 1 : 0);
    applyTheme();
    if (m_updates) {
        const QSignalBlocker d(m_updates);
        m_updates->setChecked(settings.checksForUpdates());
    }
}
