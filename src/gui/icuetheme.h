#ifndef ICUETHEME_H
#define ICUETHEME_H

#include <QPixmap>
#include <QString>

class QApplication;
class QBrush;
class QPalette;
class QSettings;
class QWidget;

// Application-wide look. ICUE_DARK is a Fusion based dark theme inspired by Corsair iCUE,
// SYSTEM_NATIVE leaves the platform style and palette untouched.
class IcueTheme
{
public:
    enum Theme {
        ICUE_DARK,
        SYSTEM_NATIVE,
    };

    // Settings key and values used to persist the theme
    static const char* const SETTINGS_KEY;
    static QString  toSettingValue(Theme theme);
    static Theme    fromSettingValue(const QString& value);

    static Theme    loadTheme(const QSettings& settings);
    // Theme applied at startup. Changing it requires a restart.
    static Theme    currentTheme();
    static bool     isIcueDark();

    // Must be called once, before any widget is created
    static void     apply(QApplication& app, Theme theme);

    static QPalette darkPalette();
    static QString  styleSheet();

    // Tags a widget for the role based rules in styleSheet()
    static void     setRole(QWidget* widget, const char* role);

    // Rounded swatch icon for color and gradient buttons. size is in device independent pixels.
    // A checkerboard is drawn below the fill when checkerCell > 0, to show transparency.
    static QPixmap  swatch(const QSize& size, const QBrush& fill, int checkerCell);

private:
    static Theme    _current;
};

#endif // ICUETHEME_H
