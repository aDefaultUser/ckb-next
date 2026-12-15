#ifndef RGBWIDGET_H
#define RGBWIDGET_H

#include <QBitArray>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QOpenGLWidget>
#include <QPainterPath>
#include <QVector>
#include "keymap.h"
#include "colormap.h"
#include <cmath>
#include <ckbnextconfig.h>
#include <QElapsedTimer>

class KeyWidget : public QOpenGLWidget
{
    Q_OBJECT
public:
    // New key widget. rgbMode = true to display colors, false to display key names
    KeyWidget(QWidget* parent);
    inline bool     rgbMode()                   { return _rgbMode; }
    inline void     rgbMode(bool newRgbMode)    { _rgbMode = newRgbMode; _keyCacheValid = false; update(); }
    // For RGB maps, monochrome = true to covert everything to grayscale
    inline bool     monochrome()                { return _monochrome; }
    inline void     monochrome(bool newMono)    { _monochrome = newMono; update(); }

    // Key map
    const KeyMap&       map() const                         { return keyMap; }
    void                map(const KeyMap& newMap);
    // Key -> color map (must contain exactly the keys in the key map)

    const QColorMap&    colorMap() const                    { return _colorMap; }
    void                colorMap(const QColorMap& newColorMap);
    // Key -> binding map
    typedef QHash<QString, QString> BindMap;
    const BindMap&      bindMap() const                     { return _bindMap; }
    void                bindMap(const BindMap& newBindMap);

    // Set current selection (highlighted in blue)
    void setSelection(const QStringList& keys);
    void selectAll();
    void clearSelection();
    // When not empty, only these keys can be selected
    void setSelectableKeys(const QSet<QString>& keys);
    // Tooltips shown instead of the key name, by key name
    void setCustomTooltips(const QHash<QString, QString>& tooltips);

    // Set animated keys (highlighted in green)
    void setAnimation(const QStringList& keys);
    void setAnimationToSelection();
    void clearAnimation();

    bool hasHeightForWidth() const override { return true; }
    inline float aspectRatio() const {
        return _aspectRatio;
    }
    int heightForWidth(int w) const override {
        return std::round(w / aspectRatio());
    }
    void setDebug(bool debug);

public slots:
    // Sets display colors. Pass an empty map to clear.
    // These will be displayed instead of the regular color map, if supplied.
    void displayColorMap(const ColorMap& newDisplayMap, const QSet<QString>& indicators, quint64 renderInterval);

signals:
    // Emitted when the selection is changed.
    void selectionChanged(QStringList selected);
    void sidelightToggled();
    void M95LightToggled();

private:
    KeyMap keyMap;
    QColorMap _colorMap;
    ColorMap _displayColorMap;
    BindMap _bindMap;
    QSet<QString> _indicators;
    QSet<QString> _selectableKeys;
    QHash<QString, QString> _customTooltips;
    inline bool isSelectable(const Key& key) const { return _selectableKeys.isEmpty() || _selectableKeys.contains(key.name); }

    QBitArray selection;
    QBitArray newSelection;
    QBitArray animation;
    // These should not be scaled so that the rect renders correctly
    QPointF mouseDown;
    QRectF mouseHighlightRect;
    enum {
        NONE,
        SET,
        ADD,
        SUBTRACT,
        TOGGLE,
    } mouseDownMode;
    bool _rgbMode, _monochrome;

    float _aspectRatio;

    QImage _currentOverlay, _currentOverlayScaled;
    QPointF _overlayPos;

    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

    QPointF drawInfoOffset;
    float drawInfoScale;

    // Per-key render data that only depends on the map, scale, mode and global remap.
    // Indexed in keyMap iteration order. Coordinates are in widget pixels.
    struct KeyRenderInfo {
        QPainterPath capPath;   // Keycap outline (iCUE theme), empty if the key has no cap
        QPainterPath ledPath;   // LED shape drawn on top of the cap (logos), usually empty
        QPainterPath glowOuter, glowInner;  // Underglow halos around the lit shape
        bool sidelight;
        QString legend;         // Empty if the key has no legend in the current mode
        QRectF legendRect;
        int legendPixelSize;
    };
    QVector<KeyRenderInfo> _keyCache;
    bool _keyCacheValid;
    qint64 _keyCacheRemapVersion;
    qreal _keyCacheDpr;
    // Pre-rendered keyboard deck (iCUE theme, keyboards without an overlay)
    QImage _deckImage;
    QPointF _deckPos;
    void ensureKeyCache();
    void buildDeckImage();

    void paintClassic(QPainter& painter, const QBitArray& highlight);
    void paintIcueKeyboard(QPainter& painter, const QBitArray& highlight);
    QColor bindLegendColor(const Key& key, bool icue) const;

    // Helper functions for rendering keys
    QPainterPath logoPath(const Key* key) const;
    void drawLogo(const Key* key, QPainter* decPainter);
    void drawBottomRightCorner(QPainter* painter, float x, float y, float w, float h, float scale);
    void drawBottomLeftCorner(QPainter* painter, float x, float y, float w, float h, float scale);
    void drawTopRightCorner(QPainter* painter, float x, float y, float w, float h, float scale);
    void drawTopLeftCorner(QPainter* painter, float x, float y, float w, float h, float scale);
    void drawStrafeSidelights(const Key* key, QPainter* painter, const QColor& kC, const QColor& c, const QColor& bgC);
    void paintGL() override;
    void initializeGL() override;
    void calculateDrawInfo(const QSize& size);
    void resizeEvent(QResizeEvent* event) override {
        calculateDrawInfo(event->size());
        QOpenGLWidget::resizeEvent(event);
    }
    bool event(QEvent* e) override;
    void changeEvent(QEvent* e) override;
    bool _debug;
#ifdef FPS_COUNTER
    QElapsedTimer glFpsTimer;
    double kbLoopElapsed;
#endif
#ifndef NDEBUG
    QHash<const char*, QRectF> hitboxes;
#endif
};

#endif // RGBWIDGET_H
