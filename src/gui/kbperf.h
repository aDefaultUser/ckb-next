#ifndef KBPERF_H
#define KBPERF_H
#include <QFile>
#include <QMap>
#include <QPoint>
#include <QSet>
#include "ckbsettings.h"
#include "keymap.h"
#include "media.h"
#include "batterysystemtrayicon.h"

class KbMode;
class KbBind;
class KbLight;

// DPI/performance settings. Also stores indicator colors. Created as part of KbMode.

class KbPerf : public QObject
{
    Q_OBJECT
public:
    // New setup with default settings
    explicit KbPerf(KbMode* parent);
    // Copy a setup
    KbPerf(KbMode* parent, const KbPerf& other);
    const KbPerf& operator= (const KbPerf& rhs);

    // Load and save from stored settings
    void        load(CkbSettingsBase& settings);
    void        save(CkbSettingsBase& settings);
    inline bool needsSave() const { return _needsSave; }

    // Mouse lift height
    enum height {
        LOW = 1,
        LOWMED,
        MEDIUM,
        MEDHIGH,
        HIGH
    };
    inline height   liftHeight() const              { return _liftHeight; }
    void            liftHeight(height newHeight);

    // Mouse angle snap
    inline bool angleSnap() const { return _angleSnap; }
    void        angleSnap(bool newAngleSnap);

    // Magnetic switch settings. Distances are in tenths of a mm.
    enum RapidTriggerMode {
        RT_OFF,
        RT_STANDARD,
        RT_CONTINUOUS
    };
    const static int ACTUATION_MIN = 1, ACTUATION_MAX = 40, ACTUATION_DEFAULT = 20;
    const static int RT_SENSITIVITY_MIN = 1, RT_SENSITIVITY_MAX = 10;
    struct KeyActuation {
        int point = ACTUATION_DEFAULT;
        RapidTriggerMode rtMode = RT_OFF;
        int rtPress = RT_SENSITIVITY_MIN;
        int rtRelease = RT_SENSITIVITY_MIN;
        inline bool operator==(const KeyActuation& rhs) const {
            return point == rhs.point && rtMode == rhs.rtMode && rtPress == rhs.rtPress && rtRelease == rhs.rtRelease;
        }
        inline bool operator!=(const KeyActuation& rhs) const { return !(*this == rhs); }
    };
    // Keys of map that have magnetic switches
    static QSet<QString> magneticKeys(const KeyMap& map);

    // Mode-wide baseline, used for every magnetic key without its own setting
    inline int              actuationPoint() const      { return _actuationPoint; }
    void                    actuationPoint(int tenths);
    inline RapidTriggerMode rapidTriggerMode() const    { return _rapidTriggerMode; }
    void                    rapidTriggerMode(RapidTriggerMode newMode);
    inline int              rapidTriggerPress() const   { return _rapidTriggerPress; }
    void                    rapidTriggerPress(int tenths);
    inline int              rapidTriggerRelease() const { return _rapidTriggerRelease; }
    void                    rapidTriggerRelease(int tenths);
    KeyActuation            baselineActuation() const;
    // Whether the baseline was set. Until then it only applies to keys that have their own setting.
    inline bool             actuationBaselineConfigured() const { return _actuationBaselineConfigured; }
    // Whether the GUI keeps press and release sensitivity equal
    inline bool             rapidTriggerLinked() const  { return _rapidTriggerLinked; }
    void                    rapidTriggerLinked(bool linked);
    // Whether the user has changed any magnetic switch setting. Until then the device keeps its own settings.
    inline bool             actuationConfigured() const { return _actuationConfigured; }

    // Per-key settings. A key without its own setting uses the baseline.
    KeyActuation    keyActuation(const QString& key) const;
    inline bool     hasKeyActuation(const QString& key) const { return _keyActuation.contains(key); }
    // Each setter only changes its own fields, so keys with different settings keep the rest
    void            setKeysActuationPoint(const QStringList& keys, int tenths);
    void            setKeysRapidTriggerMode(const QStringList& keys, RapidTriggerMode mode);
    void            setKeysRapidTriggerPress(const QStringList& keys, int tenths);
    void            setKeysRapidTriggerRelease(const QStringList& keys, int tenths);
    void            setKeysRapidTriggerSensitivity(const QStringList& keys, int press, int release);
    void            setKeysActuation(const QStringList& keys, const KeyActuation& value);
    // Sets each key's release sensitivity to its own press sensitivity
    void            linkKeysReleaseToPress(const QStringList& keys);
    // Sets keys to the device defaults. They are still sent, so the device drops any earlier setting.
    void            resetKeysActuation(const QStringList& keys);
    // Copies the baseline and every per-key setting, leaving all other settings alone
    void            copyActuationFrom(const KbPerf& other);

    // Stored DPI settings (X/Y)
    const static int DPI_COUNT = 6, SNIPER = 0;
    const static int DPI_MIN = 100;

    // Functions for acessing the DPI table.
    inline QPoint   dpi(int index) const                    { if(index < 0 || index >= DPI_COUNT) return QPoint(); return QPoint(dpiX[index], dpiY[index]); }
    void            dpi(int index, const QPoint& newValue);
    inline QPoint   sniperDpi() const                       { return dpi(SNIPER); }
    inline void     sniperDpi(const QPoint& newValue)       { dpi(SNIPER, newValue); }
    // Set both X and Y
    inline void     dpi(int index, int newValue)    { dpi(index, QPoint(newValue, newValue)); }
    inline void     sniperDpi(int newValue)         { sniperDpi(QPoint(newValue, newValue)); }
   
    // The following modify the base DPI by setting the index into the DPI
    // table. If any DPIs are on the stack, the stack will be cleared and the
    // DPI corresponding to the new index will be made active.
    inline int      baseDpiIdx() const                       { return dpiBaseIdx; }
    void            baseDpiIdx(int newIdx);
    void            dpiUp();
    void            dpiDown();
    void            dpiCycleUp();
    void            dpiCycleDown();
    // DPI stages enabled (default all). Disabled stages will be bypassed when invoking dpiUp/dpiDown (but not any other functions).
    inline bool     dpiEnabled(int index) const             { return dpiOn[index]; }
    inline void     dpiEnabled(int index, bool newEnabled)  { if(index <= 0) return; dpiOn[index] = newEnabled; _needsUpdate = _needsSave = true; }

    // Push/pop a DPI state onto the DPI stack. Used for sniper and custom DPIs,
    // which are only active while a key is held.
    quint64         pushDpi(const QPoint& newDpi, bool sniper);
    inline quint64  pushDpi(int newDpi, bool sniper)        { return pushDpi(QPoint(newDpi, newDpi), sniper); }
    inline quint64  pushSniper()                            { return pushDpi(sniperDpi(), true); }
    void            popDpi(quint64 pushIdx);

    // Indicator opacity [0, 1]
    inline float    iOpacity() const                            { return _iOpacity; }
    inline void     iOpacity(float newIOpacity)                 { _iOpacity = newIOpacity; _needsSave = true; }
    // DPI indicator colors
    inline bool     dpiIndicator() const                        { return _dpiIndicator; }
    inline void     dpiIndicator(bool newDpiIndicator)          { _dpiIndicator = newDpiIndicator; _needsSave = true; }
    const static int OTHER = DPI_COUNT;     // valid only with dpiColor
    inline QColor   dpiColor(int index) const                   { return dpiClr[index]; }
    inline void     dpiColor(int index, const QColor& newColor) { dpiClr[index] = newColor; _needsUpdate = _needsSave = true; }
    // KB indicator colors
    enum indicator {
        // Hardware
        NUM,
        CAPS,
        SCROLL, HW_IMAX = SCROLL,
        // Software
        MODE,
        MACRO,
        LIGHT,
        LOCK,
        MUTE
    };
    // Hardware indicator state
    enum i_hw {
        NONE = -1,  // For non-hardware indicators
        NORMAL,
        ON,
        OFF
    };
    const static int I_COUNT = (int)MUTE + 1, HW_I_COUNT = (int)HW_IMAX + 1;
    // Indicator color and settings. For MUTE, color1 = on, color2 = off, color3 = don't know. For LIGHT, color1 = 33%, color2 = 67%, color3 = 100%.
    // For all others, color1 = on, color2 = off, color3 unused
    void getIndicator(indicator index, QColor& color1, QColor& color2, QColor& color3, bool& software_enable, i_hw& hardware_enable);
    void setIndicator(indicator index, const QColor& color1, const QColor& color2, const QColor& color3 = QColor(), bool software_enable = true, i_hw hardware_enable = NORMAL);

    // Copies indicator colors, opacity and the mute device, leaving all other settings alone
    void copyIndicatorsFrom(const KbPerf& other);

    muteDevice getMuteDevice();
    void setMuteDevice(const muteDevice muteDev);

    // Updates settings to the driver. Write "mode %d" first. Disable saveCustomDpi when writing a hardware profile or other permanent storage.
    // By default, nothing will be written unless the settings have changed. Use force = true or call setNeedsUpdate() to override.
    void        update(QFile& cmd, int notifyNumber, bool force, bool saveCustomDpi);
    inline void setNeedsUpdate()        { _needsUpdate = true; }

    // Get indicator status to send to KbLight
    void applyIndicators(int modeIndex, const bool indicatorState[HW_I_COUNT]);
    int getDpiIdx();

signals:
    void didLoad();
    void settingsUpdated();
    void dpiChanged(int index);

    public slots:
        void setBattery(uint battery, BatteryStatus charging);
private:
    // Related objects
    inline KbMode*  modeParent() const { return (KbMode*)parent(); }
    KbBind*         bind() const;
    KbLight*        light() const;

    // Send indicator state to KbLight, taking current opacity into account
    void lightIndicator(const char* name, QRgb rgba);

    // DPI
    int dpiX[DPI_COUNT];
    int dpiY[DPI_COUNT];
    // dpiCurX and dpiCurY store the current active DPI.
    int dpiCurX, dpiCurY;

    // dpiCurIdx stores the index of the current "base" DPI, which is the DPI
    // used when the stack is empty.
    int dpiBaseIdx;
    QColor dpiClr[DPI_COUNT + 1];
    bool dpiOn[DPI_COUNT];

    // Current DPI "stack." The value corresponding to the largest key is the
    // active DPI. If this is empty, we use the base DPI.
    QMap<quint64, QPoint> pushedDpis;
    uint runningPushIdx;

    // Update the active DPI.
    void _curDpi(const QPoint& newDpi);

    // Indicators
    float _iOpacity;
    QColor iColor[I_COUNT][2];
    QColor light100Color, muteNAColor;
    bool iEnable[I_COUNT];
    muteDevice iMuteDev;
    i_hw hwIType[HW_I_COUNT];
    bool _dpiIndicator;
    uint batteryLevel;
    BatteryStatus batteryCharging;

    // Mouse settings
    height _liftHeight;
    bool _angleSnap;
    // Magnetic switch settings
    int _actuationPoint;
    RapidTriggerMode _rapidTriggerMode;
    int _rapidTriggerPress, _rapidTriggerRelease;
    bool _rapidTriggerLinked;
    bool _actuationBaselineConfigured;
    QHash<QString, KeyActuation> _keyActuation;
    bool _actuationConfigured;
    // Applies edit to each key's current setting and stores the result as that key's own setting
    template<typename Edit> void editKeys(const QStringList& keys, Edit edit);
    void baselineChanged();
    void writeActuation(QFile& cmd);
    // Misc
    bool _needsUpdate, _needsSave;
    // Helper to tell if the active DPI is a sniper one or not
    bool _sniper;
};

#endif // KBPERF_H
