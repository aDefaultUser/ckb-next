#ifndef KBACTUATIONWIDGET_H
#define KBACTUATIONWIDGET_H

#include <QPointer>
#include <QWidget>
#include "kbperf.h"

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSlider;
class QTimer;
class KbProfile;
class KeyWidget;

// Cross-section of a magnetic switch's travel showing the configured thresholds of one key.
// This is a picture of the settings, not a live sensor reading.
class SwitchTravelWidget : public QWidget
{
    Q_OBJECT
public:
    explicit SwitchTravelWidget(QWidget* parent = nullptr);

    // mixed notes that the selected keys don't all share value
    void setActuation(const KbPerf::KeyActuation& value, bool mixed);
    // Shows a placeholder instead of a key
    void clear();

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    KbPerf::KeyActuation _value;
    bool _active, _mixed;
};

// Per-key actuation point and Rapid Trigger settings for keyboards with magnetic switches
class KbActuationWidget : public QWidget
{
    Q_OBJECT
public:
    explicit KbActuationWidget(QWidget* parent = nullptr);
    ~KbActuationWidget() override;

    void setPerf(KbPerf* newPerf, KbProfile* newProfile);
    // Commits slider and spin box edits that are still waiting for the commit delay
    void flushPending();

    // Keyboard map color for a configured key
    static QColor keyColor(const KbPerf::KeyActuation& value);

protected:
    void hideEvent(QHideEvent* event) override;

private:
    QPointer<KbPerf> perf;
    QPointer<KbProfile> profile;
    QSet<QString> magnetic;
    // Selected magnetic keys, sorted
    QStringList selected;

    KeyWidget* keyboard;
    QLabel* scopeLabel;
    SwitchTravelWidget* travel;
    QList<QWidget*> editors;
    QSlider* pointSlider;
    QDoubleSpinBox* pointBox;
    QLabel* pointMixed;
    QPushButton* rtButtons[3];
    QLabel* rtMixed;
    QCheckBox* linkBox;
    QSlider* pressSlider;
    QDoubleSpinBox* pressBox;
    QLabel* pressMixed;
    QSlider* releaseSlider;
    QDoubleSpinBox* releaseBox;
    QLabel* releaseMixed;
    QList<QWidget*> sensitivityEditors;
    QPushButton* copyButton;

    // Slider and spin box edits are previewed right away and committed to perf once they settle,
    // so that dragging doesn't flood the daemon. -1 means nothing pending.
    QTimer* commitTimer;
    int pendingPoint, pendingPress, pendingRelease;
    inline bool hasPending() const { return pendingPoint > 0 || pendingPress > 0 || pendingRelease > 0; }
    void stagePoint(int tenths);
    void stageSensitivity(bool press, int tenths);

    // Settings of a key including any pending edit
    KbPerf::KeyActuation displayed(const QString& key) const;
    bool isConfigured(const QString& key) const;

    void selectionChanged(const QStringList& keys);
    void applyPreset(int point, KbPerf::RapidTriggerMode mode, int sensitivity);
    void setRapidTriggerMode(KbPerf::RapidTriggerMode mode);
    void resetSelected();
    void copyToModes();

    void refresh();
    void refreshKeyboard();
    void refreshControls();
};

#endif // KBACTUATIONWIDGET_H
