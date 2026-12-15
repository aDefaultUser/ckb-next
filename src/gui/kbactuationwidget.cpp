#include "kbactuationwidget.h"
#include "icuetheme.h"
#include "kbmode.h"
#include "kbprofile.h"
#include "keywidget.h"
#include "keywidgetlayout.h"
#include "modeselectdialog.h"
#include "compat/qoverloadlegacy.h"
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

typedef KbPerf::KeyActuation KeyActuation;

static const int COMMIT_DELAY_MS = 100;

// Keyboard map colors. Selection is drawn in Corsair yellow, so none of these are yellow.
static const QColor fixedKeyColor(0, 0, 0);
static const QColor unconfiguredColor(72, 80, 98);
static const QColor shallowColor(0x10, 0xb9, 0x81);
static const QColor midColor(0x3b, 0x82, 0xf6);
static const QColor deepColor(0x63, 0x66, 0xf1);
static const QColor rapidTriggerColor(0x06, 0xb6, 0xd4);
static const QColor continuousColor(0xf9, 0x73, 0x16);

static const QColor trackColor(0x11, 0x14, 0x1a);
static const QColor trackRimColor(0x2f, 0x35, 0x44);

static inline double tenthsToMm(int tenths){
    return tenths / 10.;
}

static inline int mmToTenths(double mm){
    return qRound(mm * 10.);
}

static inline QString mmText(int tenths){
    return KbActuationWidget::tr("%1 mm").arg(QString::number(tenthsToMm(tenths), 'f', 1));
}

static QColor mix(const QColor& a, const QColor& b, qreal t){
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}

static QColor withAlpha(QColor color, int alpha){
    color.setAlpha(alpha);
    return color;
}

QColor KbActuationWidget::keyColor(const KeyActuation& value){
    if(value.rtMode == KbPerf::RT_CONTINUOUS)
        return continuousColor;
    if(value.rtMode == KbPerf::RT_STANDARD)
        return rapidTriggerColor;
    if(value.point <= KbPerf::ACTUATION_DEFAULT)
        return mix(shallowColor, midColor, (value.point - KbPerf::ACTUATION_MIN) / qreal(KbPerf::ACTUATION_DEFAULT - KbPerf::ACTUATION_MIN));
    return mix(midColor, deepColor, (value.point - KbPerf::ACTUATION_DEFAULT) / qreal(KbPerf::ACTUATION_MAX - KbPerf::ACTUATION_DEFAULT));
}

static QString rapidTriggerText(const KeyActuation& value){
    switch(value.rtMode){
    case KbPerf::RT_STANDARD:
        return KbActuationWidget::tr("Standard");
    case KbPerf::RT_CONTINUOUS:
        return KbActuationWidget::tr("Continuous");
    default:
        return KbActuationWidget::tr("Off");
    }
}

// ---- SwitchTravelWidget ---------------------------------------------------

SwitchTravelWidget::SwitchTravelWidget(QWidget* parent) :
    QWidget(parent), _active(false), _mixed(false)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void SwitchTravelWidget::setActuation(const KeyActuation& value, bool mixed){
    if(_active && _value == value && _mixed == mixed)
        return;
    _value = value;
    _active = true;
    _mixed = mixed;
    update();
}

void SwitchTravelWidget::clear(){
    if(!_active)
        return;
    _active = false;
    update();
}

QSize SwitchTravelWidget::sizeHint() const {
    return QSize(300, 300);
}

QSize SwitchTravelWidget::minimumSizeHint() const {
    return QSize(240, 250);
}

void SwitchTravelWidget::paintEvent(QPaintEvent*){
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF area = QRectF(contentsRect()).adjusted(4., 4., -4., -4.);

    QFont smallFont = font();
    smallFont.setPixelSize(10);
    QFont labelFont = font();
    labelFont.setPixelSize(12);
    QFont boldFont = labelFont;
    boldFont.setBold(true);
    const QFontMetricsF smallMetrics(smallFont);
    // Text follows the palette so that it stays readable with a light system theme
    const QColor textColor = palette().color(QPalette::WindowText);
    const QColor scaleColor = mix(palette().color(QPalette::Window), textColor, 0.6);

    // Mode summary and a reminder that this is not a sensor readout
    QString caption;
    if(_active){
        switch(_value.rtMode){
        case KbPerf::RT_STANDARD:
            caption = tr("Rapid Trigger resets above the actuation point.");
            break;
        case KbPerf::RT_CONTINUOUS:
            caption = tr("Continuous Rapid Trigger stays armed until fully released.");
            break;
        default:
            caption = tr("Rapid Trigger is off.");
            break;
        }
        if(_mixed)
            caption = tr("Mixed selection, showing the first key.") + QLatin1Char(' ') + caption;
        caption += QLatin1Char('\n') + tr("Configured thresholds, not a live reading.");
    }

    // Vertical budget: a header line, the track, a footer label and the caption. At least three
    // caption lines are reserved so the track doesn't jump as the caption changes.
    const qreal lineHeight = smallMetrics.height() + 4.;
    const qreal captionHeight = qMax(smallMetrics.lineSpacing() * 3.,
                                     smallMetrics.boundingRect(QRectF(0., 0., area.width(), 1e4), Qt::TextWordWrap, caption).height());
    const qreal trackTop = area.top() + lineHeight + 6.;
    const qreal trackBottom = area.bottom() - lineHeight - captionHeight - 6.;
    const qreal scaleWidth = smallMetrics.horizontalAdvance(QStringLiteral("0.0 mm")) + 8.;
    const qreal trackLeft = area.left() + scaleWidth + 12.;
    const qreal trackWidth = 28.;
    const QRectF track(trackLeft, trackTop, trackWidth, trackBottom - trackTop);
    const qreal textLeft = track.right() + 18.;
    auto yAt = [&](int tenths){
        return trackTop + track.height() * tenths / qreal(KbPerf::ACTUATION_MAX);
    };

    // Header and footer of the track
    painter.setFont(smallFont);
    painter.setPen(scaleColor);
    const QRectF headerRect(track.center().x() - 60., area.top(), 120., lineHeight);
    painter.drawText(headerRect, Qt::AlignCenter, tr("Rest"));
    const QRectF footerRect(track.center().x() - 60., trackBottom + 4., 120., lineHeight);
    painter.drawText(footerRect, Qt::AlignCenter, tr("Bottom out"));

    // Millimeter scale, with a tick every 0.5 mm and a label every 1 mm
    for(int tenths = 0; tenths <= KbPerf::ACTUATION_MAX; tenths += 5){
        const qreal y = yAt(tenths);
        const bool major = tenths % 10 == 0;
        painter.setPen(QPen(withAlpha(scaleColor, major ? 200 : 110), 1.));
        painter.drawLine(QPointF(trackLeft - (major ? 9. : 5.), y), QPointF(trackLeft - 2., y));
        if(major){
            const QRectF labelRect(area.left(), y - lineHeight / 2., scaleWidth, lineHeight);
            painter.drawText(labelRect, Qt::AlignRight | Qt::AlignVCenter, mmText(tenths));
        }
    }

    // Switch housing
    QPainterPath trackPath;
    trackPath.addRoundedRect(track, 6., 6.);
    painter.setPen(QPen(trackRimColor, 1.));
    painter.setBrush(trackColor);
    painter.drawPath(trackPath);

    const QRectF captionRect(area.left(), footerRect.bottom() + 2., area.width(), captionHeight);
    if(!_active){
        painter.setFont(labelFont);
        painter.setPen(scaleColor);
        const QRectF hintRect(textLeft, trackTop, area.right() - textLeft, track.height());
        painter.drawText(hintRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextWordWrap, tr("Select keys to preview their travel"));
        return;
    }

    const QColor color = KbActuationWidget::keyColor(_value);
    const qreal pointY = yAt(_value.point);

    // Travel before actuation
    painter.save();
    painter.setClipPath(trackPath);
    QLinearGradient preTravel(0., trackTop, 0., pointY);
    preTravel.setColorAt(0., withAlpha(color, 30));
    preTravel.setColorAt(1., withAlpha(color, 150));
    painter.fillRect(QRectF(track.left(), trackTop, track.width(), pointY - trackTop), preTravel);

    // Rapid Trigger window: release above the actuation point, press below it
    const bool rapidTrigger = _value.rtMode != KbPerf::RT_OFF;
    qreal releaseY = pointY, pressY = pointY;
    if(rapidTrigger){
        releaseY = qMax(trackTop, yAt(_value.point - _value.rtRelease));
        pressY = qMin(trackBottom, yAt(_value.point + _value.rtPress));
        painter.fillRect(QRectF(track.left(), releaseY, track.width(), pointY - releaseY), withAlpha(rapidTriggerColor.lighter(130), 90));
        painter.fillRect(QRectF(track.left(), pointY, track.width(), pressY - pointY), withAlpha(color, 110));
    }
    painter.restore();

    // Continuous mode stays armed all the way up until the key is fully released
    if(_value.rtMode == KbPerf::RT_CONTINUOUS){
        QPen dashed(withAlpha(continuousColor, 200), 2., Qt::DashLine);
        painter.setPen(dashed);
        const qreal x = track.right() + 6.;
        painter.drawLine(QPointF(x, trackTop + 2.), QPointF(x, pressY));
    }

    // Brackets for the sensitivities
    if(rapidTrigger){
        painter.setPen(QPen(withAlpha(textColor, 150), 1.));
        const qreal x = track.left() - 3.;
        painter.drawLine(QPointF(x, releaseY), QPointF(x, pressY));
        painter.drawLine(QPointF(x, releaseY), QPointF(x + 3., releaseY));
        painter.drawLine(QPointF(x, pressY), QPointF(x + 3., pressY));
    }

    // Glowing actuation line
    const qreal lineLeft = track.left() - 6., lineRight = track.right() + 10.;
    for(const QPair<qreal, int>& glow : {qMakePair(10., 28), qMakePair(6., 60), qMakePair(3., 120)}){
        painter.setPen(QPen(withAlpha(color, glow.second), glow.first, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(lineLeft, pointY), QPointF(lineRight, pointY));
    }
    painter.setPen(QPen(color.lighter(150), 1.5, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(QPointF(lineLeft, pointY), QPointF(lineRight, pointY));

    // Labels to the right. The Rapid Trigger labels sit above and below the actuation label,
    // with leader lines to the edges of the window they describe.
    const qreal labelWidth = area.right() - textLeft;
    const qreal labelHeight = QFontMetricsF(boldFont).height();
    const qreal labelTop = qBound(trackTop + labelHeight, pointY - labelHeight / 2., trackBottom - labelHeight * 2.);
    painter.setFont(boldFont);
    painter.setPen(color.lighter(130));
    painter.drawText(QRectF(textLeft, labelTop, labelWidth, labelHeight), Qt::AlignLeft | Qt::AlignVCenter,
                     tr("Actuation %1").arg(mmText(_value.point)));
    if(rapidTrigger){
        painter.setFont(labelFont);
        const QRectF releaseRect(textLeft, labelTop - labelHeight - 2., labelWidth, labelHeight);
        const QRectF pressRect(textLeft, labelTop + labelHeight + 2., labelWidth, labelHeight);
        painter.setPen(QPen(withAlpha(textColor, 90), 1.));
        painter.drawLine(QPointF(lineRight, releaseY), QPointF(textLeft - 4., releaseRect.center().y()));
        painter.drawLine(QPointF(lineRight, pressY), QPointF(textLeft - 4., pressRect.center().y()));
        painter.setPen(textColor);
        painter.drawText(releaseRect, Qt::AlignLeft | Qt::AlignVCenter, tr("Release %1").arg(mmText(_value.rtRelease)));
        painter.drawText(pressRect, Qt::AlignLeft | Qt::AlignVCenter, tr("Press %1").arg(mmText(_value.rtPress)));
    }

    painter.setFont(smallFont);
    painter.setPen(scaleColor);
    painter.drawText(captionRect, Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, caption);
}

// ---- KbActuationWidget ----------------------------------------------------

static QLabel* sectionLabel(const QString& text, QWidget* parent){
    QLabel* label = new QLabel(text, parent);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

static QLabel* mixedLabel(QWidget* parent){
    QLabel* label = new QLabel(KbActuationWidget::tr("Mixed"), parent);
    IcueTheme::setRole(label, "mixedBadge");
    label->setToolTip(KbActuationWidget::tr("The selected keys have different values. Changing this sets them all."));
    label->hide();
    return label;
}

static QDoubleSpinBox* mmBox(int minTenths, int maxTenths, QWidget* parent){
    QDoubleSpinBox* box = new QDoubleSpinBox(parent);
    box->setSuffix(QStringLiteral(" mm"));
    box->setDecimals(1);
    box->setSingleStep(0.1);
    box->setRange(tenthsToMm(minTenths), tenthsToMm(maxTenths));
    // Commit typed values on Enter or focus loss instead of on every keystroke
    box->setKeyboardTracking(false);
    return box;
}

static QSlider* tenthsSlider(int min, int max, QWidget* parent){
    QSlider* slider = new QSlider(Qt::Horizontal, parent);
    slider->setRange(min, max);
    slider->setPageStep(5);
    return slider;
}

// Updates a control without echoing the change back, and without touching it when it already
// shows the value, so that an edit in progress isn't disturbed
static void setTenths(QSlider* slider, QDoubleSpinBox* box, int tenths){
    if(slider->value() != tenths){
        const bool blocked = slider->blockSignals(true);
        slider->setValue(tenths);
        slider->blockSignals(blocked);
    }
    if(mmToTenths(box->value()) != tenths){
        const bool blocked = box->blockSignals(true);
        box->setValue(tenthsToMm(tenths));
        box->blockSignals(blocked);
    }
}

static QWidget* legendItem(const QBrush& fill, const QSize& size, const QString& text, QWidget* parent){
    QWidget* item = new QWidget(parent);
    QHBoxLayout* layout = new QHBoxLayout(item);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    QLabel* swatch = new QLabel(item);
    swatch->setPixmap(IcueTheme::swatch(size, fill, 0));
    QLabel* label = new QLabel(text, item);
    IcueTheme::setRole(label, "legend");
    layout->addWidget(swatch);
    layout->addWidget(label);
    return item;
}

KbActuationWidget::KbActuationWidget(QWidget* parent) :
    QWidget(parent), keyboard(new KeyWidget(this)), commitTimer(new QTimer(this)),
    pendingPoint(-1), pendingPress(-1), pendingRelease(-1)
{
    commitTimer->setSingleShot(true);
    commitTimer->setInterval(COMMIT_DELAY_MS);
    connect(commitTimer, &QTimer::timeout, this, &KbActuationWidget::flushPending);

    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(8);

    // Quick selection bar
    QHBoxLayout* actionBar = new QHBoxLayout();
    actionBar->setSpacing(6);
    QPushButton* allButton = new QPushButton(tr("Select All Magnetic"), this);
    QPushButton* wasdButton = new QPushButton(tr("WASD"), this);
    QPushButton* gamingButton = new QPushButton(tr("Gaming Cluster"), this);
    gamingButton->setToolTip(tr("Q, W, E, R, A, S, D, F, Space, Left Shift and Left Ctrl"));
    QPushButton* clearButton = new QPushButton(tr("Clear Selection"), this);
    for(QPushButton* button : {allButton, wasdButton, gamingButton, clearButton}){
        button->setProperty("icueTool", true);
        button->setFocusPolicy(Qt::TabFocus);
        actionBar->addWidget(button);
    }
    actionBar->addStretch(1);
    scopeLabel = new QLabel(this);
    IcueTheme::setRole(scopeLabel, "scope");
    actionBar->addWidget(scopeLabel);
    mainLayout->addLayout(actionBar);

    connect(allButton, &QPushButton::clicked, keyboard, &KeyWidget::selectAll);
    connect(wasdButton, &QPushButton::clicked, this, [this]{
        keyboard->setSelection({"w", "a", "s", "d"});
    });
    connect(gamingButton, &QPushButton::clicked, this, [this]{
        keyboard->setSelection({"q", "w", "e", "r", "a", "s", "d", "f", "space", "lshift", "lctrl"});
    });
    connect(clearButton, &QPushButton::clicked, keyboard, &KeyWidget::clearSelection);

    // Keyboard map, with the legend and the settings cards below it
    keyboard->rgbMode(true);
    keyboard->setFocusPolicy(Qt::ClickFocus);
    connect(keyboard, &KeyWidget::selectionChanged, this, &KbActuationWidget::selectionChanged);

    QWidget* controls = new QWidget(this);
    QVBoxLayout* controlsLayout = new QVBoxLayout(controls);
    controlsLayout->setContentsMargins(0, 4, 0, 0);
    controlsLayout->setSpacing(8);

    QHBoxLayout* legend = new QHBoxLayout();
    legend->setSpacing(16);
    QLinearGradient depth(0., 0., 36., 0.);
    depth.setColorAt(0., shallowColor);
    depth.setColorAt(0.5, midColor);
    depth.setColorAt(1., deepColor);
    const QSize swatchSize(14, 14);
    legend->addStretch(1);
    legend->addWidget(legendItem(depth, QSize(36, 14), tr("Actuation 0.1 to 4.0 mm"), controls));
    legend->addWidget(legendItem(rapidTriggerColor, swatchSize, tr("Rapid Trigger"), controls));
    legend->addWidget(legendItem(continuousColor, swatchSize, tr("Continuous"), controls));
    legend->addWidget(legendItem(unconfiguredColor, swatchSize, tr("Not configured"), controls));
    legend->addWidget(legendItem(fixedKeyColor, swatchSize, tr("Fixed switch"), controls));
    legend->addStretch(1);
    controlsLayout->addLayout(legend);

    QHBoxLayout* cards = new QHBoxLayout();
    cards->setSpacing(10);
    controlsLayout->addLayout(cards);

    QGroupBox* travelCard = new QGroupBox(tr("Switch travel"), controls);
    QVBoxLayout* travelLayout = new QVBoxLayout(travelCard);
    travel = new SwitchTravelWidget(travelCard);
    travelLayout->addWidget(travel);
    cards->addWidget(travelCard, 2);

    QGroupBox* settingsCard = new QGroupBox(tr("Actuation and Rapid Trigger"), controls);
    QGridLayout* grid = new QGridLayout(settingsCard);
    grid->setHorizontalSpacing(8);
    grid->setVerticalSpacing(6);
    grid->setColumnStretch(0, 1);
    cards->addWidget(settingsCard, 3);
    int row = 0;

    // Presets
    grid->addWidget(sectionLabel(tr("Quick presets"), settingsCard), row++, 0, 1, 2);
    QHBoxLayout* presets = new QHBoxLayout();
    presets->setSpacing(6);
    struct Preset {
        QString name, detail;
        int point;
        KbPerf::RapidTriggerMode mode;
        int sensitivity;    // 0 keeps each key's sensitivity
    };
    const Preset presetList[] = {
        {tr("Competitive FPS"), tr("0.4 mm, Continuous 0.1 mm"), 4, KbPerf::RT_CONTINUOUS, 1},
        {tr("Fast Gaming"), tr("1.0 mm, Rapid Trigger 0.2 mm"), 10, KbPerf::RT_STANDARD, 2},
        {tr("Balanced"), tr("2.0 mm, Rapid Trigger off"), 20, KbPerf::RT_OFF, 0},
        {tr("Typing"), tr("3.0 mm, Rapid Trigger off"), 30, KbPerf::RT_OFF, 0},
    };
    for(const Preset& preset : presetList){
        QPushButton* button = new QPushButton(preset.name, settingsCard);
        button->setProperty("icuePreset", true);
        button->setToolTip(preset.detail);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        const int point = preset.point, sensitivity = preset.sensitivity;
        const KbPerf::RapidTriggerMode mode = preset.mode;
        connect(button, &QPushButton::clicked, this, [this, point, mode, sensitivity]{
            applyPreset(point, mode, sensitivity);
        });
        presets->addWidget(button);
        editors << button;
    }
    grid->addLayout(presets, row++, 0, 1, 2);

    // A heading with a "Mixed" badge, followed by a slider and spin box
    auto addSliderRow = [&](const QString& title, QLabel*& mixed, QSlider*& slider, QDoubleSpinBox*& box, int min, int max){
        QLabel* heading = sectionLabel(title, settingsCard);
        mixed = mixedLabel(settingsCard);
        slider = tenthsSlider(min, max, settingsCard);
        box = mmBox(min, max, settingsCard);
        grid->addWidget(heading, row, 0);
        grid->addWidget(mixed, row++, 1, Qt::AlignRight);
        grid->addWidget(slider, row, 0);
        grid->addWidget(box, row++, 1);
        editors << slider << box;
        return heading;
    };

    addSliderRow(tr("Actuation point"), pointMixed, pointSlider, pointBox, KbPerf::ACTUATION_MIN, KbPerf::ACTUATION_MAX);
    connect(pointSlider, &QSlider::valueChanged, this, &KbActuationWidget::stagePoint);
    connect(pointBox, OVERLOAD_PTR(double, QDoubleSpinBox, valueChanged), this, [this](double mm){
        stagePoint(mmToTenths(mm));
    });

    // Rapid Trigger mode as a segmented control. Buttons are checked by refreshControls(), and none
    // are when the selection is mixed.
    grid->addWidget(sectionLabel(tr("Rapid Trigger"), settingsCard), row, 0);
    rtMixed = mixedLabel(settingsCard);
    grid->addWidget(rtMixed, row++, 1, Qt::AlignRight);
    QHBoxLayout* segments = new QHBoxLayout();
    segments->setSpacing(0);
    const QString modeNames[3] = {tr("Off"), tr("Standard"), tr("Continuous")};
    const char* const positions[3] = {"first", "middle", "last"};
    for(int i = 0; i < 3; i++){
        QPushButton* button = new QPushButton(modeNames[i], settingsCard);
        button->setCheckable(true);
        button->setProperty("icueSegment", true);
        button->setProperty("icueSegmentPos", positions[i]);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        const KbPerf::RapidTriggerMode mode = (KbPerf::RapidTriggerMode)i;
        connect(button, &QPushButton::clicked, this, [this, mode]{
            setRapidTriggerMode(mode);
        });
        segments->addWidget(button);
        rtButtons[i] = button;
        editors << button;
    }
    rtButtons[KbPerf::RT_STANDARD]->setToolTip(tr("Resets when the key rises by the release distance and actuates again when it is pressed by the press distance."));
    rtButtons[KbPerf::RT_CONTINUOUS]->setToolTip(tr("Like Standard, but stays armed until the key is fully released, even above the actuation point."));
    grid->addLayout(segments, row++, 0, 1, 2);

    linkBox = new QCheckBox(tr("Link press and release"), settingsCard);
    grid->addWidget(linkBox, row++, 0, 1, 2);
    connect(linkBox, &QCheckBox::toggled, this, [this](bool checked){
        if(!perf)
            return;
        // Edits made before the toggle were staged with the previous link state
        flushPending();
        perf->rapidTriggerLinked(checked);
        if(!checked || selected.isEmpty())
            return;
        // Each key keeps its own press sensitivity, so a mixed selection stays mixed
        perf->linkKeysReleaseToPress(selected);
        refresh();
    });

    sensitivityEditors << linkBox;
    sensitivityEditors << addSliderRow(tr("Press sensitivity"), pressMixed, pressSlider, pressBox, KbPerf::RT_SENSITIVITY_MIN, KbPerf::RT_SENSITIVITY_MAX);
    sensitivityEditors << pressSlider << pressBox;
    sensitivityEditors << addSliderRow(tr("Release sensitivity"), releaseMixed, releaseSlider, releaseBox, KbPerf::RT_SENSITIVITY_MIN, KbPerf::RT_SENSITIVITY_MAX);
    sensitivityEditors << releaseSlider << releaseBox;
    connect(pressSlider, &QSlider::valueChanged, this, [this](int tenths){ stageSensitivity(true, tenths); });
    connect(releaseSlider, &QSlider::valueChanged, this, [this](int tenths){ stageSensitivity(false, tenths); });
    connect(pressBox, OVERLOAD_PTR(double, QDoubleSpinBox, valueChanged), this, [this](double mm){
        stageSensitivity(true, mmToTenths(mm));
    });
    connect(releaseBox, OVERLOAD_PTR(double, QDoubleSpinBox, valueChanged), this, [this](double mm){
        stageSensitivity(false, mmToTenths(mm));
    });

    grid->setRowStretch(row++, 1);
    QHBoxLayout* footer = new QHBoxLayout();
    footer->setSpacing(6);
    footer->addStretch(1);
    copyButton = new QPushButton(tr("Copy to mode..."), settingsCard);
    copyButton->setToolTip(tr("Copies the actuation and Rapid Trigger settings of every key in this mode to other modes"));
    connect(copyButton, &QPushButton::clicked, this, &KbActuationWidget::copyToModes);
    footer->addWidget(copyButton);
    QPushButton* resetButton = new QPushButton(tr("Reset Selected"), settingsCard);
    resetButton->setToolTip(tr("Sets the selected keys back to 2.0 mm with Rapid Trigger off"));
    connect(resetButton, &QPushButton::clicked, this, &KbActuationWidget::resetSelected);
    footer->addWidget(resetButton);
    grid->addLayout(footer, row++, 0, 1, 2);
    editors << resetButton;

    // Same aspect preserving layout as the lighting and binding tabs
    KeyWidgetLayout* keyLayout = new KeyWidgetLayout();
    keyLayout->addWidget(keyboard);
    keyLayout->addWidget(controls);
    mainLayout->addLayout(keyLayout, 1);

    refresh();
}

KbActuationWidget::~KbActuationWidget(){
    flushPending();
}

void KbActuationWidget::hideEvent(QHideEvent* event){
    flushPending();
    QWidget::hideEvent(event);
}

void KbActuationWidget::setPerf(KbPerf* newPerf, KbProfile* newProfile){
    // Pending edits belong to the previous mode
    flushPending();
    perf = newPerf;
    profile = newProfile;

    const KeyMap& map = newProfile->keyMap();
    const KeyMap& shown = keyboard->map();
    if(map.model() != shown.model() || map.layout() != shown.layout() || map.count() != shown.count()){
        magnetic = KbPerf::magneticKeys(map);
        keyboard->map(map);
        keyboard->setSelectableKeys(magnetic);
        // A new map resets the selection without telling anyone
        keyboard->clearSelection();
    }
    refresh();
}

KeyActuation KbActuationWidget::displayed(const QString& key) const {
    KeyActuation value = perf ? perf->keyActuation(key) : KeyActuation();
    if(hasPending() && selected.contains(key)){
        if(pendingPoint > 0)
            value.point = pendingPoint;
        if(pendingPress > 0)
            value.rtPress = pendingPress;
        if(pendingRelease > 0)
            value.rtRelease = pendingRelease;
    }
    return value;
}

bool KbActuationWidget::isConfigured(const QString& key) const {
    return perf && (perf->actuationBaselineConfigured() || perf->hasKeyActuation(key)
                    || (hasPending() && selected.contains(key)));
}

void KbActuationWidget::stagePoint(int tenths){
    if(!perf || selected.isEmpty())
        return;
    pendingPoint = tenths;
    commitTimer->start();
    refresh();
}

void KbActuationWidget::stageSensitivity(bool press, int tenths){
    if(!perf || selected.isEmpty())
        return;
    const bool linked = linkBox->isChecked();
    if(press || linked)
        pendingPress = tenths;
    if(!press || linked)
        pendingRelease = tenths;
    commitTimer->start();
    refresh();
}

void KbActuationWidget::flushPending(){
    commitTimer->stop();
    if(!hasPending())
        return;
    if(perf && !selected.isEmpty()){
        if(pendingPoint > 0)
            perf->setKeysActuationPoint(selected, pendingPoint);
        // Only the fields that were edited, so keys keep their other values
        if(pendingPress > 0 && pendingRelease > 0)
            perf->setKeysRapidTriggerSensitivity(selected, pendingPress, pendingRelease);
        else if(pendingPress > 0)
            perf->setKeysRapidTriggerPress(selected, pendingPress);
        else if(pendingRelease > 0)
            perf->setKeysRapidTriggerRelease(selected, pendingRelease);
    }
    pendingPoint = pendingPress = pendingRelease = -1;
}

void KbActuationWidget::selectionChanged(const QStringList& keys){
    // Pending edits belong to the previous selection
    flushPending();
    selected.clear();
    for(const QString& key : keys){
        if(magnetic.contains(key))
            selected << key;
    }
    std::sort(selected.begin(), selected.end());
    refresh();
}

void KbActuationWidget::applyPreset(int point, KbPerf::RapidTriggerMode mode, int sensitivity){
    flushPending();
    if(!perf || selected.isEmpty())
        return;
    perf->setKeysActuationPoint(selected, point);
    perf->setKeysRapidTriggerMode(selected, mode);
    if(sensitivity > 0)
        perf->setKeysRapidTriggerSensitivity(selected, sensitivity, sensitivity);
    refresh();
}

void KbActuationWidget::setRapidTriggerMode(KbPerf::RapidTriggerMode mode){
    flushPending();
    if(perf && !selected.isEmpty())
        perf->setKeysRapidTriggerMode(selected, mode);
    // Also restores the checked state, as clicking a checked button unchecks it
    refresh();
}

void KbActuationWidget::resetSelected(){
    flushPending();
    if(perf && !selected.isEmpty())
        perf->resetKeysActuation(selected);
    refresh();
}

void KbActuationWidget::copyToModes(){
    flushPending();
    if(!perf || !profile)
        return;
    ModeSelectDialog dialog(this, profile->currentMode(), profile->modes(), tr("Copy actuation settings to:"));
    if(dialog.exec() != QDialog::Accepted)
        return;
    for(KbMode* mode : dialog.selection())
        mode->perf()->copyActuationFrom(*perf);
}

void KbActuationWidget::refresh(){
    refreshKeyboard();
    refreshControls();
}

void KbActuationWidget::refreshKeyboard(){
    const KeyMap& map = keyboard->map();
    QColorMap colors;
    QHash<QString, QString> tooltips;
    for(const Key& key : map){
        const QString name = key.name;
        const QString title = key.friendlyName(false);
        if(!magnetic.contains(name)){
            colors[name] = fixedKeyColor.rgb();
            tooltips[name] = title + QLatin1Char('\n') + tr("Regular switch, actuation is fixed");
            continue;
        }
        if(!isConfigured(name)){
            colors[name] = unconfiguredColor.rgb();
            tooltips[name] = title + QLatin1Char('\n') + tr("Not configured in this mode");
            continue;
        }
        const KeyActuation value = displayed(name);
        colors[name] = keyColor(value).rgb();
        QString tip = title + QLatin1Char('\n') + tr("Actuation: %1").arg(mmText(value.point))
                + QLatin1Char('\n') + tr("Rapid Trigger: %1").arg(rapidTriggerText(value));
        if(value.rtMode != KbPerf::RT_OFF)
            tip += QLatin1Char('\n') + tr("Press %1, release %2").arg(mmText(value.rtPress), mmText(value.rtRelease));
        tooltips[name] = tip;
    }
    keyboard->colorMap(colors);
    keyboard->setCustomTooltips(tooltips);
}

void KbActuationWidget::refreshControls(){
    const int count = selected.count();
    if(count == 0)
        scopeLabel->setText(tr("Select keys to configure"));
    else if(count == 1)
        scopeLabel->setText(tr("1 key selected"));
    else
        scopeLabel->setText(tr("%1 keys selected").arg(count));

    const bool editable = perf && count > 0;
    copyButton->setEnabled(perf && profile);
    for(QWidget* editor : editors)
        editor->setEnabled(editable);
    const bool linkBlocked = linkBox->blockSignals(true);
    linkBox->setChecked(perf ? perf->rapidTriggerLinked() : true);
    linkBox->blockSignals(linkBlocked);

    if(!editable){
        // Show the defaults rather than whatever the last selection had
        const KeyActuation defaults;
        setTenths(pointSlider, pointBox, defaults.point);
        setTenths(pressSlider, pressBox, defaults.rtPress);
        setTenths(releaseSlider, releaseBox, defaults.rtRelease);
        for(QWidget* editor : sensitivityEditors)
            editor->setEnabled(false);
        for(QPushButton* button : rtButtons)
            button->setChecked(false);
        for(QLabel* mixed : {pointMixed, rtMixed, pressMixed, releaseMixed})
            mixed->hide();
        travel->clear();
        return;
    }

    // The controls show the first key; differences are flagged per field
    const KeyActuation first = displayed(selected.first());
    bool mixedPoint = false, mixedMode = false, mixedPress = false, mixedRelease = false;
    bool anyRapidTrigger = false;
    for(const QString& key : selected){
        const KeyActuation value = displayed(key);
        mixedPoint |= value.point != first.point;
        mixedMode |= value.rtMode != first.rtMode;
        mixedPress |= value.rtPress != first.rtPress;
        mixedRelease |= value.rtRelease != first.rtRelease;
        anyRapidTrigger |= value.rtMode != KbPerf::RT_OFF;
    }

    setTenths(pointSlider, pointBox, first.point);
    setTenths(pressSlider, pressBox, first.rtPress);
    setTenths(releaseSlider, releaseBox, first.rtRelease);
    for(int i = 0; i < 3; i++)
        rtButtons[i]->setChecked(!mixedMode && first.rtMode == i);
    pointMixed->setVisible(mixedPoint);
    rtMixed->setVisible(mixedMode);
    pressMixed->setVisible(mixedPress && anyRapidTrigger);
    releaseMixed->setVisible(mixedRelease && anyRapidTrigger);
    for(QWidget* editor : sensitivityEditors)
        editor->setEnabled(anyRapidTrigger);

    travel->setActuation(first, mixedPoint || mixedMode || ((mixedPress || mixedRelease) && anyRapidTrigger));
}
