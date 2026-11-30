#include "SettingsDialog.h"

#include "Platform.h"
#include "Settings.h"
#include "Sound.h"
#include "Updater.h"
#include "capture/ScreenCapture.h"
#include "capture/TextRecognizer.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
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

    auto *footer = new QLabel(tr("Every capture is saved there and copied to the clipboard."));
    footer->setEnabled(false);
    form->addRow(QString(), footer);
    root->addWidget(capture);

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

    load();
    connect(&settings, &Settings::changed, this, &SettingsDialog::load);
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
    if (m_updates) {
        const QSignalBlocker d(m_updates);
        m_updates->setChecked(settings.checksForUpdates());
    }
}
