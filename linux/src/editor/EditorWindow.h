#pragma once

#include "app/Types.h"

#include <QWidget>

class EditorModel;
class EditorCanvas;
class EditorToolbar;

/// A borderless, backgroundless editor: the screenshot and its glass controls float on their own.
class EditorWindow : public QWidget {
    Q_OBJECT
public:
    /// Opens an editor for a capture saved at `path`. The shot comes without its shadow, so the
    /// shadow stays removable; showsShadow says whether it starts on.
    static EditorWindow *open(const Screenshot &shot, const QString &path, bool showsShadow, bool showsAllTools = false);
    static int openCount();

    EditorModel *model() const { return m_model; }

signals:
    void pinRequested(const QImage &image, qreal scale);

protected:
    void closeEvent(QCloseEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    EditorWindow(const Screenshot &shot, const QString &path, bool showsShadow);
    void placeToolbar();
    void updateBlur();
    void copy();
    void copyAndClose();
    void done();
    void pin();
    void deleteScreenshot();
    void closeQuietly();

    EditorModel *m_model;
    EditorCanvas *m_canvas;
    EditorToolbar *m_toolbar;
    QString m_path;
    bool m_closing = false;
};
