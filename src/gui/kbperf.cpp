#include "kbperf.h"
#include "kbmode.h"
#include "kb.h"
#include "media.h"
#include <algorithm>
#include <cmath>
#include <typeinfo>

#if QT_VERSION >= QT_VERSION_CHECK(5, 2, 0)
#define map_last(map) ((map).last())
#else
#define map_last(map) ((map).value((map).keys().last()))
#endif

// Takes its bounds by value, so the static const members don't need out-of-line definitions
static inline int clampTenths(int value, int min, int max){
    return value < min ? min : (value > max ? max : value);
}

// Parses a stored distance, returning fallback if it isn't a number in [min, max]
static int validTenths(const QString& str, int min, int max, int fallback){
    bool ok = false;
    const int value = str.toInt(&ok);
    return (ok && value >= min && value <= max) ? value : fallback;
}

static KbPerf::RapidTriggerMode validRapidTriggerMode(const QString& str){
    return (KbPerf::RapidTriggerMode)validTenths(str, KbPerf::RT_OFF, KbPerf::RT_CONTINUOUS, KbPerf::RT_OFF);
}

KbPerf::KbPerf(KbMode* parent) :
    QObject(parent), runningPushIdx(1),
    _iOpacity(1.f), _dpiIndicator(true), _liftHeight(MEDIUM), _angleSnap(false),
    _actuationPoint(ACTUATION_DEFAULT), _rapidTriggerMode(RT_OFF),
    _rapidTriggerPress(RT_SENSITIVITY_MIN), _rapidTriggerRelease(RT_SENSITIVITY_MIN), _rapidTriggerLinked(true),
    _actuationBaselineConfigured(false), _actuationConfigured(false),
    _needsUpdate(true), _needsSave(true) {
    // Default DPI settings
    dpiX[0] = dpiY[0] = 400;
    dpiX[1] = dpiY[1] = 450;
    dpiX[2] = dpiY[2] = 800;
    dpiX[3] = dpiY[3] = 1500;
    dpiX[4] = dpiY[4] = 3000;
    dpiX[5] = dpiY[5] = 6000;
    dpiClr[0] = QColor(255, 0, 0);
    dpiClr[1] = QColor(255, 192, 0);
    dpiClr[2] = QColor(255, 255, 0);
    dpiClr[3] = QColor(0, 255, 0);
    dpiClr[4] = QColor(0, 255, 255);
    dpiClr[5] = QColor(255, 255, 255);
    dpiClr[6] = QColor(192, 192, 192);
    for(int i = 0; i < DPI_COUNT; i++)
        dpiOn[i] = true;
    dpiBaseIdx = 3;
    dpiCurX = dpiX[dpiBaseIdx];
    dpiCurY = dpiY[dpiBaseIdx];
    // Default indicators
    iColor[NUM][0] = iColor[CAPS][0] = iColor[SCROLL][0] = QColor(0, 255, 0);   // Lock lights: on = green, off = black
    iColor[NUM][1] = iColor[CAPS][1] = iColor[SCROLL][1] = QColor(0, 0, 0);
    iColor[MACRO][0] = QColor(255, 0, 0);                                       // Macro: on = red, off = black
    iColor[LOCK][0] = QColor(255, 255, 255);                                    // Win lock: on = white, off = black
    iColor[MODE][0] = iColor[MUTE][0] = QColor(255, 255, 255, 0);               // Mode, mute: on = transparent, off = black
    iColor[MODE][1] = iColor[MACRO][1] = iColor[LOCK][1] = iColor[MUTE][1] = muteNAColor = QColor(0, 0, 0);
    iColor[LIGHT][0] = QColor(255, 0, 0);       // Brightness: red, yellow, white
    iColor[LIGHT][1] = QColor(255, 255, 0);
    light100Color = QColor(255, 255, 255);
    for(int i = 0; i < HW_I_COUNT; i++){
        // Set all lock lights to HW mode
        iEnable[i] = false;
        hwIType[i] = NORMAL;
    }
    for(int i = HW_I_COUNT; i < I_COUNT; i++){
        // Turn all other indicators on
        iEnable[i] = true;
    }
    iMuteDev = SINK;
    batteryLevel = 0;
    batteryCharging = BATT_STATUS_UNKNOWN;
}

KbPerf::KbPerf(KbMode* parent, const KbPerf& other) :
    QObject(parent), dpiCurX(other.dpiCurX), dpiCurY(other.dpiCurY), dpiBaseIdx(other.dpiBaseIdx), runningPushIdx(1),
    _iOpacity(other._iOpacity), light100Color(other.light100Color), muteNAColor(other.muteNAColor), _dpiIndicator(other._dpiIndicator),
    _liftHeight(other._liftHeight), _angleSnap(other._angleSnap),
    _actuationPoint(other._actuationPoint), _rapidTriggerMode(other._rapidTriggerMode),
    _rapidTriggerPress(other._rapidTriggerPress), _rapidTriggerRelease(other._rapidTriggerRelease), _rapidTriggerLinked(other._rapidTriggerLinked),
    _actuationBaselineConfigured(other._actuationBaselineConfigured), _keyActuation(other._keyActuation),
    _actuationConfigured(other._actuationConfigured),
    _needsUpdate(true), _needsSave(true) {
    memcpy(dpiX, other.dpiX, sizeof(dpiX));
    memcpy(dpiY, other.dpiY, sizeof(dpiY));
    for(int i = 0; i < DPI_COUNT + 1; i++)
        dpiClr[i] = other.dpiClr[i];
    memcpy(dpiOn, other.dpiOn, sizeof(dpiOn));
    iMuteDev = other.iMuteDev;
    for(int i = 0; i < I_COUNT; i++){
        iColor[i][0] = other.iColor[i][0];
        iColor[i][1] = other.iColor[i][1];
    }
    memcpy(iEnable, other.iEnable, sizeof(iEnable));
    memcpy(hwIType, other.hwIType, sizeof(hwIType));
    // Don't copy pushed DPI states. If the other mode has any, restore the original DPI
    _curDpi(dpi(dpiBaseIdx));
}

const KbPerf& KbPerf::operator= (const KbPerf& other){
    dpiCurX = other.dpiCurX; dpiCurY = other.dpiCurY; dpiBaseIdx = other.dpiBaseIdx; runningPushIdx = 1;
    _iOpacity = other._iOpacity; light100Color = other.light100Color; muteNAColor = other.muteNAColor; _dpiIndicator = other._dpiIndicator;
    _liftHeight = other._liftHeight; _angleSnap = other._angleSnap;
    _actuationPoint = other._actuationPoint; _rapidTriggerMode = other._rapidTriggerMode;
    _rapidTriggerPress = other._rapidTriggerPress; _rapidTriggerRelease = other._rapidTriggerRelease; _rapidTriggerLinked = other._rapidTriggerLinked;
    _actuationBaselineConfigured = other._actuationBaselineConfigured; _keyActuation = other._keyActuation;
    _actuationConfigured = other._actuationConfigured;
    _needsUpdate = true; _needsSave = true;
    memcpy(dpiX, other.dpiX, sizeof(dpiX));
    memcpy(dpiY, other.dpiY, sizeof(dpiY));
    for(int i = 0; i < DPI_COUNT + 1; i++)
        dpiClr[i] = other.dpiClr[i];
    memcpy(dpiOn, other.dpiOn, sizeof(dpiOn));
    iMuteDev = other.iMuteDev;
    for(int i = 0; i < I_COUNT; i++){
        iColor[i][0] = other.iColor[i][0];
        iColor[i][1] = other.iColor[i][1];
    }
    memcpy(iEnable, other.iEnable, sizeof(iEnable));
    memcpy(hwIType, other.hwIType, sizeof(hwIType));
    // Don't copy pushed DPI states. If the other mode has any, restore the original DPI
    _curDpi(dpi(dpiBaseIdx));
    return other;
}

KbBind* KbPerf::bind() const {
    return modeParent()->bind();
}

KbLight* KbPerf::light() const {
    return modeParent()->light();
}

void KbPerf::load(CkbSettingsBase& settings){
    pushedDpis.clear();
    runningPushIdx = 1;
    _needsSave = false;
    bool readIndicators = true;
    if(typeid(settings) == typeid(CkbSettings) && !settings.containsGroup("Performance/Indicators")){
        // Read old indicator settings from the lighting group, if present
        // (ckb <= v0.2.0)
        SGroup group(settings, "Lighting");
        if(settings.contains("InactiveIndicators")){
            bool inOk = false;
            int inactive = settings.value("InactiveIndicators").toInt(&inOk);
            if(!inOk || inactive > 2)
                inactive = 2;
            if(inactive == 1)
                _iOpacity = 0.75f;
            else if(inactive == 0)
                _iOpacity = 0.5f;
            else if(inactive < 0){
                // Indicators disabled
                iEnable[MODE] = iEnable[MACRO] = iEnable[LIGHT] = iEnable[LOCK]  = iEnable[MUTE] = false;
            }
            bool showMute = (settings.value("ShowMute").toInt(&inOk) != 0);
            if(inOk && !showMute)
                iEnable[MUTE] = false;
            readIndicators = false;
        }
    }
    SGroup group(settings, "Performance");

    QString s_muteDev = settings.value("MuteDevice", "sink").toString();
    iMuteDev = (s_muteDev == "source") ? SOURCE : SINK;

    // Read DPI settings
    {
        SGroup subGroup(settings, "DPI");
        for(int i = 0; i < DPI_COUNT; i++){
            QString iStr = QString::number(i);
            QPoint value = settings.value(iStr).toPoint();
            if(value.isNull())
                continue;
            dpiX[i] = value.x(); dpiY[i] = value.y();
            QColor color = settings.value(iStr + "RGB").toString();
            if(color.isValid())
                dpiClr[i] = color;
            if(i != 0)
                dpiOn[i] = !settings.value(iStr + "Disabled").toBool();
        }

        // Due to a bug in CKB_NEXT_PROFILE_VER == 1, the group was ended too early.
        // End it again early on purpose in order to import those profiles properly

        // Because these are references, the check is done to avoid an exception
        bool restartDpiGroup = false;
        if(typeid(settings) == typeid(CkbExternalSettings)){
            CkbExternalSettings& ext = dynamic_cast<CkbExternalSettings&>(settings);
            if(ext.profileVer() == 1){
                settings.endGroup();
                restartDpiGroup = true;
            }
        }
        QColor color = settings.value("6RGB").toString();
        if(color.isValid())
            dpiClr[OTHER] = color;
        if (settings.contains("CurIdx")) {
            dpiBaseIdx = settings.value("CurIdx").toInt();
        } else {
            // If there isn't a setting for current DPI stage, pick the first
            // enabled one. Failing that just pick stage 1.
            dpiBaseIdx = 1;
            for (int i = 1; i < DPI_COUNT; i++) {
                if (dpiOn[i]) {
                    dpiBaseIdx = i;
                    break;
                }
            }
        }
        if(restartDpiGroup)
            settings.beginGroup("DPI");
        _curDpi(dpi(dpiBaseIdx));
    }
    // Read misc. mouse settings
    _liftHeight = (height)settings.value("LiftHeight").toInt();
    if(_liftHeight < LOW || _liftHeight > HIGH)
        _liftHeight = MEDIUM;
    _angleSnap = settings.value("AngleSnap").toBool();
    // Read magnetic switch settings, falling back to defaults for anything out of range
    {
        SGroup subGroup(settings, "Actuation");
        _actuationPoint = validTenths(settings.value("Point").toString(), ACTUATION_MIN, ACTUATION_MAX, ACTUATION_DEFAULT);
        _rapidTriggerMode = validRapidTriggerMode(settings.value("RapidTriggerMode").toString());
        _rapidTriggerPress = validTenths(settings.value("RapidTriggerPress").toString(), RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX, RT_SENSITIVITY_MIN);
        _rapidTriggerRelease = validTenths(settings.value("RapidTriggerRelease").toString(), RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX, RT_SENSITIVITY_MIN);
        _rapidTriggerLinked = settings.value("RapidTriggerLinked", true).toBool();
        const bool configured = settings.value("Configured", false).toBool();
        // Before per-key settings, Configured meant the baseline applied to the whole board
        _actuationBaselineConfigured = settings.value("BaselineConfigured", configured).toBool();
        // Keep every well-formed entry, even for keys missing from the current layout, so that
        // switching layouts back and forth doesn't lose them
        _keyActuation.clear();
        {
            SGroup keysGroup(settings, "Keys");
            for(const QString& key : settings.childKeys()){
                // A comma separated string may come back as a list, depending on the settings format
                const QStringList fields = settings.value(key).toStringList().join(',').split(',');
                if(fields.count() != 4)
                    continue;
                KeyActuation value;
                value.point = validTenths(fields[0], ACTUATION_MIN, ACTUATION_MAX, -1);
                value.rtMode = validRapidTriggerMode(fields[1]);
                value.rtPress = validTenths(fields[2], RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX, -1);
                value.rtRelease = validTenths(fields[3], RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX, -1);
                if(value.point < 0 || value.rtPress < 0 || value.rtRelease < 0 || fields[1] != QString::number(value.rtMode))
                    continue;
                _keyActuation.insert(key, value);
            }
        }
        _actuationConfigured = configured || _actuationBaselineConfigured || !_keyActuation.isEmpty();
    }
    if(typeid(settings) == typeid(CkbSettings) && settings.contains("NoIndicator")){
        // ckb <= v0.2.0
        _dpiIndicator = !settings.value("NoIndicator").toBool();
    } else {
        _dpiIndicator = settings.value("Indicators/DPI", true).toBool();
    }
    // Read indicator settings
    if(readIndicators){
        SGroup subGroup(settings, "Indicators");
        _iOpacity = settings.value("Opacity", 100).toInt() / 100.f;
        for(int i = 0; i < I_COUNT; i++){
            SGroup subGroup_(settings, QString::number(i));
            QColor color = settings.value("RGB0").toString();
            if(color.isValid())
                iColor[i][0] = color;
            color = settings.value("RGB1").toString();
            if(color.isValid())
                iColor[i][1] = color;
            if(i == LIGHT){
                color = settings.value("RGB2").toString();
                if(color.isValid())
                    light100Color = color;
            } else if(i == MUTE){
                color = settings.value("RGB2").toString();
                if(color.isValid())
                    muteNAColor = color;
            }
            if(i <= HW_IMAX){
                iEnable[i] = settings.value("Enable", false).toBool();
                hwIType[i] = (i_hw)settings.value("Hardware", (int)NORMAL).toInt();
            } else {
                iEnable[i] = settings.value("Enable", true).toBool();
            }
        }
    }
    emit didLoad();
}

void KbPerf::save(CkbSettingsBase& settings){
    if(typeid(settings) == typeid(CkbSettings))
        _needsSave = false;
    SGroup group(settings, "Performance");
    settings.setValue("MuteDevice", (iMuteDev == SOURCE) ? "source" : "sink");
    {
        SGroup subGroup(settings, "DPI");
        for(int i = 0; i < DPI_COUNT; i++){
            QString iStr = QString::number(i);
            settings.setValue(iStr, QPoint(dpiX[i], dpiY[i]));
            settings.setValue(iStr + "RGB", dpiClr[i].name(QColor::HexArgb));
            if(i != 0)
                settings.setValue(iStr + "Disabled", !dpiOn[i]);
        }
        settings.setValue("6RGB", dpiClr[OTHER].name(QColor::HexArgb));
        // Ignore pushed modes when saving current DPI.
        settings.setValue("CurIdx", dpiBaseIdx);
    }
    settings.setValue("LiftHeight", _liftHeight);
    settings.setValue("AngleSnap", _angleSnap);
    {
        SGroup subGroup(settings, "Actuation");
        settings.setValue("Point", _actuationPoint);
        settings.setValue("RapidTriggerMode", (int)_rapidTriggerMode);
        settings.setValue("RapidTriggerPress", _rapidTriggerPress);
        settings.setValue("RapidTriggerRelease", _rapidTriggerRelease);
        settings.setValue("RapidTriggerLinked", _rapidTriggerLinked);
        settings.setValue("BaselineConfigured", _actuationBaselineConfigured);
        settings.setValue("Configured", _actuationConfigured);
        // Start from an empty group so that keys without their own setting don't keep an old one
        settings.remove("Keys");
        SGroup keysGroup(settings, "Keys");
        for(auto i = _keyActuation.constBegin(); i != _keyActuation.constEnd(); ++i){
            const KeyActuation& value = i.value();
            settings.setValue(i.key(), QString("%1,%2,%3,%4").arg(value.point).arg((int)value.rtMode).arg(value.rtPress).arg(value.rtRelease));
        }
    }
    {
        SGroup subGroup(settings, "Indicators");
        settings.setValue("DPI", _dpiIndicator);
        for(int i = 0; i < I_COUNT; i++){
            SGroup subGroup_(settings, QString::number(i));
            settings.setValue("RGB0", iColor[i][0].name(QColor::HexArgb));
            settings.setValue("RGB1", iColor[i][1].name(QColor::HexArgb));
            if(i == LIGHT)
                settings.setValue("RGB2", light100Color.name(QColor::HexArgb));
            else if(i == MUTE)
                settings.setValue("RGB2", muteNAColor.name(QColor::HexArgb));
            settings.setValue("Enable", iEnable[i]);
            if(i <= HW_IMAX)
                settings.setValue("Hardware", (int)hwIType[i]);
        }
    }
}

QSet<QString> KbPerf::magneticKeys(const KeyMap& map){
    // Every magnetic key on any layout. Esc, the arrows, the navigation cluster, the F row,
    // Game Mode, Media and the dial use regular switches.
    static const char* const names[] = {
        "a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l", "m",
        "n", "o", "p", "q", "r", "s", "t", "u", "v", "w", "x", "y", "z",
        "1", "2", "3", "4", "5", "6", "7", "8", "9", "0",
        "enter", "bspace", "tab", "space", "minus", "equal", "lbrace", "rbrace",
        "colon", "quote", "grave", "comma", "dot", "slash", "caps", "rmenu",
        "lctrl", "lshift", "lalt", "lwin", "rctrl", "rshift", "fn",
        // Layout specific
        "bslash", "hash", "bslash_iso", "ralt", "ro",
    };
    QSet<QString> keys;
    for(const char* name : names){
        if(map.contains(name))
            keys.insert(name);
    }
    return keys;
}

KbPerf::KeyActuation KbPerf::baselineActuation() const {
    KeyActuation value;
    value.point = _actuationPoint;
    value.rtMode = _rapidTriggerMode;
    value.rtPress = _rapidTriggerPress;
    value.rtRelease = _rapidTriggerRelease;
    return value;
}

KbPerf::KeyActuation KbPerf::keyActuation(const QString& key) const {
    return _keyActuation.value(key, baselineActuation());
}

template<typename Edit>
void KbPerf::editKeys(const QStringList& keys, Edit edit){
    bool changed = false;
    for(const QString& key : keys){
        if(key.isEmpty())
            continue;
        KeyActuation value = keyActuation(key);
        edit(value);
        // Store the value even when it matches the baseline, so that the key is sent from now on
        auto existing = _keyActuation.find(key);
        if(existing != _keyActuation.end() && *existing == value)
            continue;
        _keyActuation.insert(key, value);
        changed = true;
    }
    if(!changed)
        return;
    _actuationConfigured = true;
    _needsUpdate = _needsSave = true;
}

void KbPerf::setKeysActuationPoint(const QStringList& keys, int tenths){
    tenths = clampTenths(tenths, ACTUATION_MIN, ACTUATION_MAX);
    editKeys(keys, [tenths](KeyActuation& value){ value.point = tenths; });
}

void KbPerf::setKeysRapidTriggerMode(const QStringList& keys, RapidTriggerMode mode){
    if(mode < RT_OFF || mode > RT_CONTINUOUS)
        return;
    editKeys(keys, [mode](KeyActuation& value){ value.rtMode = mode; });
}

void KbPerf::setKeysRapidTriggerPress(const QStringList& keys, int tenths){
    tenths = clampTenths(tenths, RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX);
    editKeys(keys, [tenths](KeyActuation& value){ value.rtPress = tenths; });
}

void KbPerf::setKeysRapidTriggerRelease(const QStringList& keys, int tenths){
    tenths = clampTenths(tenths, RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX);
    editKeys(keys, [tenths](KeyActuation& value){ value.rtRelease = tenths; });
}

void KbPerf::setKeysRapidTriggerSensitivity(const QStringList& keys, int press, int release){
    press = clampTenths(press, RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX);
    release = clampTenths(release, RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX);
    editKeys(keys, [press, release](KeyActuation& value){
        value.rtPress = press;
        value.rtRelease = release;
    });
}

void KbPerf::setKeysActuation(const QStringList& keys, const KeyActuation& newValue){
    KeyActuation valid;
    valid.point = clampTenths(newValue.point, ACTUATION_MIN, ACTUATION_MAX);
    valid.rtMode = (newValue.rtMode >= RT_OFF && newValue.rtMode <= RT_CONTINUOUS) ? newValue.rtMode : RT_OFF;
    valid.rtPress = clampTenths(newValue.rtPress, RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX);
    valid.rtRelease = clampTenths(newValue.rtRelease, RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX);
    editKeys(keys, [&valid](KeyActuation& value){ value = valid; });
}

void KbPerf::linkKeysReleaseToPress(const QStringList& keys){
    // Keys that are already linked are left alone, so that unconfigured keys stay unconfigured
    QStringList unlinked;
    for(const QString& key : keys){
        const KeyActuation value = keyActuation(key);
        if(value.rtRelease != value.rtPress)
            unlinked << key;
    }
    editKeys(unlinked, [](KeyActuation& value){ value.rtRelease = value.rtPress; });
}

void KbPerf::resetKeysActuation(const QStringList& keys){
    // Kept as an explicit setting rather than dropped, because a key that is no longer sent
    // would keep whatever the daemon last applied to it
    setKeysActuation(keys, KeyActuation());
}

void KbPerf::baselineChanged(){
    _actuationBaselineConfigured = _actuationConfigured = true;
    _needsUpdate = _needsSave = true;
}

void KbPerf::actuationPoint(int tenths){
    tenths = clampTenths(tenths, ACTUATION_MIN, ACTUATION_MAX);
    if(tenths == _actuationPoint && _actuationBaselineConfigured)
        return;
    _actuationPoint = tenths;
    baselineChanged();
}

void KbPerf::rapidTriggerMode(RapidTriggerMode newMode){
    if(newMode < RT_OFF || newMode > RT_CONTINUOUS || (newMode == _rapidTriggerMode && _actuationBaselineConfigured))
        return;
    _rapidTriggerMode = newMode;
    baselineChanged();
}

void KbPerf::rapidTriggerPress(int tenths){
    tenths = clampTenths(tenths, RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX);
    if(tenths == _rapidTriggerPress && _actuationBaselineConfigured)
        return;
    _rapidTriggerPress = tenths;
    baselineChanged();
}

void KbPerf::rapidTriggerRelease(int tenths){
    tenths = clampTenths(tenths, RT_SENSITIVITY_MIN, RT_SENSITIVITY_MAX);
    if(tenths == _rapidTriggerRelease && _actuationBaselineConfigured)
        return;
    _rapidTriggerRelease = tenths;
    baselineChanged();
}

void KbPerf::rapidTriggerLinked(bool linked){
    if(linked == _rapidTriggerLinked)
        return;
    // Only affects the GUI, so there's nothing to send to the daemon
    _rapidTriggerLinked = linked;
    _needsSave = true;
}

void KbPerf::copyActuationFrom(const KbPerf& other){
    _actuationPoint = other._actuationPoint;
    _rapidTriggerMode = other._rapidTriggerMode;
    _rapidTriggerPress = other._rapidTriggerPress;
    _rapidTriggerRelease = other._rapidTriggerRelease;
    _rapidTriggerLinked = other._rapidTriggerLinked;
    _actuationBaselineConfigured = other._actuationBaselineConfigured;
    _keyActuation = other._keyActuation;
    _actuationConfigured = other._actuationConfigured;
    _needsUpdate = _needsSave = true;
}

void KbPerf::dpi(int index, const QPoint& newValue){
    if(index < 0 || index >= DPI_COUNT)
        return;
    dpiX[index] = newValue.x();
    dpiY[index] = newValue.y();
    // Update current DPI if needed
    if(dpiBaseIdx == index && pushedDpis.isEmpty()) {
        _curDpi(QPoint(dpiX[index], dpiY[index]));
    }
    _needsUpdate = _needsSave = true;
}

void KbPerf::_curDpi(const QPoint& newDpi) {
    dpiCurX = newDpi.x();
    dpiCurY = newDpi.y();
    _needsUpdate = _needsSave = true;
}

void KbPerf::baseDpiIdx(int newIdx) {
    if (pushedDpis.isEmpty() && dpiBaseIdx == newIdx)
        return;
    pushedDpis.clear();
    dpiBaseIdx = newIdx;
    _curDpi(dpi(dpiBaseIdx));
    _needsUpdate = _needsSave = true;
    emit dpiChanged(newIdx);
}

quint64 KbPerf::pushDpi(const QPoint& newDpi, bool sniper){
    _sniper = sniper;
    emit dpiChanged((sniper ? 0 : 6));
    quint64 index = runningPushIdx++;
    pushedDpis[index] = newDpi;
    _curDpi(newDpi);
    return index;
}

void KbPerf::popDpi(quint64 pushIdx){
    if(!pushedDpis.contains(pushIdx)) {
        return;
    }
    pushedDpis.remove(pushIdx);
    if (pushedDpis.isEmpty()) {
        _curDpi(dpi(dpiBaseIdx));
    } else {
        // Set the DPI to the last-pushed value still on the stack
        _curDpi(map_last(pushedDpis));
    }
    _needsUpdate = _needsSave = true;
    emit dpiChanged(dpiBaseIdx);
}

void KbPerf::dpiUp(){
    // Scroll past disabled DPIs and choose the next one up
    int idx = baseDpiIdx();
    do {
        idx++;
        if(idx >= DPI_COUNT)
            return;
    } while(!dpiOn[idx]);
    baseDpiIdx(idx);
}

void KbPerf::dpiDown(){
    int idx = baseDpiIdx();
    do {
        idx--;
        if(idx <= SNIPER)
            return;
    } while(!dpiOn[idx]);
    baseDpiIdx(idx);
}

// dpiCycleUp will loop to lowest setting after passing the highest.
void KbPerf::dpiCycleUp(){
    int idx = baseDpiIdx();
    do {
        idx++;
        if(idx >= DPI_COUNT)
            idx = SNIPER + 1;
        if(idx == baseDpiIdx())
            return;
    } while(!dpiOn[idx]);
    baseDpiIdx(idx);
}

void KbPerf::dpiCycleDown(){
    int idx = baseDpiIdx();
    do {
        idx--;
        if(idx <= SNIPER)
            idx = DPI_COUNT - 1;
	if(idx == baseDpiIdx())
            return;
    } while(!dpiOn[idx]);
    baseDpiIdx(idx);
}

void KbPerf::getIndicator(indicator index, QColor& color1, QColor& color2, QColor& color3, bool& software_enable, i_hw& hardware_enable){
    if(index < 0 || index >= I_COUNT)
        return;
    color1 = iColor[index][0];
    color2 = iColor[index][1];
    if(index == LIGHT)
        color3 = light100Color;
    else if(index == MUTE)
        color3 = muteNAColor;
    else
        color3 = QColor();
    software_enable = iEnable[index];
    hardware_enable = (index <= HW_IMAX ? hwIType[index] : NONE);
}

void KbPerf::setIndicator(indicator index, const QColor& color1, const QColor& color2, const QColor& color3, bool software_enable, i_hw hardware_enable){
    if(index < 0 || index >= I_COUNT)
        return;
    iColor[index][0] = color1;
    iColor[index][1] = color2;
    if(index == LIGHT)
        light100Color = color3;
    else if(index == MUTE)
        muteNAColor = color3;
    iEnable[index] = software_enable;
    if(hardware_enable == NONE)
        hardware_enable = NORMAL;
    if(index <= HW_IMAX)
        hwIType[index] = hardware_enable;
    _needsUpdate = _needsSave = true;
}

void KbPerf::copyIndicatorsFrom(const KbPerf& other){
    _iOpacity = other._iOpacity;
    for(int i = 0; i < I_COUNT; i++){
        iColor[i][0] = other.iColor[i][0];
        iColor[i][1] = other.iColor[i][1];
    }
    light100Color = other.light100Color;
    muteNAColor = other.muteNAColor;
    memcpy(iEnable, other.iEnable, sizeof(iEnable));
    memcpy(hwIType, other.hwIType, sizeof(hwIType));
    iMuteDev = other.iMuteDev;
    _needsUpdate = _needsSave = true;
}

muteDevice KbPerf::getMuteDevice() {
    return iMuteDev;
}
void KbPerf::setMuteDevice(const muteDevice muteDev) {
    iMuteDev = muteDev;
    _needsUpdate = _needsSave = true;
}


void KbPerf::liftHeight(height newHeight){
    if(newHeight < LOW || newHeight > HIGH)
        return;
    _liftHeight = newHeight;
    _needsUpdate = _needsSave = true;
}

void KbPerf::angleSnap(bool newAngleSnap){
    _angleSnap = newAngleSnap;
    _needsUpdate = _needsSave = true;
}

void KbPerf::update(QFile& cmd, int notifyNumber, bool force, bool saveCustomDpi){
    if(!force && !_needsUpdate)
        return;
    emit settingsUpdated();
    _needsUpdate = false;
    cmd.write(" ");
    // Save DPI stage 0 (sniper)
    // If the mouse is set to a custom DPI, save it in stage 0
    int stage = pushedDpis.isEmpty() ? dpiBaseIdx : 0;
    if(!pushedDpis.isEmpty() && saveCustomDpi) {
        cmd.write(QString("dpi 0:%1,%2").arg(dpiCurX).arg(dpiCurY).toLatin1());
    } else {
        // Otherwise, save stage 0 normally
        cmd.write(QString("dpi 0:%1,%2").arg(dpiX[0]).arg(dpiY[0]).toLatin1());
    }
    // Save stages 1 - 5
    for(int i = 1; i < DPI_COUNT; i++){
        if(!dpiOn[i] && stage != i)
            cmd.write(QString(" %1:off").arg(i).toLatin1());
        else
        cmd.write(QString(" %1:%2,%3").arg(i).arg(dpiX[i]).arg(dpiY[i]).toLatin1());
    }
    // Save stage selection, lift height, and angle snap
    cmd.write(QString(" dpisel %1 lift %2 snap %3").arg(stage).arg(_liftHeight).arg(_angleSnap ? "on" : "off").toLatin1());
    // Save DPI colors
    cmd.write(" rgb");
    for(int i = 0; i < DPI_COUNT; i++){
        QColor color = dpiColor(i);
        cmd.write(" dpi");
        char output[9];
        snprintf(output, sizeof(output), "%1d:%02x%02x%02x", i, color.red(), color.green(), color.blue());
        cmd.write(output);
    }
    // Magnetic switch settings. The daemon's mode slots outlive profiles, so whatever an earlier profile
    // set is always cleared first. Keys are only sent once the user has set them, so that an untouched
    // profile doesn't overwrite what is already on the device.
    const Kb* kb = qobject_cast<const Kb*>(modeParent()->parent());
    if(kb && kb->features.contains("actuation")){
        cmd.write(" actuation clear");
        if(_actuationConfigured)
            writeActuation(cmd);
    }
    // Enable indicator notifications
    cmd.write(QString("\n@%1 inotify all").arg(notifyNumber).toLatin1());
    // Set indicator state
    const char* iNames[HW_I_COUNT] = { "num", "caps", "scroll" };
    for(int i = 0; i < HW_I_COUNT; i++){
        if(hwIType[i] == ON)
            cmd.write(" ion ");
        else if(hwIType[i] == OFF)
            cmd.write(" ioff ");
        else
            cmd.write(" iauto ");
        cmd.write(iNames[i]);
    }
    cmd.write("\n");
}

void KbPerf::writeActuation(QFile& cmd){
    // Name every key explicitly rather than using "all", which would also reach unresolved key IDs.
    // With a baseline, every magnetic key is sent so the device gets this mode's full state.
    const QSet<QString> magnetic = magneticKeys(bind()->map());
    QStringList keys;
    if(_actuationBaselineConfigured){
        for(const QString& key : magnetic)
            keys << key;
    } else {
        for(auto i = _keyActuation.constBegin(); i != _keyActuation.constEnd(); ++i){
            if(magnetic.contains(i.key()))
                keys << i.key();
        }
    }
    if(keys.isEmpty())
        return;
    std::sort(keys.begin(), keys.end());

    // Group keys with identical settings to keep the command short
    QMap<int, QStringList> byPoint;
    QMap<QString, QStringList> byRapidTrigger;
    for(const QString& key : keys){
        const KeyActuation value = keyActuation(key);
        byPoint[value.point] << key;
        QString rt = QStringLiteral("off");
        if(value.rtMode != RT_OFF)
            rt = QString("%1,%2,%3").arg(value.rtMode == RT_CONTINUOUS ? "continuous" : "on").arg(value.rtPress).arg(value.rtRelease);
        byRapidTrigger[rt] << key;
    }
    cmd.write(" actuation");
    for(auto i = byPoint.constBegin(); i != byPoint.constEnd(); ++i)
        cmd.write(QString(" %1:%2").arg(i.value().join(',')).arg(i.key()).toLatin1());
    cmd.write(" rapidtrigger");
    for(auto i = byRapidTrigger.constBegin(); i != byRapidTrigger.constEnd(); ++i)
        cmd.write(QString(" %1:%2").arg(i.value().join(','), i.key()).toLatin1());
}

void KbPerf::lightIndicator(const char* name, QRgb rgba){
    int a = std::round(qAlpha(rgba) * _iOpacity);
    if(a <= 0)
        return;
    light()->setIndicator(name, qRgba(qRed(rgba), qGreen(rgba), qBlue(rgba), a));
}

void KbPerf::applyIndicators(int modeIndex, const bool indicatorState[HW_I_COUNT]){
    light()->resetIndicators();
    if(_iOpacity <= 0.f)
        return;
    if(_dpiIndicator){
        // Set DPI indicator according to index
        int index = pushedDpis.isEmpty() ? baseDpiIdx() : _sniper - 1;
        if(index == -1 || index > OTHER)
            index = OTHER;
        lightIndicator("dpi", dpiClr[index].rgba());
        if (this->modeParent()->bind()->map().model() == KeyMap::DARKCORERGBPRO) {
            lightIndicator("dpiw1", dpiClr[index].rgba());
            if (index >= 2 || !index) lightIndicator("dpiw2", dpiClr[index].rgba());
            if (index >= 3 || !index) lightIndicator("dpiw3", dpiClr[index].rgba());
            if (!index) lightIndicator("dpiw0", dpiClr[index].rgba());
            else {
                if (batteryCharging == BATT_STATUS_CHARGING) lightIndicator("dpiw0", qRgb(0, 255, 0));
                else {
                    switch (batteryLevel) {
                        case 2:
                            lightIndicator("dpiw0", qRgb(255, 85, 0));
                            break;
                        case 1:
                        case 0:
                            lightIndicator("dpiw0", qRgb(255, 0, 0));
                            break;
                    }
                }
            }
        }
    }
    // KB indicators
    // Disable the M indicators for the K70MK2, the STRAFE_MK2, and the K70_TKL.
    // FIXME: Only enable them for devices that need them instead
    if(iEnable[MODE] && !(this->modeParent()->bind()->map().model() == KeyMap::K70MK2 ||
                          this->modeParent()->bind()->map().model() == KeyMap::STRAFE_MK2)){
        for(uchar i = 0; i < Kb::HWMODE_MAX; i++){
            char name[4];
            snprintf(name, sizeof(name), "m%d", i + 1);
            if(modeIndex == i)
                lightIndicator(name, iColor[MODE][0].rgba());
            else
                lightIndicator(name, iColor[MODE][1].rgba());
        }
    }
    if(iEnable[MACRO])
        lightIndicator("mr", iColor[MUTE][1].rgba());
    if(iEnable[LIGHT]){
        switch(light()->dimming()){
        case 0: // 100%
            lightIndicator("light", light100Color.rgba());
            break;
        case 1: // 67%
            lightIndicator("light", iColor[LIGHT][1].rgba());
            break;
        case 2: // 33%
        case 3: // light off
            lightIndicator("light", iColor[LIGHT][0].rgba());
            break;
        }
    }
    if(iEnable[LOCK]){
        if(bind()->winLock())
            lightIndicator("lock", iColor[LOCK][0].rgba());
        else
            lightIndicator("lock", iColor[LOCK][1].rgba());
    }
    if(iEnable[MUTE]){
        switch(getMuteState(iMuteDev)){
        case MUTED:
            lightIndicator("mute", iColor[MUTE][0].rgba());
            break;
        case UNMUTED:
            lightIndicator("mute", iColor[MUTE][1].rgba());
            break;
        default:
            lightIndicator("mute", muteNAColor.rgba());
            break;
        }
    }
    // Lock lights
    if(iEnable[NUM])
        lightIndicator("numlock", indicatorState[0] ? iColor[NUM][0].rgba() : iColor[NUM][1].rgba());
    if(iEnable[CAPS])
        lightIndicator("caps", indicatorState[1] ? iColor[CAPS][0].rgba() : iColor[CAPS][1].rgba());
    if(iEnable[SCROLL])
        lightIndicator("scroll", indicatorState[2] ? iColor[SCROLL][0].rgba() : iColor[SCROLL][1].rgba());
}

int KbPerf::getDpiIdx(){
    return dpiBaseIdx;
}

void KbPerf::setBattery(uint battery, BatteryStatus charging)
{
    batteryLevel = BatteryStatusTrayIcon::getBatteryString(battery);
    batteryCharging = charging;
}
