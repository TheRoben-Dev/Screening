#pragma once

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;

class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget *parent = nullptr);

private:
    void load();
    QLabel *m_folder;
    QComboBox *m_after;
    QCheckBox *m_animation;
    QCheckBox *m_shadow;
    QComboBox *m_sound;
    QCheckBox *m_login;
    QComboBox *m_clipboardMode;
    QCheckBox *m_updates = nullptr;
    QComboBox *m_theme;
    /// Each group with its plain title, so Nightgrid can index them ("01  CAPTURE").
    QList<QPair<class QGroupBox *, QString>> m_groups;
    bool m_styledNightgrid = false;

    void applyTheme();
};
