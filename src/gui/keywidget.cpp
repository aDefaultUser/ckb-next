#include <cmath>
#include <QGraphicsDropShadowEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QFontMetricsF>
#include <QPainter>
#include <QRandomGenerator>
#include "icuetheme.h"
#include "keywidget.h"
#include "keyaction.h"
#include "kbbind.h"
#include <QToolTip>
#include <limits>
#include <QLabel>
#include <ckbnextconfig.h>

static const int KEY_SIZE = 12;

static const QColor bgColor(68, 64, 64);
static const QColor bgColorA(68, 64, 64, 35);
static const QColor keyColor(112, 110, 110);
static const QColor sniperColor(130, 90, 90);
static const QColor thumbColor(34, 32, 32);
static const QColor transparentColor(0, 0, 0, 0);
static const QColor highlightAnimColor(136, 200, 240);
static const QColor animColor(112, 200, 110);
static const QColor highlightColor(136, 176, 240);
static const QBrush bgHighlightBrush(QColor(136, 176, 240, 128));
static const QColor red(255, 136, 136);
static const QColor orange(255, 224, 192);
static const QColor blue(128, 224, 255);
static const QColor green(160, 255, 168);
static const QColor white(255, 255, 255);
static const QColor yellow(255, 248, 128);

// iCUE theme
static const QColor icueStage(0x11, 0x13, 0x18);
static const QColor icueCap(0x1d, 0x21, 0x2b);
static const QColor icueCapOffRim(0x2c, 0x32, 0x40);
static const QColor icueBindCap(0x1f, 0x24, 0x30);
static const QColor icueBindRim(0x32, 0x39, 0x4a);
static const QColor icueAccent(0xf5, 0xc4, 0x00);
static const QColor icueAnim(0x38, 0xbd, 0xf8);
static const QColor icueIndicator(0xff, 0xb0, 0x20);
static const QColor icueLegendOff(0x55, 0x5d, 0x6e);

static const int LEGEND_FLAGS = Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextWordWrap;

#ifndef NDEBUG
static const QBrush hitboxBrush(QColor(255, 136, 136, 128));
#endif

// KbLight.cpp
extern QRgb monoRgb(float r, float g, float b);

static const QMap<QString, QString> keyNames {
    {"light", "☼"}, {"lock", "☒"}, {"mute", "🔇"}, {"volup", "▲"}, {"voldn", "▼"},
    {"prtscn",  "PrtScn\nSysRq"}, {"scroll", "Scroll\nLock"}, {"pause", "Pause\nBreak"}, {"stop", "■"}, {"prev", "⏮"}, {"play", "⏯"}, {"next", "⏭"},
    {"pgup", "Page\nUp"}, {"pgdn", "Page\nDown"}, {"numlock", "Num\nLock"},
    {"caps", "Caps"}, {"lshift", "Shift"}, {"rshift", "Shift"},
#ifdef Q_OS_MACOS
    {"lctrl", "⌃"}, {"rctrl", "⌃"}, {"lwin", "⌘"}, {"rwin", "⌘"}, {"lalt", "⌥"}, {"ralt", "⌥"},
#else
    {"lctrl", "Ctrl"}, {"rctrl", "Ctrl"}, {"lwin", "❖"}, {"rwin", "❖"}, {"lalt", "Alt"}, {"ralt", "Alt"},
#endif
    {"rmenu", "▤"}, {"up", "▲"}, {"left", "◀"}, {"down", "▼"}, {"right", "▶"}, {"fn","Fn"},
    {"mouse1", ""}, {"mouse2", ""}, {"mouse3", "∙"}, {"dpiup", "▲"}, {"dpidn", "▼"}, {"wheelup", "▲"}, {"wheeldn", "▼"}, {"dpi", "◉"}, {"mouse5", "▲"}, {"mouse4", "▼"}, {"sniper", "⊕"},
    {"lghtpgm", "☼P"}
};

KeyWidget::KeyWidget(QWidget* parent) :
    QOpenGLWidget(parent), mouseDownMode(NONE), _rgbMode(true), _monochrome(false), _aspectRatio(0.5), drawInfoScale(0.f),
    _keyCacheValid(false), _keyCacheRemapVersion(-1), _keyCacheDpr(0.), _debug(false)
{
    setMouseTracking(true);
    setAttribute(Qt::WA_AlwaysStackOnTop);
#ifdef FPS_COUNTER
    glFpsTimer.start();
    kbLoopElapsed = 0.0;
#endif
}

static inline int calculateControlWheelOffset(int d){
    //return abs((d % 7) - 3);
    switch(d)
    {
    case 1:
    case 8:
    case 9:
        return 0;
    case 2:
    case 7:
    case 10:
        return 1;
    case 3:
    case 6:
        return 2;
    case 4:
    case 5:
        return 3;
    default:
        return -1;
    }
}

static inline QRectF getKeyRect(const Key& key){
    QRectF keyRect(QPointF(key.x, key.y) - QPointF(key.width, key.height) / 2.f + QPointF(1.f, 1.f), QSize(key.width, key.height) - QSize(2, 2));
    // Special case for the pie-shaped ctrl wheel segments
    // We pretend they are small rectangles instead
    if(!strncmp(key.name, "ctrlwheel", 9)){
        int d;
        if(sscanf(key.name + 9, "%d", &d) == 1) {
            const int offX = calculateControlWheelOffset(d + 2);
            const int offY = calculateControlWheelOffset(d);
            float newX = keyRect.x() + offX * 5.5f - 6.5f;
            float newY = keyRect.y() + offY * 5.5f - 6.5f;

            // These are intended to "stack"
            if(offX > 0)
                newX -= 2.7f;
            if(offX == 3)
                newX -= 4.f;

            if(offY > 0)
                newY -= 2.7f;
            if(offY == 3)
                newY -= 4.f;

            keyRect.moveTo(newX, newY);
        }
    }
    return keyRect;
}

// ISO enter is an L shape drawn as a wide top row and a narrower stem on the right that reaches
// down to the next row. The corner under the top row belongs to the key next to it.
static const float ISO_ENTER_TOP_HEIGHT = 10.f, ISO_ENTER_STEM_WIDTH = 13.f;

static inline bool isIsoEnter(const Key& key){
    return !strcmp(key.name, "enter") && key.height == 24;
}

// Areas of a key that respond to the mouse, in key map coordinates
static QVector<QRectF> getKeyHitRects(const Key& key){
    const QRectF keyRect = getKeyRect(key);
    if(!isIsoEnter(key))
        return {keyRect};
    return {
        QRectF(keyRect.left(), keyRect.top(), keyRect.width(), ISO_ENTER_TOP_HEIGHT),
        QRectF(keyRect.right() - ISO_ENTER_STEM_WIDTH, keyRect.top(), ISO_ENTER_STEM_WIDTH, keyRect.height()),
    };
}

static bool keyContains(const Key& key, const QPointF& point){
    for(const QRectF& rect : getKeyHitRects(key)){
        if(rect.contains(point))
            return true;
    }
    return false;
}

static bool keyIntersects(const Key& key, const QRectF& area){
    for(const QRectF& rect : getKeyHitRects(key)){
        if(area.intersects(rect))
            return true;
    }
    return false;
}

void KeyWidget::map(const KeyMap& newMap){
    keyMap = newMap;
    selection = QBitArray(keyMap.count());
    newSelection = QBitArray(keyMap.count());
    animation = QBitArray(keyMap.count());
    _aspectRatio = keyMap.width() / (float)keyMap.height();
    if(keyMap.isKeyboard())
        _aspectRatio -= 0.35;
    else if(keyMap.isMousepad())
        _aspectRatio += 0.35;
    update();
    updateGeometry();

    const KeyMap::Model model = keyMap.model();
    if(!keyMap.isKeyboard()){
        // Prepare image overlays
        _overlayPos.setY(-2.f);
        switch(model){
        case KeyMap::M65:
        case KeyMap::M65E:
            _currentOverlay.load(":/img/overlay_m65.png");
            _overlayPos.setX(2.f);
            break;
        case KeyMap::SABRE:
            _currentOverlay.load(":/img/overlay_sabre.png");
            _overlayPos.setX(1.f);
            break;
        case KeyMap::SCIMITAR:
            _currentOverlay.load(":/img/overlay_scimitar.png");
            _overlayPos.setX(10.3f);
            break;
        case KeyMap::HARPOON:
            _currentOverlay.load(":/img/overlay_harpoon.png");
            _overlayPos.setX(4.3f);
            break;
        case KeyMap::GLAIVE:
            _currentOverlay.load(":/img/overlay_glaive.png");
            _overlayPos.setX(3.5f);
            break;
        case KeyMap::GLAIVEPRO:
            _currentOverlay.load(":/img/overlay_glaivepro.png");
            _overlayPos.setX(3.5f);
            break;
        case KeyMap::KATAR:
        case KeyMap::KATARPROXT:
            _currentOverlay.load(":/img/overlay_katar.png");
            _overlayPos.setX(3.7f);
            _overlayPos.setY(-2.f);
            break;
        case KeyMap::DARKCORE:
            _currentOverlay.load(":/img/overlay_darkcore.png");
            _overlayPos.setX(-5.f);
            _overlayPos.setY(-2.f);
            break;
        case KeyMap::POLARIS:
            _currentOverlay.load(":/img/overlay_polaris.png");
            _overlayPos.setX(-19.5f);
            break;
        case KeyMap::MM700:
            _currentOverlay.load(":/img/overlay_mm700.png");
            _overlayPos.setX(-15.f);
            _overlayPos.setY(2.f);
            break;
        case KeyMap::M95:
            _currentOverlay.load(":/img/overlay_m95.png");
            _overlayPos.setX(35.3f);
            break;
        case KeyMap::IRONCLAW:
            _currentOverlay.load(":/img/overlay_ironclaw.png");
            _overlayPos.setX(2.f);
            break;
        case KeyMap::NIGHTSWORD:
            _currentOverlay.load(":/img/overlay_nightsword.png");
            _overlayPos.setX(2.f);
            break;
        case KeyMap::IRONCLAW_W:
            _currentOverlay.load(":/img/overlay_ironclaw.png");
            _overlayPos.setX(2.f);
            break;
        case KeyMap::M55:
            _currentOverlay.load(":/img/overlay_m55.png");
            _overlayPos.setX(5.7f);
            break;
        case KeyMap::DARKCORERGBPRO:
            _currentOverlay.load(":/img/overlay_darkcore_rgb_pro.png");
            _overlayPos.setX(-5.f);
            _overlayPos.setY(-2.f);
            break;
        case KeyMap::ST100: // Entries without overlays should not be added here. This will (hopefully) be moved.
            _overlayPos.setX(-18.5);
            // fallthrough
        default:
            {
                QImage blank(810, 700, QImage::Format_ARGB32);
                blank.fill(bgColorA);
                _currentOverlay = blank;
                break;
            }
        }
    } else {
        _currentOverlay = QImage();
    }
    calculateDrawInfo(size());
    setDebug(_debug);
}

void KeyWidget::calculateDrawInfo(const QSize& size){
    _keyCacheValid = false;
    const float w = size.width();
    const float h = size.height();
    float xScale = w / (keyMap.width() + KEY_SIZE);
    float yScale = h / (keyMap.height() + KEY_SIZE);
    drawInfoScale = std::fmin(xScale, yScale);
    // FIXME: cleanup
    drawInfoOffset.setX((w / drawInfoScale - keyMap.width()) / 2.f);
    drawInfoOffset.setY((h / drawInfoScale - keyMap.height()) / 2.f);
    if(_currentOverlay.isNull()) {
        _currentOverlayScaled = QImage();
    } else {
        QSize sz = _currentOverlay.size() * drawInfoScale / 9.f;
        // We need to transform the image with QImage::scaled() because painter.drawImage() will butcher it, even with smoothing enabled
        _currentOverlayScaled = _currentOverlay.scaled(sz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
}

void KeyWidget::changeEvent(QEvent* e){
    // Legends are fitted to the font, so they have to be fitted again
    if(e->type() == QEvent::FontChange || e->type() == QEvent::ApplicationFontChange){
        _keyCacheValid = false;
        update();
    }
    QOpenGLWidget::changeEvent(e);
}

bool KeyWidget::event(QEvent* e){
    if(e->type() != QEvent::ToolTip)
        return QOpenGLWidget::event(e);

    QHelpEvent* he = static_cast<QHelpEvent*>(e);
    QPointF mouseCurrentScaled = he->pos() / drawInfoScale - drawInfoOffset;

    for(const Key& key: keyMap){

        // Don't show tooltips for keys in the wrong mode
        if((_rgbMode && !key.hasLed)
                || (!_rgbMode && !key.hasScan))
            continue;

        // Get the name of the key under the cursor
        if(keyContains(key, mouseCurrentScaled)){
            QToolTip::showText(he->globalPos(), _customTooltips.value(key.name, key.friendlyName(false)));
            return true;
        }
    }
    // No key was found under the cursor
    QToolTip::hideText();
    e->ignore();
    return true;
}

void KeyWidget::setDebug(bool debug){
#ifndef NDEBUG
    _debug = debug;
    hitboxes.clear();
    if(debug)
        for(const Key& key : keyMap)
            hitboxes[key.name] = getKeyRect(key);
    update();
#endif
}

void KeyWidget::colorMap(const QColorMap& newColorMap){
    _colorMap = newColorMap;
    update();
}

void KeyWidget::displayColorMap(const ColorMap& newDisplayMap, const QSet<QString>& indicators, quint64 renderInterval){
    if(!isVisible())
        return;
    _displayColorMap = newDisplayMap;
    _indicators = indicators;
#ifdef FPS_COUNTER
    if(renderInterval != std::numeric_limits<quint64>::max())
        kbLoopElapsed = renderInterval;
#endif
    update();
}

void KeyWidget::bindMap(const BindMap& newBindMap){
    _bindMap = newBindMap;
    update();
}

// Keys drawn as circles instead of rectangles
static bool isRoundButton(KeyMap::Model model, const char* name){
    if(!strcmp(name, "ctrlwheelb"))
        return true;
    if(model == KeyMap::STRAFE || model == KeyMap::K95P || model == KeyMap::K100 || model == KeyMap::K70MK2 || model == KeyMap::STRAFE_MK2
            || model == KeyMap::K70_TKL || model == KeyMap::K70_PRO || model == KeyMap::K70_PRO_TKL)
        return false;
    return !strcmp(name, "mr") || !strcmp(name, "m1") || !strcmp(name, "m2") || !strcmp(name, "m3")
            || !strcmp(name, "light") || !strcmp(name, "lock") || !strcmp(name, "lghtpgm") || (model == KeyMap::K65 && !strcmp(name, "mute"));
}

// Keyboards whose logo keys are drawn wider than their key size
static inline bool hasWideLogos(KeyMap::Model model){
    return model == KeyMap::K70MK2 || model == KeyMap::STRAFE_MK2 || model == KeyMap::K70_TKL || model == KeyMap::K70_PRO;
}

static inline bool isSidelight(const char* name){
    return !strcmp(name, "lsidel") || !strcmp(name, "rsidel");
}

// Text printed on a key. With remap, the key shows what it does after the global modifier remap.
static QString keyLegend(const Key& key, KeyMap::Model model, KeyMap::Layout layout, bool remap){
    const QString keyName = remap ? KbBind::globalRemap(key.name) : QString(key.name);
    QString name = key.friendlyName(false).split(" ").last();
    name = keyNames.value(keyName, name);

    if(model == KeyMap::SABRE && keyName == "thumb1")
        name = "∙";
    else if(model == KeyMap::K65 && keyName == "volup")
        name = "🔊";
    else if(model == KeyMap::K65 && keyName == "voldn")
        name = "🔉";

    if((layout == KeyMap::EU || layout == KeyMap::EU_DVORAK) && (keyName == "hash" || keyName == "bslash_iso"))
        // Don't differentiate backslashes on the EU layout
        name = "\\";
    return name;
}

// Largest pixel size (from a scale dependent starting point) at which the legend fits in rect
static int fitLegendPixelSize(QFont font, const QString& keyName, const QString& legend, const QRectF& rect, float scale){
    int size = qMax(1, static_cast<int>(5.25f * scale));
    if(keyName == "mr" || keyName == "m1" || keyName == "m2" || keyName == "m3" || keyName == "up" || keyName == "down" || keyName == "left" || keyName == "right" || keyName == "lghtpgm")
        // Use a smaller size for MR, M1 - M3, and arrow keys
        size = static_cast<int>(size * 0.75);
    else if(keyName == "end")
        // Use a smaller size for "End" to match everything else in that area
        size = static_cast<int>(size * 0.65);
    else if(keyName == "light"
#ifndef Q_OS_MACOS
            || keyName == "lwin" || keyName == "rwin"
#endif
            )
        // Use a larger font size for Super (Linux only) and Brightness to compensate for the unicode symbols looking smaller
        size = static_cast<int>(size * 1.3);
    size = qMax(1, size);

    font.setPixelSize(size);
    QRectF bounds = QFontMetricsF(font).boundingRect(rect, LEGEND_FLAGS, legend);
    while((bounds.height() >= rect.height() - 8. || bounds.width() >= rect.width() - 2.) && size >= 5){
        // Scale font size down until it fits inside the key
        size -= 2;
        font.setPixelSize(size);
        bounds = QFontMetricsF(font).boundingRect(rect, LEGEND_FLAGS, legend);
    }
    return size;
}

void KeyWidget::ensureKeyCache(){
    const qint64 remapVersion = KbBind::globalRemapVersion();
    const qreal dpr = devicePixelRatioF();
    if(_keyCacheValid && _keyCacheRemapVersion == remapVersion && _keyCacheDpr == dpr)
        return;
    _keyCacheValid = true;
    _keyCacheRemapVersion = remapVersion;
    _keyCacheDpr = dpr;

    const KeyMap::Model model = keyMap.model();
    const KeyMap::Layout layout = keyMap.layout();
    const float s = drawInfoScale;
    const qreal capRadius = 1.6f * s;
    QFont legendFont = font();
    legendFont.setBold(true);

    _keyCache.clear();
    _keyCache.reserve(keyMap.count());
    int d;
    for(const Key& key : keyMap){
        KeyRenderInfo info;
        info.sidelight = isSidelight(key.name);
        info.legendPixelSize = 0;

        float x = key.x + drawInfoOffset.x() - key.width / 2.f + 1.f;
        float y = key.y + drawInfoOffset.y() - key.height / 2.f + 1.f;
        float w = key.width - 2.f;
        float h = key.height - 2.f;

        // Keycap geometry for the iCUE renderer. Mirrors the shapes in paintClassic().
        if(info.sidelight || !strcmp(key.name, "logo") || !strcmp(key.name, "back")){
            // Drawn without a keycap
        } else if(isRoundButton(model, key.name)){
            info.capPath.addEllipse(QRectF((x + w / 8.f) * s, (y + h / 8.f) * s, w * 0.75f * s, h * 0.75f * s));
        } else if(hasWideLogos(model) && key.friendlyName().startsWith("Logo")){
            info.capPath.addRoundedRect(QRectF((x - 5.f) * s, y * s, (w + 10.f) * s, h * s), capRadius, capRadius);
        } else if(sscanf(key.name, "ctrlwheel%d", &d) == 1){
            // Undo the offset in the keymap definition, see paintClassic()
            const float wx = key.x - calculateControlWheelOffset(d + 2) + drawInfoOffset.x() - 20 / 2.f + 1.f;
            const float wy = key.y - calculateControlWheelOffset(d) + drawInfoOffset.y() - 20 / 2.f + 1.f;
            const float ww = 20 - 2.f;
            const int angle = 90 - 45 * (d - 1);
            QPainterPath pie;
            const QRectF outer(wx * s, wy * s, ww * s, ww * s);
            pie.moveTo(outer.center());
            pie.arcTo(outer, angle, -45);
            QPainterPath hub;
            const QRectF inner((wx + 5.f) * s, (wy + 5.f) * s, (ww - 10.f) * s, (ww - 10.f) * s);
            hub.moveTo(inner.center());
            hub.arcTo(inner, angle, 360);
            info.capPath = pie - hub;
        } else if(isIsoEnter(key)){
            // ISO enter is a single L shape: a wide top row and a narrower stem down to the next row
            const qreal left = x * s, top = y * s, right = (x + w) * s, bottom = (y + 22.f) * s;
            const qreal stemLeft = (x + w - ISO_ENTER_STEM_WIDTH) * s, step = (y + ISO_ENTER_TOP_HEIGHT) * s;
            const qreal r = capRadius;
            QPainterPath& p = info.capPath;
            p.moveTo(left + r, top);
            p.lineTo(right - r, top);
            p.quadTo(right, top, right, top + r);
            p.lineTo(right, bottom - r);
            p.quadTo(right, bottom, right - r, bottom);
            p.lineTo(stemLeft + r, bottom);
            p.quadTo(stemLeft, bottom, stemLeft, bottom - r);
            p.lineTo(stemLeft, step + r);
            p.quadTo(stemLeft, step, stemLeft - r, step);
            p.lineTo(left + r, step);
            p.quadTo(left, step, left, step - r);
            p.lineTo(left, top + r);
            p.quadTo(left, top, left + r, top);
            p.closeSubpath();
        } else {
            if(!strcmp(key.name, "enter") || !strcmp(key.name, "rshift") || !strcmp(key.name, "stop")){
                x -= 1.f;
                w += 1.f;
            } else if(!strcmp(key.name, "caps") || !strcmp(key.name, "lshift") || !strcmp(key.name, "next")){
                w += 1.f;
            }
            info.capPath.addRoundedRect(QRectF(x * s, y * s, w * s, h * s), capRadius, capRadius);
        }

        // LED shapes that aren't the whole keycap
        if(!strcmp(key.name, "logo") || key.friendlyName() == QLatin1String("Logo 1") || !strcmp(key.name, "back")){
            info.ledPath = logoPath(&key);
        } else if((model == KeyMap::K70MK2 || model == KeyMap::STRAFE_MK2) && key.friendlyName() == "Logo 2"){
            const float ly = key.y + drawInfoOffset.y() - 1.8f;
            info.ledPath.addRoundedRect(QRectF((key.x + drawInfoOffset.x() - key.width / 2.f - 2.f) * s, ly * s, (key.width + 4.f) * s, 3.6f * s),
                                        capRadius / 2., capRadius / 2.);
        }

        // Underglow outlines, so that animation frames only need to fill them
        if(key.hasLed && !info.sidelight){
            const QPainterPath& lit = info.ledPath.isEmpty() ? info.capPath : info.ledPath;
            QPainterPathStroker stroker;
            stroker.setCapStyle(Qt::RoundCap);
            stroker.setJoinStyle(Qt::RoundJoin);
            stroker.setWidth(2.6 * s);
            info.glowOuter = stroker.createStroke(lit);
            stroker.setWidth(1.2 * s);
            info.glowInner = stroker.createStroke(lit);
        }

        // Legends: every scancode in binding mode, regular keycaps in RGB mode (iCUE theme only)
        const bool hasLegend = _rgbMode ? (IcueTheme::isIcueDark() && key.hasLed && key.hasScan && info.ledPath.isEmpty() && !info.capPath.isEmpty())
                                        : key.hasScan;
        if(hasLegend){
            const float lx = key.x + drawInfoOffset.x() - key.width / 2.f + 1.f;
            const float ly = key.y + drawInfoOffset.y() - key.height / 2.f;
            info.legendRect = QRectF(lx * s, ly * s - 1.f, (key.width - 2.f) * s, key.height * s);
            // On the iCUE ISO enter, center the legend on the wide top row instead of across both rows
            if(IcueTheme::isIcueDark() && isIsoEnter(key))
                info.legendRect.setHeight(12.f * s);
            info.legend = keyLegend(key, model, layout, !_rgbMode);
            const QString keyName = _rgbMode ? QString(key.name) : KbBind::globalRemap(key.name);
            info.legendPixelSize = fitLegendPixelSize(legendFont, keyName, info.legend, info.legendRect, s);
        }
        _keyCache.append(info);
    }

    buildDeckImage();
}

void KeyWidget::buildDeckImage(){
    _deckImage = QImage();
    if(!IcueTheme::isIcueDark() || !keyMap.isKeyboard() || !_currentOverlayScaled.isNull() || keyMap.count() == 0)
        return;

    // Bounding box of every key, in keymap units
    QRectF bounds;
    for(const Key& key : keyMap)
        bounds |= QRectF(key.x - key.width / 2.f, key.y - key.height / 2.f, key.width, key.height);
    const float s = drawInfoScale;
    const QRectF deck = bounds.translated(drawInfoOffset).adjusted(-3.5, -3.5, 3.5, 3.5);
    const QRectF deckPx(deck.topLeft() * s, deck.size() * s);
    const qreal shadow = 2.5 * s;
    const QRect imageRect = deckPx.adjusted(-shadow, -shadow, shadow, shadow * 1.5).toAlignedRect();

    const qreal dpr = devicePixelRatioF();
    _deckImage = QImage(imageRect.size() * dpr, QImage::Format_ARGB32_Premultiplied);
    _deckImage.setDevicePixelRatio(dpr);
    _deckImage.fill(Qt::transparent);
    _deckPos = imageRect.topLeft();

    QPainter p(&_deckImage);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(-imageRect.topLeft());
    p.setPen(Qt::NoPen);

    // Soft drop shadow from stacked translucent outlines, offset downwards
    const qreal radius = 2.2 * s;
    for(int i = 4; i >= 1; i--){
        const qreal grow = shadow * i / 4.;
        p.setBrush(QColor(0, 0, 0, 22));
        p.drawRoundedRect(deckPx.adjusted(-grow, -grow * 0.6, grow, grow * 1.2), radius + grow, radius + grow);
    }

    QPainterPath deckPath;
    deckPath.addRoundedRect(deckPx, radius, radius);
    QLinearGradient body(deckPx.topLeft(), deckPx.bottomLeft());
    body.setColorAt(0., QColor(0x1f, 0x23, 0x2d));
    body.setColorAt(0.5, QColor(0x19, 0x1c, 0x24));
    body.setColorAt(1., QColor(0x14, 0x17, 0x1e));
    p.fillPath(deckPath, body);

    // Brushed metal: faint horizontal streaks with a fixed seed so the texture never changes
    p.save();
    p.setClipPath(deckPath);
    QRandomGenerator streaks(0x1b1c);
    for(qreal y = deckPx.top(); y < deckPx.bottom(); y += 1. / dpr){
        p.setPen(QPen(QColor(255, 255, 255, streaks.bounded(7)), 1. / dpr));
        p.drawLine(QPointF(deckPx.left(), y), QPointF(deckPx.right(), y));
    }
    p.restore();

    // Bevel: light top edge and a crisp rim
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(255, 255, 255, 20), 1.));
    p.drawLine(QPointF(deckPx.left() + radius, deckPx.top() + 1.5), QPointF(deckPx.right() - radius, deckPx.top() + 1.5));
    p.setPen(QPen(QColor(0x2d, 0x33, 0x42), 1.5));
    p.drawRoundedRect(deckPx.adjusted(0.75, 0.75, -0.75, -0.75), radius, radius);
}

QColor KeyWidget::bindLegendColor(const Key& key, bool icue) const {
    // Unbound, custom program, special function, media, standard and remapped keys
    static const QColor icueColors[] = {QColor(0xff, 0x6b, 0x6b), QColor(0xff, 0xb8, 0x6b), QColor(0x5c, 0xcf, 0xff),
                                        QColor(0x5b, 0xe3, 0x8a), QColor(0xee, 0xf0, 0xf5), QColor(0xff, 0xe0, 0x66)};
    const QColor* const colors = icue ? icueColors : nullptr;
    const KeyMap::Model model = keyMap.model();
    const QString bind = _bindMap.value(key.name);
    const QString def = KbBind::defaultAction(key.name, model);
    if(bind.isEmpty())
        return colors ? colors[0] : red;
    if(KeyAction(bind).isProgram())
        return colors ? colors[1] : orange;
    // Special and media keys are only colored as such if not mapped to a different function, otherwise they count as remapped
    if(KeyAction(bind).isSpecial() && (bind == def || !KeyAction(def).isSpecial()))
        return colors ? colors[2] : blue;
    if(KeyAction(bind).isMedia() && (bind == def || !KeyAction(def).isMedia()))
        return colors ? colors[3] : green;
    if(bind == def)
        return colors ? colors[4] : white;
    return colors ? colors[5] : yellow;
}

void KeyWidget::paintGL(){
    // Don't bother painting anything if the scale is 0
    if(drawInfoScale <= 0.f)
        return;
    // Determine which keys to highlight
    QBitArray highlight;
    switch(mouseDownMode){
    case SET:
        highlight = newSelection;
        break;
    case ADD:
        highlight = selection | newSelection;
        break;
    case SUBTRACT:
        highlight = selection & ~newSelection;
        break;
    case TOGGLE:
        highlight = selection ^ newSelection;
        break;
    default:
        highlight = selection;
    }

    // Clear everything before QPainter takes over the GL state
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    painter.setPen(Qt::NoPen);

    ensureKeyCache();
    const bool icue = IcueTheme::isIcueDark() && keyMap.isKeyboard();
    if(icue)
        paintIcueKeyboard(painter, highlight);
    else
        paintClassic(painter, highlight);

    // Draw mouse highlight (if any)
    if(mouseDownMode != NONE && mouseHighlightRect.isValid()){
        if(icue){
            painter.setPen(QPen(icueAccent, 1.));
            painter.setBrush(QColor(icueAccent.red(), icueAccent.green(), icueAccent.blue(), 40));
        } else {
            painter.setPen(QPen(highlightColor, 0.5));
            painter.setBrush(bgHighlightBrush);
        }
        painter.drawRect(mouseHighlightRect);
    }

#ifndef NDEBUG
    if(_debug){
        painter.setBrush(hitboxBrush);
        painter.setPen(red);
        for(const QRectF& hitbox : hitboxes)
            painter.drawRect(QRectF((hitbox.x() + drawInfoOffset.x()) * drawInfoScale, (hitbox.y() + drawInfoOffset.y()) * drawInfoScale, hitbox.width()*drawInfoScale, hitbox.height()*drawInfoScale));
    }
#endif

#ifdef FPS_COUNTER
    painter.setPen(QPen(green, 1.0));
    QFont fpsfont = painter.font();
    fpsfont.setBold(true);
    fpsfont.setPointSize(14);
    painter.setFont(fpsfont);
    painter.drawText(5, 18, QString::number(1.0/((double)glFpsTimer.restart()/1000.0), 'f', 2));
    painter.setPen(QPen(blue, 1.0));
    if(kbLoopElapsed > 0.0)
        painter.drawText(5, 36, QString::number(1.0/(kbLoopElapsed/1000.0), 'f', 2));
#endif
}

// Mixes b into a. t ranges from 0 (only a) to 255 (only b).
static inline QColor mixColor(const QColor& a, const QColor& b, int t){
    return QColor(a.red() + (b.red() - a.red()) * t / 255,
                  a.green() + (b.green() - a.green()) * t / 255,
                  a.blue() + (b.blue() - a.blue()) * t / 255);
}

// LED color used for a legend. Dim colors are lifted towards white so the text stays readable.
static inline QColor legendColorForLed(const QColor& led){
    const int luma = (led.red() * 299 + led.green() * 587 + led.blue() * 114) / 1000;
    if(luma == 0)
        return icueLegendOff;
    if(luma >= 140)
        return led;
    return mixColor(led, Qt::white, (140 - luma) * 160 / 140);
}

void KeyWidget::paintIcueKeyboard(QPainter& painter, const QBitArray& highlight){
    const float s = drawInfoScale;

    // Stage and keyboard deck
    if(_currentOverlayScaled.isNull())
        painter.fillRect(rect(), icueStage);
    else
        painter.drawImage(QRectF((_overlayPos + drawInfoOffset) * s, _currentOverlayScaled.size()), _currentOverlayScaled);
    if(!_deckImage.isNull())
        painter.drawImage(_deckPos, _deckImage);

    // Resolve the LED colors once, they are needed by both passes below
    QVector<QColor> leds;
    if(_rgbMode){
        leds.reserve(keyMap.count());
        for(const Key& key : keyMap){
            QRgb color;
            const QRgb* inDisplay = _displayColorMap.colorForName(key.name);
            if(inDisplay)
                // Color in display map? Grab it from there
                // (monochrome conversion not necessary as this would have been done by the animation)
                color = *inDisplay;
            else {
                // Otherwise, read from base map
                color = _colorMap.value(key.name);
                if(_monochrome)
                    color = monoRgb(qRed(color), qGreen(color), qBlue(color));
            }
            leds.append(QColor(color));
        }

        // Underglow first, so that it never covers a neighbouring keycap
        int i = -1;
        for(const Key& key : keyMap){
            i++;
            const KeyRenderInfo& info = _keyCache.at(i);
            const QColor& led = leds.at(i);
            const int level = qMax(qMax(led.red(), led.green()), led.blue());
            if(!key.hasLed || info.glowOuter.isEmpty() || level == 0)
                continue;
            QColor halo = led;
            halo.setAlpha(36 * level / 255);
            painter.fillPath(info.glowOuter, halo);
            halo.setAlpha(80 * level / 255);
            painter.fillPath(info.glowInner, halo);
        }
    }

    QFont legendFont = font();
    legendFont.setBold(true);
    int i = -1;
    for(const Key& key : keyMap){
        i++;
        // In RGB mode, ignore keys without LEDs
        if((_rgbMode && !key.hasLed) || (!_rgbMode && !key.hasScan))
            continue;
        const KeyRenderInfo& info = _keyCache.at(i);

        if(_rgbMode){
            const QColor& led = leds.at(i);
            const bool lit = led.red() || led.green() || led.blue();
            if(info.sidelight){
                drawStrafeSidelights(&key, &painter, icueCapOffRim, led, icueStage);
                continue;
            }
            if(!info.capPath.isEmpty()){
                // Matte keycap lit from below: tinted face and a rim in the LED color
                const QColor face = lit ? mixColor(icueCap, led, 40) : icueCap;
                const QRectF capRect = info.capPath.boundingRect();
                QLinearGradient faceGradient(capRect.topLeft(), capRect.bottomLeft());
                faceGradient.setColorAt(0., face.lighter(115));
                faceGradient.setColorAt(1., face);
                painter.setBrush(faceGradient);
                painter.setPen(lit ? QPen(led, 1.2) : QPen(icueCapOffRim, 1.));
                painter.drawPath(info.capPath);
            }
            if(!info.ledPath.isEmpty()){
                painter.setPen(Qt::NoPen);
                painter.fillPath(info.ledPath, lit ? led : icueCapOffRim);
            }
            if(!info.legend.isEmpty()){
                legendFont.setPixelSize(info.legendPixelSize);
                painter.setFont(legendFont);
                painter.setPen(lit ? legendColorForLed(led) : icueLegendOff);
                painter.drawText(info.legendRect, LEGEND_FLAGS, info.legend);
            }
        } else {
            if(!info.capPath.isEmpty()){
                const QRectF capRect = info.capPath.boundingRect();
                QLinearGradient faceGradient(capRect.topLeft(), capRect.bottomLeft());
                faceGradient.setColorAt(0., icueBindCap.lighter(112));
                faceGradient.setColorAt(1., icueBindCap);
                painter.setBrush(faceGradient);
                painter.setPen(QPen(icueBindRim, 1.));
                painter.drawPath(info.capPath);
            }
            if(!info.legend.isEmpty()){
                legendFont.setPixelSize(info.legendPixelSize);
                painter.setFont(legendFont);
                painter.setPen(bindLegendColor(key, true));
                painter.drawText(info.legendRect, LEGEND_FLAGS, info.legend);
            }
        }

        // State outlines: animation membership in cyan, selection in Corsair yellow on top
        const QPainterPath& outline = info.capPath.isEmpty() ? info.ledPath : info.capPath;
        painter.setBrush(Qt::NoBrush);
        if(animation.testBit(i))
            painter.strokePath(outline, QPen(icueAnim, highlight.testBit(i) ? 4. : 2.));
        if(highlight.testBit(i))
            painter.strokePath(outline, QPen(icueAccent, 2.));

        // Indicator override: a small status dot in the top right corner
        if(_rgbMode && _indicators.contains(key.name)){
            const QRectF bounds = outline.boundingRect();
            const qreal dot = qMax(3., 1.8 * s);
            painter.setPen(QPen(icueStage, 1.));
            painter.setBrush(icueIndicator);
            painter.drawEllipse(QRectF(bounds.right() - dot * 1.4, bounds.top() + dot * 0.4, dot, dot));
        }
    }
    painter.setPen(Qt::NoPen);
}

void KeyWidget::paintClassic(QPainter& painter, const QBitArray& highlight){
    const KeyMap::Model model = keyMap.model();

    // Draw background
    if(!_currentOverlayScaled.isNull()){
        // FIXME: Properly centre this instead of relying on a pre-set offset
        // The overlay has a resolution of 9px per keymap unit
        QPointF pos = (_overlayPos + drawInfoOffset) * drawInfoScale;
        painter.drawImage(QRectF(pos, _currentOverlayScaled.size()), _currentOverlayScaled);
    } else {
        // Otherwise, draw a solid background
        painter.setBrush(QBrush(bgColor));
        painter.drawRect(rect());
    }

    // Draw key backgrounds
    painter.setPen(Qt::NoPen);
    int i = -1;
    int d;
    for(const Key& key : keyMap){
        i++;
        float x = key.x + drawInfoOffset.x() - key.width / 2.f + 1.f;
        float y = key.y + drawInfoOffset.y() - key.height / 2.f + 1.f;
        float w = key.width - 2.f;
        float h = key.height - 2.f;
        // In RGB mode, ignore keys without LEDs
        if((_rgbMode && !key.hasLed)
                || (!_rgbMode && !key.hasScan))
            continue;
        // Set color based on key highlight
        painter.setOpacity(1.);
        if(highlight.testBit(i)){
            if(animation.testBit(i))
                painter.setBrush(QBrush(highlightAnimColor));
            else
                painter.setBrush(QBrush(highlightColor));
        } else if(animation.testBit(i)){
            painter.setBrush(QBrush(animColor));
        } else {
            if(!strcmp(key.name, "sniper"))
                // Sniper key uses a reddish base color instead of the usual grey
                painter.setBrush(QBrush(sniperColor));
            else if(model == KeyMap::SCIMITAR && !strncmp(key.name, "thumb", 5) && strcmp(key.name, "thumb"))
                // Thumbgrid keys use a black color
                painter.setBrush(QBrush(thumbColor));
            else if(!strcmp(key.name, "lsidel") || !strcmp(key.name, "rsidel") || !strcmp(key.name, "logo"))
                // Strafe side lights have different background
                painter.setBrush(QBrush(transparentColor));
            else {
                painter.setBrush(QBrush(keyColor));
                if(KeyMap::isMouse(model))
                    painter.setOpacity(0.7);
            }
        }
        if(isRoundButton(model, key.name)){
            // Not all devices have circular buttons
            x += w / 8.f;
            y += h / 8.f;
            w *= 0.75f;
            h *= 0.75f;
            painter.drawEllipse(QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale));
        } else if (model == KeyMap::POLARIS) {
            // Draw the edges as polygons
            if(!strcmp(key.name, "zone11")){
               drawBottomLeftCorner(&painter, x, y, w, h+2.f, drawInfoScale);
            } else if(!strcmp(key.name, "zone5")){
                drawBottomRightCorner(&painter, x, y, w, h+2.f, drawInfoScale);
            } else
                painter.drawRect(QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale));
        } else if (model == KeyMap::MM700) {
            // Draw the edges as polygons
            if(!strcmp(key.name, "zone1")) {
                QPointF edgePoints[6] = {
                    QPointF( x*drawInfoScale,           y*drawInfoScale),
                    QPointF((x + w+60)*drawInfoScale,   y*drawInfoScale),
                    QPointF((x + w+60)*drawInfoScale,   (y + h)*drawInfoScale),
                    QPointF((x + h)*drawInfoScale,      (y + h)*drawInfoScale),
                    QPointF((x + h)*drawInfoScale,      (y + w)*drawInfoScale),
                    QPointF( x*drawInfoScale,           (y + w)*drawInfoScale),
                };
                painter.drawPolygon(edgePoints, 6);
            } else if(!strcmp(key.name, "zone2")) {
                QPointF edgePoints[8] = {
                    QPointF( (x-5) *drawInfoScale,               y*drawInfoScale),
                    QPointF((x + w)*drawInfoScale,          y*drawInfoScale),
                    QPointF((x + w)*drawInfoScale,          (y + h)*drawInfoScale),
                    QPointF((x - h + w - 77)*drawInfoScale, (y + h)*drawInfoScale),
                    QPointF((x - h + w - 77)*drawInfoScale, (y + h - w)*drawInfoScale),
                    QPointF( x*drawInfoScale,               (y + h - w)*drawInfoScale),
                    QPointF( (x)*drawInfoScale,             (y + w)*drawInfoScale),
                    QPointF( (x- 5 )*drawInfoScale,         (y + w)*drawInfoScale),
                };
                painter.drawPolygon(edgePoints, 8);
            } else
                painter.drawRect(QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale));
        } else if(model == KeyMap::ST100){
            // Draw the edges as polygons
            if(!strcmp(key.name, "zone7")){
                drawBottomLeftCorner(&painter, x, y, w, h, drawInfoScale);
             } else if(!strcmp(key.name, "zone4")){
                drawBottomRightCorner(&painter, x, y, w, h, drawInfoScale);
            } else if (!strcmp(key.name, "zone2")){
                drawTopRightCorner(&painter, x, y, w, h, drawInfoScale);
            } else if (!strcmp(key.name, "zone9")){
                drawTopLeftCorner(&painter, x, y, w, h, drawInfoScale);
            } else
                painter.drawRect(QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale));
        } else if ((model == KeyMap::K70MK2 || model == KeyMap::STRAFE_MK2 || model == KeyMap::K70_TKL || model == KeyMap::K70_PRO) && key.friendlyName().startsWith("Logo")) {
            w += 10.f;
            x -= 5.f;
            painter.drawRect(QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale));
        } else if (model == KeyMap::M95) {
            painter.drawRect(QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale));
        } else if (sscanf(key.name, "ctrlwheel%d", &d) == 1) {
            // Undo the offset in the keymap definition
            // Hardcode (20, 20) here so that key.width and key.height can be used for the hover rectangles
            x = key.x - calculateControlWheelOffset(d + 2) + drawInfoOffset.x() - 20 / 2.f + 1.f;
            y = key.y - calculateControlWheelOffset(d) + drawInfoOffset.y() - 20 / 2.f + 1.f;
            w = h = 20 - 2.f;
            float bx = x + 5.f;
            float by = y + 5.f;
            float bw = w - 10.f;
            float bh = h - 10.f;

            int angle = 90 - 45 * (d - 1);

            // Create a pie
            QPainterPath p;
            QRectF rect = QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale);
            p.moveTo(rect.center());
            p.arcTo(rect, angle, -45);

            // Create a smaller inner circle
            QPainterPath p2;
            QRectF rect2 = QRectF(bx * drawInfoScale, by * drawInfoScale, bw * drawInfoScale, bh * drawInfoScale);
            p2.moveTo(rect2.center());
            p2.arcTo(rect2, angle, 360);

            // Draw their difference
            painter.drawPath(p-p2);
            //QPainterPath diff = p - p2;

            //bgPainter.drawRect(diff.boundingRect() - QMarginsF(1*scale, 1*scale, 1*scale, 1*scale));
        } else {
            if(!strcmp(key.name, "enter")){
                if(key.height == 24){
                    // ISO enter key isn't rectangular
                    h = 10.f;
                    painter.drawRect(QRectF((x + w - 13.f) * drawInfoScale, y * drawInfoScale, 13.f * drawInfoScale, 22.f * drawInfoScale));
                } else {
                    // US enter key isn't perfectly centered, needs an extra pixel on the left to appear correctly
                    x -= 1.f;
                    w += 1.f;
                }
            } else if(!strcmp(key.name, "rshift") || !strcmp(key.name, "stop")){
                // A few other keys also need extra pixels
                x -= 1.f;
                w += 1.f;
            } else if(!strcmp(key.name, "caps") || !strcmp(key.name, "lshift") || !strcmp(key.name, "next")){
                w += 1.f;
            }
            painter.drawRect(QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale));
        }
    }

    painter.setOpacity(1.0);

    // Render the key decorations (RGB -> light circles, binding -> key names)
    if(_rgbMode){
        // Draw key colors (RGB mode)
        for(const Key& key : keyMap){
            if(!key.hasLed)
                continue;
            float x = key.x + drawInfoOffset.x() - 1.8f;
            float y = key.y + drawInfoOffset.y() - 1.8f;
            float w = 3.6f;
            float h = 3.6f;
            /*if(model == KeyMap::K55){
                x = key.x;
                y = key.y;
                w = key.width;
                h = key.height;
            }*/
            // Display a white circle around regular keys, red circle around indicators
            if(_indicators.contains(key.name))
                painter.setPen(QPen(QColor(255, 248, 136), 1.5));
            else
                painter.setPen(QPen(QColor(255, 255, 255), 1.5));
            QRgb color;
            const QRgb* inDisplay = _displayColorMap.colorForName(key.name);
            if(inDisplay)
                // Color in display map? Grab it from there
                // (monochrome conversion not necessary as this would have been done by the animation)
                color = *inDisplay;
            else {
                // Otherwise, read from base map
                color = _colorMap.value(key.name);
                if(_monochrome)
                    color = monoRgb(qRed(color), qGreen(color), qBlue(color));
            }
            painter.setBrush(QBrush(color));
            // Strafe side lights (toggle lights with no animation)
            if(!strcmp(key.name, "lsidel") || !strcmp(key.name, "rsidel")) {
                drawStrafeSidelights(&key, &painter, keyColor, color, bgColor);
            } else if(!strcmp(key.name, "logo") || key.friendlyName() == QLatin1String("Logo 1") || !strcmp(key.name, "back")) { // Logos
                drawLogo(&key, &painter);
            } else if (model == KeyMap::POLARIS) {
                float kx = key.x + drawInfoOffset.x() - key.width / 2.f + 2.f;
                float ky = key.y + drawInfoOffset.y() - key.height / 2.f + 2.f;
                float kw = key.width - 4.f;
                float kh = key.height - 4.f;
                // No border
                painter.setPen(QPen(QColor(0,0,0,0), 1));
                // Draw the edges as polygons
                if(!strcmp(key.name, "zone11")){
                    drawBottomLeftCorner(&painter, kx, ky, kw, kh+2.f, drawInfoScale);
                 } else if(!strcmp(key.name, "zone5")){
                    drawBottomRightCorner(&painter, kx, ky, kw, kh+2.f, drawInfoScale);
                 } else
                    painter.drawRect(QRectF(kx * drawInfoScale, ky * drawInfoScale, kw * drawInfoScale, kh * drawInfoScale));
             } else if (model == KeyMap::MM700) {
                float kx = key.x + drawInfoOffset.x() - key.width / 2.f + 2.f;
                float ky = key.y + drawInfoOffset.y() - key.height / 2.f + 2.f;
                float kw = key.width - 4.f;
                float kh = key.height - 4.f;
                // No border
                painter.setPen(QPen(QColor(0,0,0,0), 1));
                // Draw the edges as polygons
                if(!strcmp(key.name, "zone1")) {
                    QPointF edgePoints[6] = {
                        QPointF( kx*drawInfoScale,          ky*drawInfoScale),
                        QPointF((kx + kw+60)*drawInfoScale, ky*drawInfoScale),
                        QPointF((kx + kw+60)*drawInfoScale, (ky + kh)*drawInfoScale),
                        QPointF((kx + kh)*drawInfoScale,    (ky + kh)*drawInfoScale),
                        QPointF((kx + kh)*drawInfoScale,    (ky + kw)*drawInfoScale),
                        QPointF( kx*drawInfoScale,          (ky + kw)*drawInfoScale),
                    };
                    painter.drawPolygon(edgePoints, 6);
                 } else if(!strcmp(key.name, "zone2")) {
                    QPointF edgePoints[8] = {
                        QPointF( (kx-5)*drawInfoScale,              ky*drawInfoScale),
                        QPointF((kx + kw)*drawInfoScale,            ky*drawInfoScale),
                        QPointF((kx + kw)*drawInfoScale,            (ky + kh)*drawInfoScale),
                        QPointF((kx - kh + kw - 77)*drawInfoScale,  (ky + kh)*drawInfoScale),
                        QPointF((kx - kh + kw - 77)*drawInfoScale,  (ky + kh - kw)*drawInfoScale),
                        QPointF( kx*drawInfoScale,                  (ky + kh - kw)*drawInfoScale),
                        QPointF( (kx)*drawInfoScale,                (ky + kw)*drawInfoScale),
                        QPointF( (kx- 5 )*drawInfoScale,            (ky + kw)*drawInfoScale),
                    };
                    painter.drawPolygon(edgePoints, 8);
                 } else if(!strcmp(key.name, "zone3")) {
                    drawLogo(&key , &painter);
                 } else
                    painter.drawRect(QRectF(kx * drawInfoScale, ky * drawInfoScale, kw * drawInfoScale, kh * drawInfoScale));
            } else if (model == KeyMap::ST100) {
                float kx = key.x + drawInfoOffset.x() - key.width / 2.f + 2.f;
                float ky = key.y + drawInfoOffset.y() - key.height / 2.f + 2.f;
                float kw = key.width - 4.f;
                float kh = key.height - 4.f;
                // No border
                painter.setPen(QPen(QColor(0,0,0,0), 1));
                // Draw the edges as polygons
                if(!strcmp(key.name, "zone2")){
                    drawTopRightCorner(&painter, kx, ky, kw, kh, drawInfoScale);
                } else if(!strcmp(key.name, "zone4")){
                    drawBottomRightCorner(&painter, kx, ky, kw, kh, drawInfoScale);
                } else if(!strcmp(key.name, "zone5")){
                    drawLogo(&key, &painter);
                } else if(!strcmp(key.name, "zone7")){
                    drawBottomLeftCorner(&painter, kx, ky, kw, kh, drawInfoScale);
                } else if(!strcmp(key.name, "zone9")){
                    drawTopLeftCorner(&painter, kx, ky, kw, kh, drawInfoScale);
                } else
                    painter.drawRect(QRectF(kx * drawInfoScale, ky * drawInfoScale, kw * drawInfoScale, kh * drawInfoScale));
            } else if (model == KeyMap::K55 || model == KeyMap::K55PRO)
                painter.drawRect(QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale));
            else if ((model == KeyMap::K70MK2 || model == KeyMap::STRAFE_MK2) && key.friendlyName() == "Logo 2")
                painter.drawRect(QRectF((key.x + drawInfoOffset.x() - key.width / 2.f - 2.f) * drawInfoScale, y * drawInfoScale, (key.width + 4.f) * drawInfoScale, h * drawInfoScale));
            else if (sscanf(key.name, "ctrlwheel%d", &d) == 1){
                // Hardcode (20, 20) here so that key.width and key.height can be used for the hover rectangles
                x = key.x - calculateControlWheelOffset(d + 2) + drawInfoOffset.x() - 20 / 2.f + 2.5f;
                y = key.y - calculateControlWheelOffset(d) + drawInfoOffset.y() - 20 / 2.f + 2.5f;
                w = 20 - 5.f;
                h = 20 - 5.f;

                float bx = x + 2.f;
                float by = y + 2.f;
                float bw = w - 4.f;
                float bh = h - 4.f;

                int angle = 90 - 45 * (d - 1);

                // Create a pie
                QPainterPath p;
                QRectF rect = QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale);
                p.moveTo(rect.center());
                p.arcTo(rect, angle, -45);

                // Create a smaller inner circle
                QPainterPath p2;
                QRectF rect2 = QRectF(bx * drawInfoScale, by * drawInfoScale, bw * drawInfoScale, bh * drawInfoScale);
                p2.moveTo(rect2.center());
                p2.arcTo(rect2, angle, 360);

                // Draw their difference
                painter.drawPath(p-p2);

            } else
                painter.drawEllipse(QRectF(x * drawInfoScale, y * drawInfoScale, w * drawInfoScale, h * drawInfoScale));
        }
    } else {
        // Draw key names (fitted once in ensureKeyCache())
        painter.setBrush(Qt::NoBrush);
        QFont font = painter.font();
        font.setBold(true);
        i = -1;
        for(const Key& key : keyMap){
            i++;
            const KeyRenderInfo& info = _keyCache.at(i);
            if(info.legend.isEmpty())
                continue;
            font.setPixelSize(info.legendPixelSize);
            painter.setFont(font);
            painter.setPen(bindLegendColor(key, false));
            painter.drawText(info.legendRect, LEGEND_FLAGS, info.legend);
        }
    }
}

void KeyWidget::initializeGL()
{
    glClearColor(0.f, 0.f, 0.f, 0.f);
    QOpenGLWidget::initializeGL();
}

void KeyWidget::paintEvent(QPaintEvent* e){
    QOpenGLWidget::paintEvent(e);
}

void KeyWidget::mousePressEvent(QMouseEvent* event){
    event->accept();
    mouseDownMode = (event->modifiers() & Qt::AltModifier) ? SUBTRACT : (event->modifiers() & Qt::ShiftModifier) ? ADD : (event->modifiers() & Qt::ControlModifier) ? TOGGLE : SET;
    // See if the event hit a key
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    mouseDown = event->localPos();
#else
    mouseDown = event->position();
#endif
    QPointF mouseDownScaled = mouseDown / drawInfoScale - drawInfoOffset;
    int i = -1;
    for(const Key& key : keyMap){
        i++;
        if((_rgbMode && !key.hasLed)
                || (!_rgbMode && !key.hasScan))
            continue;
        if(keyContains(key, mouseDownScaled)){
            // Sidelights can't have a color, but they can be toggled
            if(!strcmp(key.name, "lsidel") || !strcmp(key.name, "rsidel")){
                emit sidelightToggled(); // get the kblightwidget to record it
                update();
                break;
            }
            // TODO: Merge with the above
            if(keyMap.model() == KeyMap::M95 && !strcmp(key.name, "back")){
                emit M95LightToggled();
                update();
                break;
            }
            if(isSelectable(key))
                newSelection.setBit(i);
            update();
            break;
        }
    }
}

void KeyWidget::mouseMoveEvent(QMouseEvent* event){
    event->accept();

    if(mouseDownMode == NONE)
        return;

    // Find selection rectangle
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    const QPointF& mouseCurrent = event->localPos();
#else
    const QPointF& mouseCurrent = event->position();
#endif
    QPointF mouseCurrentScaled = mouseCurrent / drawInfoScale - drawInfoOffset;

    QRectF mouseHighlightRectScaled;

    // Clear new selection
    mouseHighlightRect = QRectF(mouseCurrent, mouseDown).normalized();
    mouseHighlightRectScaled = QRectF(mouseCurrentScaled, mouseDown / drawInfoScale - drawInfoOffset).normalized();

    // If the rect is not valid (mouseCurrent == mouseDown, or just a line),
    // the selection will temporarily go away due to intersect not being defined
    if(!mouseHighlightRect.isValid() || !mouseHighlightRectScaled.isValid())
        return;

    newSelection.fill(false);

    // See if the event hit any keys
    int i = -1;
    for(const Key& key: keyMap){
        i++;
        if((_rgbMode && !key.hasLed)
                || (!_rgbMode && !key.hasScan))
            continue;
        // on STRAFE Sidelights and indicators can't be assigned color the way other keys are colored
        if(((keyMap.model() == KeyMap::STRAFE || keyMap.model() == KeyMap::STRAFE_MK2) && (!strcmp(key.name, "lsidel") || !strcmp(key.name, "rsidel")))
                || (keyMap.model() == KeyMap::M95 && !strcmp(key.name, "back"))
                || _indicators.contains(key.name) // FIX: _indicators check fails whenever _indicators is empty because "show animated" is unchecked
                || !isSelectable(key))
            continue;
        if(keyIntersects(key, mouseHighlightRectScaled))
            newSelection.setBit(i);
    }

    update();
}

void KeyWidget::mouseReleaseEvent(QMouseEvent* event){
    event->accept();
    if(mouseDownMode == NONE)
        return;
    // Apply the new selection
    switch(mouseDownMode){
    case SET:
        selection = newSelection;
        break;
    case ADD:
        selection |= newSelection;
        break;
    case SUBTRACT:
        selection &= ~newSelection;
        break;
    case TOGGLE:
        selection ^= newSelection;
        break;
    default:;
    }
    // Clear mousedown state.
    newSelection.fill(false);
    mouseDownMode = NONE;
    mouseHighlightRect = QRectF();
    // Emit signal with the names of the keys
    QStringList selectedNames;
    int i = 0;
    foreach(const QString& key, keyMap.keys()){
        if(selection.testBit(i++))
            selectedNames << key;
    }
    emit selectionChanged(selectedNames);
    update();
}

void KeyWidget::setSelection(const QStringList& keys){
    selection.fill(false);
    QStringList allNames = keyMap.keys();
    QStringList selectedNames;
    foreach(const QString& key, keys){
        int index = allNames.indexOf(key);
        if(index < 0 || selection.testBit(index) || !(_selectableKeys.isEmpty() || _selectableKeys.contains(key)))
            continue;
        selection.setBit(index);
        selectedNames << key;
    }
    newSelection.fill(false);
    mouseDownMode = NONE;
    update();
    emit selectionChanged(selectedNames);
}

void KeyWidget::selectAll(){
    selection.fill(false);
    // Fill the selection with all keys that have an LED/scancode (depending on widget mode)
    int i = 0;
    QStringList selectedNames;
    foreach(const Key& key, keyMap.positions()){
        // Sidelights can't be selected, neither can the back LED for the M95
        if(strcmp(key.name, "lsidel") && strcmp(key.name, "rsidel") && keyMap.model() != KeyMap::M95
           && ((_rgbMode && key.hasLed) || !(_rgbMode && key.hasScan)) && isSelectable(key)){
            selection.setBit(i);
            selectedNames << key.name;
        }
        i++;
    }
    // Clear mousedown state
    newSelection.fill(false);
    mouseDownMode = NONE;
    update();
    emit selectionChanged(selectedNames);
}

void KeyWidget::clearSelection(){
    selection.fill(false);
    newSelection.fill(false);
    mouseDownMode = NONE;
    update();
    emit selectionChanged(QStringList());
}

void KeyWidget::setSelectableKeys(const QSet<QString>& keys){
    _selectableKeys = keys;
    if(keys.isEmpty())
        return;
    // Drop anything that can no longer be selected
    QStringList selectedNames;
    bool changed = false;
    int i = 0;
    for(const Key& key : keyMap){
        if(selection.testBit(i)){
            if(isSelectable(key))
                selectedNames << key.name;
            else {
                selection.clearBit(i);
                changed = true;
            }
        }
        i++;
    }
    if(!changed)
        return;
    update();
    emit selectionChanged(selectedNames);
}

void KeyWidget::setCustomTooltips(const QHash<QString, QString>& tooltips){
    _customTooltips = tooltips;
}

void KeyWidget::setAnimation(const QStringList& keys){
    animation.fill(false);
    QStringList allNames = keyMap.keys();
    foreach(const QString& key, keys){
        // Sidelights can't be selected
        if(!strcmp(key.toLatin1(), "lsidel") || !strcmp(key.toLatin1(), "rsidel") || keyMap.model() == KeyMap::M95)
            continue;
        int index = allNames.indexOf(key);
        if(index >= 0)
            animation.setBit(index);
    }
    update();
}

void KeyWidget::setAnimationToSelection(){
    animation = selection;
    update();
}

void KeyWidget::clearAnimation(){
    animation.fill(false);
    update();
}

QPainterPath KeyWidget::logoPath(const Key* key) const {
    float lx = key->x + drawInfoOffset.x() - key->width / 2.f + 2.f;
    float ly = key->y + drawInfoOffset.y() - key->height / 2.f + 2.f;
    float lw = key->width - 4.f;
    float lh = key->height - 4.f;
    QPainterPath logo;
    logo.moveTo(lx*drawInfoScale,(ly+lh)*drawInfoScale);
    logo.quadTo((lx+2.f)*drawInfoScale,(ly+lh/2.f)*drawInfoScale,lx*drawInfoScale,ly*drawInfoScale);
    logo.quadTo((lx+lw)*drawInfoScale,ly*drawInfoScale,(lx+lw)*drawInfoScale,(ly+lh)*drawInfoScale);
    logo.quadTo((lx+lw/2.f)*drawInfoScale,(ly+lh-4.f)*drawInfoScale,lx*drawInfoScale,(ly+lh)*drawInfoScale);
    return logo;
}

void KeyWidget::drawLogo(const Key* key, QPainter* painter){
    painter->drawPath(logoPath(key));
}

void KeyWidget::drawBottomRightCorner(QPainter* painter, float x, float y, float w, float h, float scale){
    QPointF edgePoints[6] = {
        QPointF( x*scale,           y*scale),
        QPointF((x + w)*scale,      y*scale),
        QPointF((x + w)*scale,     (y + h)*scale),
        QPointF((x - h + w)*scale, (y + h)*scale),
        QPointF((x - h + w)*scale, (y + h - w)*scale),
        QPointF( x*scale,          (y + h - w)*scale),
    };
    painter->drawPolygon(edgePoints, 6);
}

void KeyWidget::drawBottomLeftCorner(QPainter* painter, float x, float y, float w, float h, float scale){
    QPointF edgePoints[6] = {
        QPointF( x*scale,            y*scale),
        QPointF((x + w)*scale,      y*scale),
        QPointF((x + w)*scale,     (y + h - w)*scale),
        QPointF((x + h)*scale,     (y + h - w)*scale),
        QPointF((x + h)*scale,     (y + h)*scale),
        QPointF( x*scale,          (y + h)*scale),
    };
    painter->drawPolygon(edgePoints, 6);
}

void KeyWidget::drawTopRightCorner(QPainter* painter, float x, float y, float w, float h, float scale){
    QPointF edgePoints[6] = {
        QPointF( x*scale,           y*scale),
        QPointF((x + w)*scale,      y*scale),
        QPointF((x + w)*scale,     (y + w)*scale),
        QPointF((x + w - h)*scale, (y + w)*scale),
        QPointF((x + w - h)*scale, (y + h)*scale),
        QPointF( x*scale,          (y + h)*scale),
    };
    painter->drawPolygon(edgePoints, 6);
}

void KeyWidget::drawTopLeftCorner(QPainter* painter, float x, float y, float w, float h, float scale){
    QPointF edgePoints[6] = {
        QPointF( x*scale,           y*scale),
        QPointF((x + w)*scale,      y*scale),
        QPointF((x + w)*scale,     (y + h)*scale),
        QPointF((x + h)*scale,     (y + h)*scale),
        QPointF((x + h)*scale,     (y + w)*scale),
        QPointF( x*scale,          (y + w)*scale),
    };
    painter->drawPolygon(edgePoints, 6);
}

void KeyWidget::drawStrafeSidelights(const Key* key, QPainter* painter, const QColor& kC, const QColor& c, const QColor& bgC){
    float kx = key->x + drawInfoOffset.x() - key->width / 2.f + 1.f;
    float ky = key->y + drawInfoOffset.y() - key->height / 2.f + 1.f;
    float kw = key->width - 2.f;
    float kh = key->height - 2.f;
    int wWidth = width(), wHeight = height();

    QRadialGradient gradient(QPointF(wWidth/2.f, wHeight/2.f), wWidth/2.f);
    gradient.setColorAt(0, c);
    gradient.setColorAt(0.9, c); // bring up intensity
    gradient.setColorAt(1, bgC);
    painter->setBrush(QBrush(gradient));
    painter->setPen(QPen(kC, 1.2)); //QColor(125,125,125)
    painter->drawRect(QRectF(kx * drawInfoScale, ky * drawInfoScale - 12 , kw * drawInfoScale, kh * drawInfoScale+24)); // don't really know why the 12 and 24 make it work here, but they do
    painter->setPen(QPen(QColor(0,0,0,0), 1));

}
