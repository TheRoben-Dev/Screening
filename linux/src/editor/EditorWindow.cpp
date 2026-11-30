#include "EditorWindow.h"

#include "EditorCanvas.h"
#include "EditorModel.h"
#include "EditorToolbar.h"
#include "app/Floating.h"
#include "app/ImageOutput.h"
#include "app/Platform.h"
#include "app/Shadow.h"

#include <QCloseEvent>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMessageBox>
#include <QScreen>
#include <QTimer>

namespace {
QList<EditorWindow *> g_open;
constexpr int kToolbarGap = 14;
constexpr int kToolbarBottom = 14;
constexpr int kMinimumWidth = 360;
constexpr int kMinimumHeight = 260;
/// Room for the whole toolbar once its extra tools come out. The window is see-through, so spare width costs nothing.
constexpr int kOpeningWidth = 860;
}

EditorWindow *EditorWindow::open(const Screenshot &shot, const QString &path, bool showsShadow, bool showsAllTools)
{
    auto *window = new EditorWindow(shot, path, showsShadow);
    window->m_model->setShowsAllTools(showsAllTools);
    g_open << window;
    window->show();
    return window;
}

int EditorWindow::openCount() { return g_open.size(); }

EditorWindow::EditorWindow(const Screenshot &shot, const QString &path, bool showsShadow)
    : QWidget(nullptr, Qt::Window | Qt::FramelessWindowHint)
    , m_path(path)
{
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QFileInfo(path).completeBaseName());
    setWindowIcon(QIcon::fromTheme(QStringLiteral(SCREENING_APP_ID)));
    setMinimumSize(kMinimumWidth, kMinimumHeight);

    m_model = new EditorModel(shot.image, shot.scale, showsShadow, this);
    m_canvas = new EditorCanvas(m_model, this);
    m_toolbar = new EditorToolbar(m_model, this);
    m_toolbar->setBlurred(Platform::supportsBlurBehind());

    connect(m_canvas, &EditorCanvas::escapePressed, this, &EditorWindow::copyAndClose);
    connect(m_canvas, &EditorCanvas::copyRequested, this, &EditorWindow::copy);
    connect(m_canvas, &EditorCanvas::pinRequested, this, &EditorWindow::pin);
    connect(m_canvas, &EditorCanvas::saveRequested, this, &EditorWindow::done);
    connect(m_canvas, &EditorCanvas::closeRequested, this, &QWidget::close);
    connect(m_canvas, &EditorCanvas::geometryChanged, this, &EditorWindow::placeToolbar);
    connect(m_toolbar, &EditorToolbar::copyRequested, this, &EditorWindow::copy);
    connect(m_toolbar, &EditorToolbar::pinRequested, this, &EditorWindow::pin);
    connect(m_toolbar, &EditorToolbar::deleteRequested, this, &EditorWindow::deleteScreenshot);
    connect(m_toolbar, &EditorToolbar::doneRequested, this, &EditorWindow::done);
    connect(m_toolbar, &EditorToolbar::glassChanged, this, &EditorWindow::placeToolbar);

    // Only as big as the image needs, so the toolbar sits right by it.
    QScreen *screen = shot.screen ? shot.screen.data() : QGuiApplication::primaryScreen();
    const QRect available = screen->availableGeometry();
    const QMarginsF shadow = showsShadow ? Shadow::margins() : QMarginsF();
    const QSizeF image = QSizeF(shot.image.size()) / std::max<qreal>(shot.scale, 0.1);
    const int toolbarZone = 46 + kToolbarGap + kToolbarBottom;
    const int width = std::min(std::max(int(image.width() + shadow.left() + shadow.right() + 48), kOpeningWidth),
                               int(available.width() * 0.92));
    const int height = std::min(std::max(int(image.height() + shadow.top() + shadow.bottom() + 48 + toolbarZone), kMinimumHeight),
                                int(available.height() * 0.92));
    resize(width, height);
    // Wayland places new windows itself (KWin centres them); on X11 centre on the capture's screen.
    move(available.center() - QPoint(width / 2, height / 2));
    m_canvas->setBottomInset(toolbarZone);
    m_canvas->setGeometry(rect());
    m_canvas->setFocus();
}

void EditorWindow::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_toolbar->relayout(width() - 32);
    // Take the keyboard right away, so Esc and the tool keys work without a click first.
    Platform::activate(this);
    m_canvas->setFocus(Qt::ActiveWindowFocusReason);
    QTimer::singleShot(0, this, [this] {
        Platform::activate(this);
        m_canvas->setFocus(Qt::ActiveWindowFocusReason);
    });
}

void EditorWindow::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
        update();
}

void EditorWindow::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_canvas->setGeometry(rect());
    m_toolbar->relayout(width() - 32); // Emits glassChanged, which places it.
}

void EditorWindow::placeToolbar()
{
    // Just under the image rather than at the bottom of the window, which can be far away.
    const QRectF content = m_canvas->contentRect();
    const int y = std::min(int(content.bottom()) + kToolbarGap, height() - m_toolbar->height() - kToolbarBottom + 6);
    const int x = std::clamp(int(content.center().x() - m_toolbar->width() / 2.0), 16, std::max(16, width() - m_toolbar->width() - 16));
    if (m_toolbar->pos() != QPoint(x, y))
        m_toolbar->move(x, y);
    m_toolbar->raise();
    // Nothing behind the glass is opaque, so a moved or resized toolbar needs the whole window redrawn,
    // or its old capsules linger.
    m_canvas->update();
    updateBlur();
}

void EditorWindow::updateBlur()
{
    if (!windowHandle())
        return;
    Platform::setBlurBehind(this, m_toolbar->glassRegion().translated(m_toolbar->pos()));
}

void EditorWindow::copy()
{
    m_canvas->finishTextEditing();
    const QImage image = m_model->render();
    if (!image.isNull())
        Clipboard::copy(image);
}

void EditorWindow::copyAndClose()
{
    // Esc: leave with the image as it looks right now on the clipboard. The saved file stays as it was.
    m_canvas->finishTextEditing();
    const QImage image = m_model->render();
    if (!image.isNull())
        Clipboard::copy(image);
    closeQuietly();
}

void EditorWindow::done()
{
    m_canvas->finishTextEditing();
    if (!m_model->hasEdits()) {
        closeQuietly();
        return;
    }
    const QImage image = m_model->render();
    if (image.isNull()) {
        closeQuietly();
        return;
    }
    Clipboard::copy(image);
    QString error;
    if (!m_path.isEmpty() && !ImageFile::write(image, m_path, &error)) {
        QMessageBox::warning(this, tr("Couldn’t save the screenshot"), error);
        return;
    }
    closeQuietly();
}

void EditorWindow::pin()
{
    m_canvas->finishTextEditing();
    // Without the shadow: the pinned window draws its own.
    const QImage image = m_model->render(false);
    if (!image.isNull())
        PinnedImage::pin(image, m_model->imageScale());
}

void EditorWindow::deleteScreenshot()
{
    if (!m_path.isEmpty() && QFile::exists(m_path))
        QFile::moveToTrash(m_path);
    closeQuietly();
}

void EditorWindow::closeQuietly()
{
    m_closing = true;
    close();
}

void EditorWindow::closeEvent(QCloseEvent *event)
{
    m_canvas->finishTextEditing();
    if (!m_closing && m_model->hasEdits()) {
        QMessageBox box(QMessageBox::Question, tr("Keep your edits?"),
                        tr("The saved screenshot stays as captured unless you keep them."),
                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
        switch (box.exec()) {
        case QMessageBox::Save:
            event->ignore();
            QTimer::singleShot(0, this, &EditorWindow::done);
            return;
        case QMessageBox::Discard:
            break;
        default:
            event->ignore();
            return;
        }
    }
    g_open.removeAll(this);
    event->accept();
}
