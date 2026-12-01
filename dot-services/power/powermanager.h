#ifndef DOT_SETTINGS_POWERMANAGER_H
#define DOT_SETTINGS_POWERMANAGER_H

#include <memory>
#include <string>
#include <vector>

#include "base/dbus.h"
#include "base/settings.h"
#include "base/signal.h"

class BrightnessManager;
class DisplayPolicy;
class PowerSupply;
class WaylandIdle;

class PowerManager
{
public:
    PowerManager(PowerSupply *powerSupply, BrightnessManager *brightness, WaylandIdle *idle,
                 dot::base::Settings &settings, dot::base::dbus::Connection *session,
                 dot::base::dbus::Connection *system);
    ~PowerManager();

    PowerManager(const PowerManager &) = delete;
    PowerManager &operator=(const PowerManager &) = delete;

    // org.dot.Services.Power at /org/dot/Services/Power.
    bool publish();

    void setBatteryScreenOff(int timeout);
    void setACScreenOff(int timeout);
    void setACPreventSleep(bool prevent);
    void setDimDisplayTimeout(int timeout);

private:
    void onPowerSourceChanged();
    void onLidChanged();
    void loadSettings();
    void applyPolicy();
    template<typename T>
    void writePowerSetting(const std::string &key, const T &value);

    dot::base::Settings &m_settings;
    dot::base::dbus::Connection *m_session;
    PowerSupply *m_powerSupply;
    std::unique_ptr<DisplayPolicy> m_displayPolicy;
    std::unique_ptr<dot::base::dbus::Object> m_object;
    std::vector<dot::base::Subscription> m_subscriptions;

    int m_batteryScreenOff = 300;
    int m_acScreenOff = 1200;
    bool m_acPreventSleep = false;
    bool m_onBattery = false;
};

#endif
