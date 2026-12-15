#include "icuetheme.h"
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QProxyStyle>
#include <QPalette>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleOption>
#include <QWidget>

const char* const IcueTheme::SETTINGS_KEY = "Program/Theme";

namespace {

const QColor accent(0xf5, 0xc4, 0x00);
const QColor accentText(0x11, 0x13, 0x18);

// Fusion with check boxes, radio buttons and arrows that stay crisp on dark surfaces.
// Fusion derives their outline from the window color, which nearly vanishes here.
class IcueStyle : public QProxyStyle
{
public:
    IcueStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const override {
        switch(element){
        case PE_IndicatorCheckBox:
        case PE_IndicatorItemViewItemCheck:
            drawIndicator(option, painter, false);
            return;
        case PE_IndicatorRadioButton:
            drawIndicator(option, painter, true);
            return;
        case PE_IndicatorArrowUp:
        case PE_IndicatorSpinUp:
            drawArrow(option, painter, true);
            return;
        case PE_IndicatorArrowDown:
        case PE_IndicatorSpinDown:
            drawArrow(option, painter, false);
            return;
        default:
            QProxyStyle::drawPrimitive(element, option, painter, widget);
        }
    }

private:
    static void drawArrow(const QStyleOption* option, QPainter* painter, bool up){
        const QRectF r(option->rect);
        const qreal halfWidth = qBound(3., qMin(r.width(), r.height()) * 0.3, 4.5);
        const qreal halfHeight = halfWidth * 0.6;
        const QPointF c = r.center();
        const qreal tip = up ? -halfHeight : halfHeight;
        const QPointF arrow[3] = {
            QPointF(c.x() - halfWidth, c.y() - tip),
            QPointF(c.x() + halfWidth, c.y() - tip),
            QPointF(c.x(), c.y() + tip),
        };
        QColor color(0xaa, 0xb1, 0xc0);
        if(!(option->state & State_Enabled))
            color = QColor(0x4a, 0x52, 0x66);
        else if(option->state & State_MouseOver)
            color = Qt::white;

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawPolygon(arrow, 3);
        painter->restore();
    }

    static void drawIndicator(const QStyleOption* option, QPainter* painter, bool radio){
        const bool enabled = option->state & State_Enabled;
        const bool on = option->state & State_On;
        const bool partial = option->state & State_NoChange;
        const bool hover = enabled && (option->state & State_MouseOver);
        const qreal side = qMin(option->rect.width(), option->rect.height()) - 1.;
        const QRectF box(QPointF(option->rect.x() + (option->rect.width() - side) / 2., option->rect.y() + (option->rect.height() - side) / 2.), QSizeF(side, side));
        const QColor fill = enabled ? accent : QColor(0x3a, 0x3f, 0x4b);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRectF frame = box.adjusted(0.5, 0.5, -0.5, -0.5);
        if(radio){
            painter->setPen(QPen(on ? fill : (hover ? QColor(0x6a, 0x73, 0x88) : QColor(0x4a, 0x52, 0x66)), 1.));
            painter->setBrush(QColor(0x18, 0x1b, 0x22));
            painter->drawEllipse(frame);
            if(on){
                painter->setPen(Qt::NoPen);
                painter->setBrush(fill);
                painter->drawEllipse(QRectF(box.center() - QPointF(side / 4.5, side / 4.5), QSizeF(side / 2.25, side / 2.25)));
            }
        } else if(on || partial){
            painter->setPen(Qt::NoPen);
            painter->setBrush(fill);
            painter->drawRoundedRect(frame, 3., 3.);
            painter->setPen(QPen(enabled ? accentText : QColor(0x8a, 0x90, 0x9c), qMax(1.6, side / 8.), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            if(partial){
                painter->drawLine(QPointF(box.left() + side * 0.28, box.center().y()), QPointF(box.right() - side * 0.28, box.center().y()));
            } else {
                const QPointF check[3] = {
                    QPointF(box.left() + side * 0.26, box.top() + side * 0.52),
                    QPointF(box.left() + side * 0.43, box.top() + side * 0.69),
                    QPointF(box.left() + side * 0.75, box.top() + side * 0.33),
                };
                painter->drawPolyline(check, 3);
            }
        } else {
            painter->setPen(QPen(!enabled ? QColor(0x2c, 0x32, 0x40) : hover ? QColor(0x6a, 0x73, 0x88) : QColor(0x4a, 0x52, 0x66), 1.));
            painter->setBrush(QColor(0x18, 0x1b, 0x22));
            painter->drawRoundedRect(frame, 3., 3.);
        }
        painter->restore();
    }
};

} // namespace

// Nothing is themed until apply() runs, so report the native look until then
IcueTheme::Theme IcueTheme::_current = IcueTheme::SYSTEM_NATIVE;

QString IcueTheme::toSettingValue(Theme theme){
    return theme == SYSTEM_NATIVE ? QStringLiteral("system") : QStringLiteral("icue");
}

IcueTheme::Theme IcueTheme::fromSettingValue(const QString& value){
    // Anything unknown falls back to the default theme
    return value == QLatin1String("system") ? SYSTEM_NATIVE : ICUE_DARK;
}

IcueTheme::Theme IcueTheme::loadTheme(const QSettings& settings){
    return fromSettingValue(settings.value(SETTINGS_KEY, toSettingValue(ICUE_DARK)).toString());
}

IcueTheme::Theme IcueTheme::currentTheme(){
    return _current;
}

bool IcueTheme::isIcueDark(){
    return _current == ICUE_DARK;
}

void IcueTheme::apply(QApplication& app, Theme theme){
    _current = theme;
    if(theme != ICUE_DARK)
        return;

    // The palette must be set after the style, as setStyle() may reset it
    QApplication::setStyle(new IcueStyle);
    QApplication::setPalette(darkPalette());
    app.setStyleSheet(styleSheet());
}

void IcueTheme::setRole(QWidget* widget, const char* role){
    widget->setProperty("icueRole", QString::fromLatin1(role));
    if(!isIcueDark())
        return;
    // Re-evaluate the style sheet in case the widget was already polished
    QStyle* style = widget->style();
    style->unpolish(widget);
    style->polish(widget);
}

QPixmap IcueTheme::swatch(const QSize& size, const QBrush& fill, int checkerCell){
    const qreal dpr = qApp->devicePixelRatio();
    QImage image(size * dpr, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(dpr);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    // Inset by half a pixel so that the rim stroke stays inside the image
    const QRectF rect = QRectF(QPointF(0., 0.), QSizeF(size)).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = qMin(3., size.height() / 4.);
    QPainterPath path;
    path.addRoundedRect(rect, radius, radius);

    if(checkerCell > 0){
        QImage tile(checkerCell * 2, checkerCell * 2, QImage::Format_ARGB32_Premultiplied);
        tile.fill(Qt::white);
        QPainter tilePainter(&tile);
        tilePainter.fillRect(checkerCell, 0, checkerCell, checkerCell, QColor(192, 192, 192));
        tilePainter.fillRect(0, checkerCell, checkerCell, checkerCell, QColor(192, 192, 192));
        tilePainter.end();
        painter.fillPath(path, QBrush(tile));
    }
    painter.fillPath(path, fill);

    painter.setPen(QPen(isIcueDark() ? QColor(255, 255, 255, 55) : QColor(0, 0, 0, 80), 1.));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
    painter.end();
    return QPixmap::fromImage(image);
}

QPalette IcueTheme::darkPalette(){
    const QColor window(0x12, 0x14, 0x1a);
    const QColor base(0x18, 0x1b, 0x22);
    const QColor alternateBase(0x1e, 0x22, 0x2b);
    const QColor button(0x22, 0x26, 0x31);
    const QColor toolTipBase(0x1f, 0x23, 0x2c);
    const QColor text(0xee, 0xf0, 0xf5);
    const QColor placeholder(0x78, 0x81, 0x92);
    const QColor disabledText(0x5c, 0x64, 0x73);

    QPalette p;
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, alternateBase);
    p.setColor(QPalette::ToolTipBase, toolTipBase);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, placeholder);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, button);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, accentText);
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::LinkVisited, accent.darker(125));

    // Bevel roles, used by Fusion for frames, arrows and check marks
    p.setColor(QPalette::Light, QColor(0x2f, 0x35, 0x44));
    p.setColor(QPalette::Midlight, QColor(0x26, 0x2b, 0x36));
    p.setColor(QPalette::Mid, QColor(0x1c, 0x20, 0x29));
    p.setColor(QPalette::Dark, QColor(0x0c, 0x0e, 0x12));
    p.setColor(QPalette::Shadow, QColor(0x05, 0x06, 0x08));

    p.setColor(QPalette::Disabled, QPalette::WindowText, disabledText);
    p.setColor(QPalette::Disabled, QPalette::Text, disabledText);
    p.setColor(QPalette::Disabled, QPalette::ButtonText, disabledText);
    p.setColor(QPalette::Disabled, QPalette::Highlight, QColor(0x3a, 0x3f, 0x4b));
    p.setColor(QPalette::Disabled, QPalette::HighlightedText, QColor(0x8a, 0x90, 0x9c));
    p.setColor(QPalette::Disabled, QPalette::Base, window);
    p.setColor(QPalette::Disabled, QPalette::Button, QColor(0x1c, 0x1f, 0x27));
    return p;
}

// Role specific rules are matched on the widget or tab bar that carries the role, never on
// descendants, so tab widgets nested inside another tab widget keep their own look.
QString IcueTheme::styleSheet(){
    return QStringLiteral(R"QSS(
/* ---- Navigation ---------------------------------------------------- */

QTabWidget[icueRole="topNav"]::pane {
    background-color: #12141a;
    border: none;
    border-top: 1px solid #222631;
    top: -1px;
}
QTabWidget[icueRole="topNav"]::tab-bar {
    left: 0px;
}
QTabBar[icueRole="topNav"] {
    background-color: #0f1116;
    qproperty-drawBase: 0;
}
QTabBar[icueRole="topNav"]::tab {
    background-color: #0f1116;
    color: #98a0b0;
    border: none;
    border-bottom: 2px solid transparent;
    padding: 9px 22px 8px 22px;
    font-weight: bold;
}
QTabBar[icueRole="topNav"]::tab:hover {
    background-color: #171a21;
    color: #eef0f5;
}
QTabBar[icueRole="topNav"]::tab:selected {
    background-color: #12141a;
    color: #ffffff;
    border-bottom: 2px solid #f5c400;
}
QTabBar[icueRole="topNav"]::tab:selected:!active {
    border-bottom-color: #8f7400;
}
QTabBar[icueRole="topNav"]::tab:disabled {
    color: #5c6473;
}

QTabWidget[icueRole="deviceNav"]::pane {
    background-color: #161920;
    border: 1px solid #262b36;
    border-bottom-left-radius: 8px;
    border-bottom-right-radius: 8px;
    top: -1px;
}
QTabBar[icueRole="deviceNav"] {
    qproperty-drawBase: 0;
}
QTabBar[icueRole="deviceNav"]::tab {
    background-color: transparent;
    color: #98a0b0;
    border: none;
    border-bottom: 2px solid transparent;
    padding: 7px 16px 6px 16px;
    margin-right: 2px;
}
QTabBar[icueRole="deviceNav"]::tab:hover {
    color: #eef0f5;
}
QTabBar[icueRole="deviceNav"]::tab:selected {
    color: #ffffff;
    border-bottom: 2px solid #f5c400;
}
QTabBar[icueRole="deviceNav"]::tab:selected:!active {
    border-bottom-color: #8f7400;
}
QTabBar[icueRole="deviceNav"]::tab:disabled {
    color: #5c6473;
}

QTabWidget[icueRole="subNav"]::pane {
    background-color: #1a1d25;
    border: 1px solid #282e3b;
    border-radius: 6px;
    top: -1px;
}
QTabBar[icueRole="subNav"] {
    qproperty-drawBase: 0;
}
QTabBar[icueRole="subNav"]::tab {
    background-color: transparent;
    color: #98a0b0;
    border: none;
    border-bottom: 2px solid transparent;
    padding: 4px 8px 3px 8px;
}
QTabBar[icueRole="subNav"]::tab:hover {
    color: #eef0f5;
}
QTabBar[icueRole="subNav"]::tab:selected {
    color: #ffffff;
    border-bottom: 2px solid #f5c400;
}
QTabBar[icueRole="subNav"]::tab:disabled {
    color: #5c6473;
}

/* ---- Device sidebar ------------------------------------------------ */

QComboBox[icueRole="sidebar"] {
    background-color: #1a1d25;
    border: 1px solid #282e3b;
    border-radius: 6px;
    padding: 4px 8px;
}
QComboBox[icueRole="sidebar"]:hover {
    border-color: #3d4558;
}
QTableView[icueRole="sidebar"] {
    border: 1px solid #262b36;
}
QPushButton[icueRole="sidebarAction"] {
    padding: 6px 12px;
    font-weight: bold;
}
QPushButton[icueRole="sidebarAction"]:hover {
    background-color: #f5c400;
    border-color: #f5c400;
    color: #111318;
}
QPushButton[icueRole="sidebarAction"]:pressed {
    background-color: #d9ad00;
    border-color: #d9ad00;
    color: #111318;
}
QPushButton[icueRole="sidebarAction"]:disabled {
    background-color: #1c1f27;
    border-color: #262b36;
    color: #5c6473;
}

/* ---- Status labels ------------------------------------------------- */

QLabel[icueRole="scope"] {
    color: #eef0f5;
    font-weight: bold;
}
QLabel[icueRole="legend"] {
    color: #98a0b0;
}
QLabel[icueRole="mixedBadge"] {
    background-color: #2d3343;
    color: #eef0f5;
    border-radius: 8px;
    padding: 1px 8px;
}

/* ---- Cards --------------------------------------------------------- */

QGroupBox {
    background-color: #1a1d25;
    border: 1px solid #282e3b;
    border-radius: 8px;
    margin-top: 4px;
    padding: 26px 8px 8px 8px;
}
QGroupBox[title=""] {
    padding-top: 8px;
}
QGroupBox::title {
    subcontrol-origin: padding;
    subcontrol-position: top left;
    left: 12px;
    top: 8px;
    color: #eef0f5;
    font-weight: bold;
}
QGroupBox::title:disabled {
    color: #5c6473;
}

/* ---- Buttons ------------------------------------------------------- */

QPushButton {
    background-color: #242936;
    color: #eef0f5;
    border: 1px solid #32394a;
    border-radius: 5px;
    padding: 4px 12px;
    min-height: 18px;
}
QPushButton:hover {
    background-color: #2d3343;
    border-color: #3d4558;
}
QPushButton:pressed {
    background-color: #1c202a;
}
QPushButton:checked {
    background-color: #2d3343;
    border-color: #f5c400;
}
QPushButton:focus {
    border-color: #a88a10;
}
QPushButton:focus:!active {
    border-color: #32394a;
}
QPushButton:disabled {
    background-color: #1c1f27;
    border-color: #262b36;
    color: #5c6473;
}
QPushButton:flat {
    background-color: transparent;
    border-color: transparent;
}
QPushButton:flat:hover {
    background-color: #2d3343;
}
QPushButton[icueAccent="true"] {
    background-color: #f5c400;
    border-color: #f5c400;
    color: #111318;
    font-weight: bold;
}
QPushButton[icueAccent="true"]:hover {
    background-color: #ffd21f;
    border-color: #ffd21f;
}
QPushButton[icueAccent="true"]:pressed {
    background-color: #d9ad00;
    border-color: #d9ad00;
}
QPushButton[icueAccent="true"]:focus {
    border-color: #ffffff;
}
QPushButton[icueAccent="true"]:disabled {
    background-color: #3a3f4b;
    border-color: #3a3f4b;
    color: #8a909c;
}

/* Segmented toggle, such as the Rapid Trigger mode */
QPushButton[icueSegment="true"] {
    background-color: #1c2029;
    color: #98a0b0;
    border: 1px solid #32394a;
    border-radius: 0px;
    padding: 5px 14px;
}
QPushButton[icueSegment="true"][icueSegmentPos="middle"],
QPushButton[icueSegment="true"][icueSegmentPos="last"] {
    border-left: none;
}
QPushButton[icueSegment="true"][icueSegmentPos="first"] {
    border-top-left-radius: 5px;
    border-bottom-left-radius: 5px;
}
QPushButton[icueSegment="true"][icueSegmentPos="last"] {
    border-top-right-radius: 5px;
    border-bottom-right-radius: 5px;
}
QPushButton[icueSegment="true"]:hover {
    background-color: #262b36;
    color: #eef0f5;
}
QPushButton[icueSegment="true"]:checked {
    background-color: #f5c400;
    border-color: #f5c400;
    color: #111318;
    font-weight: bold;
}
QPushButton[icueSegment="true"]:disabled {
    background-color: #181b22;
    border-color: #262b36;
    color: #5c6473;
}

/* Preset tiles and compact tool buttons */
QPushButton[icuePreset="true"] {
    background-color: #1e222b;
    border: 1px solid #2f3543;
    border-radius: 6px;
    padding: 7px 10px;
    font-weight: bold;
}
QPushButton[icuePreset="true"]:hover {
    background-color: #252a35;
    border-color: #f5c400;
}
QPushButton[icuePreset="true"]:pressed {
    background-color: #1a1d25;
}
QPushButton[icuePreset="true"]:disabled {
    background-color: #181b22;
    border-color: #262b36;
    color: #5c6473;
}
QPushButton[icueTool="true"] {
    background-color: #1c2029;
    border: 1px solid #2f3543;
    border-radius: 13px;
    padding: 3px 12px;
    color: #c8cdd8;
}
QPushButton[icueTool="true"]:hover {
    border-color: #f5c400;
    color: #ffffff;
}

QToolButton {
    background-color: transparent;
    color: #eef0f5;
    border: 1px solid transparent;
    border-radius: 5px;
    padding: 3px;
}
QToolButton:hover {
    background-color: #2d3343;
    border-color: #3d4558;
}
QToolButton:pressed, QToolButton:checked {
    background-color: #1c202a;
    border-color: #32394a;
}
QToolButton:focus {
    border-color: #a88a10;
}
QToolButton:disabled {
    color: #5c6473;
}

/* ---- Inputs ---------------------------------------------------------
   Only frames and fills are styled here. Drop-down areas and spin buttons
   must stay unstyled: Qt then falls back to the base style for their arrows,
   which IcueStyle draws (a styled button would need arrow images). */

QLineEdit, QPlainTextEdit, QTextEdit, QComboBox, QAbstractSpinBox {
    background-color: #181b22;
    color: #eef0f5;
    border: 1px solid #32394a;
    border-radius: 5px;
    selection-background-color: #f5c400;
    selection-color: #111318;
}
QLineEdit, QComboBox, QAbstractSpinBox {
    padding: 3px 6px;
}
QComboBox:!editable {
    background-color: #222631;
}
QLineEdit:hover, QPlainTextEdit:hover, QTextEdit:hover, QComboBox:hover, QAbstractSpinBox:hover {
    border-color: #45506a;
}
QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus, QComboBox:focus, QAbstractSpinBox:focus {
    border-color: #f5c400;
}
QLineEdit:focus:!active, QPlainTextEdit:focus:!active, QTextEdit:focus:!active, QComboBox:focus:!active, QAbstractSpinBox:focus:!active {
    border-color: #32394a;
}
QLineEdit:disabled, QPlainTextEdit:disabled, QTextEdit:disabled, QComboBox:disabled, QAbstractSpinBox:disabled {
    background-color: #15171d;
    border-color: #262b36;
    color: #5c6473;
}
QComboBox QAbstractItemView {
    background-color: #1a1d25;
    border: 1px solid #32394a;
    selection-background-color: #2d3343;
    selection-color: #ffffff;
}

/* ---- Sliders ------------------------------------------------------- */

QSlider::groove:horizontal {
    height: 4px;
    background-color: #2a2f3c;
    border-radius: 2px;
}
QSlider::sub-page:horizontal {
    background-color: #f5c400;
    border-radius: 2px;
}
QSlider::add-page:horizontal {
    background-color: #2a2f3c;
    border-radius: 2px;
}
QSlider::groove:vertical {
    width: 4px;
    background-color: #2a2f3c;
    border-radius: 2px;
}
QSlider::sub-page:vertical {
    background-color: #2a2f3c;
    border-radius: 2px;
}
QSlider::add-page:vertical {
    background-color: #f5c400;
    border-radius: 2px;
}
QSlider::handle:horizontal {
    background-color: #eef0f5;
    border: 2px solid #f5c400;
    width: 12px;
    height: 12px;
    margin: -6px 0px;
    border-radius: 8px;
}
QSlider::handle:vertical {
    background-color: #eef0f5;
    border: 2px solid #f5c400;
    width: 12px;
    height: 12px;
    margin: 0px -6px;
    border-radius: 8px;
}
QSlider::handle:hover, QSlider::handle:focus {
    background-color: #ffffff;
    border-color: #ffd21f;
}
QSlider::sub-page:horizontal:disabled, QSlider::add-page:vertical:disabled {
    background-color: #4a4f5c;
}
QSlider::handle:disabled {
    background-color: #8a909c;
    border-color: #4a4f5c;
}

/* ---- Scroll bars --------------------------------------------------- */

QScrollBar:vertical {
    background-color: transparent;
    width: 8px;
    margin: 0px;
}
QScrollBar:horizontal {
    background-color: transparent;
    height: 8px;
    margin: 0px;
}
QScrollBar::handle:vertical {
    background-color: #353b4a;
    min-height: 28px;
    border-radius: 4px;
}
QScrollBar::handle:horizontal {
    background-color: #353b4a;
    min-width: 28px;
    border-radius: 4px;
}
QScrollBar::handle:hover {
    background-color: #4a5266;
}
QScrollBar::handle:pressed {
    background-color: #5a6378;
}
QScrollBar::add-line, QScrollBar::sub-line {
    width: 0px;
    height: 0px;
    border: none;
    background: none;
}
QScrollBar::add-page, QScrollBar::sub-page {
    background: none;
}

/* ---- Item views ---------------------------------------------------- */

QTableView, QListView, QTreeView {
    background-color: #181b22;
    alternate-background-color: #1e222b;
    border: 1px solid #262b36;
    gridline-color: #262b36;
}
QTableView:disabled, QListView:disabled, QTreeView:disabled {
    color: #5c6473;
}
QHeaderView {
    background-color: #1e222b;
    border: none;
}
QHeaderView::section {
    background-color: #1e222b;
    color: #98a0b0;
    padding: 4px 8px;
    border: none;
    border-right: 1px solid #262b36;
    border-bottom: 1px solid #262b36;
}
QHeaderView::section:hover {
    color: #eef0f5;
}
QTableCornerButton::section {
    background-color: #1e222b;
    border: none;
}

/* ---- Menus and tooltips -------------------------------------------- */

QMenu {
    background-color: #1a1d25;
    border: 1px solid #2d3342;
    padding: 4px;
}
QMenu::item {
    background-color: transparent;
    color: #eef0f5;
    padding: 5px 24px 5px 24px;
    border-radius: 4px;
}
QMenu::item:selected {
    background-color: #2d3343;
    color: #ffffff;
}
QMenu::item:disabled {
    color: #5c6473;
}
QMenu::separator {
    height: 1px;
    background-color: #2d3342;
    margin: 4px 6px;
}
QToolTip {
    color: #eef0f5;
    background-color: #1f232c;
    border: 1px solid #343b4b;
    padding: 4px 6px;
}

/* ---- Misc ---------------------------------------------------------- */

QProgressBar {
    background-color: #181b22;
    border: 1px solid #32394a;
    border-radius: 5px;
    color: #eef0f5;
    text-align: center;
}
QProgressBar::chunk {
    background-color: #f5c400;
    border-radius: 4px;
}
QFrame[frameShape="4"], QFrame[frameShape="5"] {
    background-color: #262b36;
    border: none;
}
QFrame[frameShape="4"] {
    min-height: 1px;
    max-height: 1px;
}
QFrame[frameShape="5"] {
    min-width: 1px;
    max-width: 1px;
}
)QSS");
}
