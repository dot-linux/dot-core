// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/settings.h"
#include "softwareupdate/softwareupdate.h"
#include "support/wait.h"

using namespace dot::base;
using namespace std::chrono_literals;

namespace {

struct Notice {
    uint32_t replacesId;
    std::string summary;
    std::string body;
    std::vector<std::string> actions;
};

// The notification server and the session, on a connection of their own, so
// every call crosses the bus. dot-update is a fake program (fake-dot-update)
// that logs its arguments.
class Fakes
{
public:
    Fakes()
        : m_bus(dbus::Connection::open(dbus::Connection::Bus::Session))
    {
        m_notifications = std::make_unique<dbus::Object>(m_bus.get(), "/org/freedesktop/Notifications",
                                                         "org.freedesktop.Notifications");
        m_notifications->addMethod("Notify", "susssasa{sv}i", "u", [this](dbus::MethodCall &call) {
            std::string appName;
            uint32_t replacesId = 0;
            std::string icon;
            std::string summary;
            std::string body;
            std::vector<std::string> actions;
            dbus::VariantMap hints;
            int32_t timeout = 0;
            ASSERT_TRUE(call.read(appName, replacesId, icon, summary, body, actions, hints, timeout));
            notices.push_back({replacesId, summary, body, actions});
            call.reply(replacesId ? replacesId : uint32_t(notices.size()));
        });
        m_notifications->addMethod("CloseNotification", [](uint32_t) {});
        m_notifications->addSignal("NotificationClosed", "uu");
        m_notifications->addSignal("ActionInvoked", "us");
        EXPECT_TRUE(m_notifications->publish());

        m_session = std::make_unique<dbus::Object>(m_bus.get(), "/Session", "org.dot.Session");
        m_session->addMethod("reboot", [this] { reboots++; });
        EXPECT_TRUE(m_session->publish());

        EXPECT_TRUE(m_bus->requestName("org.freedesktop.Notifications"));
        EXPECT_TRUE(m_bus->requestName("org.dot.Session"));
    }

    void click(uint32_t id) { m_notifications->emitSignal("ActionInvoked", id, std::string("default")); }

    int reboots = 0;
    std::vector<Notice> notices;

private:
    std::unique_ptr<dbus::Connection> m_bus;
    std::unique_ptr<dbus::Object> m_notifications;
    std::unique_ptr<dbus::Object> m_session;
};

class SoftwareUpdateTest : public testing::Test
{
protected:
    void SetUp() override
    {
        char directory[] = "/tmp/softwareupdate-test-XXXXXX";
        ASSERT_TRUE(mkdtemp(directory));
        m_directory = directory;
        settings = std::make_unique<Settings>(m_directory + "/services.conf");
        m_log = m_directory + "/calls.log";
        setenv("DOT_UPDATE", FAKE_DOT_UPDATE, 1);
        setenv("FAKE_LOG", m_log.c_str(), 1);
        for (const char *name : {"FAKE_RUN", "FAKE_LIST_RC", "FAKE_RUN_RC", "FAKE_WAIT"})
            unsetenv(name);
        // Two updates, listed out of order.
        setenv("FAKE_LIST", "package\ttzdata\t2026f-1\ttime zone data\n"
                            "package\topenssl\t3.5.4-2\tSecure Sockets Layer toolkit\n", 1);
    }

    void TearDown() override
    {
        service.reset();
        settings.reset();
        std::filesystem::remove_all(m_directory);
        unsetenv("DOT_UPDATE");
        unsetenv("FAKE_LOG");
    }

    // What the service asked dot-update to do, in order.
    std::vector<std::string> calls() const
    {
        std::vector<std::string> lines;
        std::ifstream file(m_log);
        for (std::string line; std::getline(file, line);)
            lines.push_back(line);
        return lines;
    }

    void forgetCalls() { std::filesystem::remove(m_log); }

    void start()
    {
        service.reset();
        m_properties.clear();
        service = std::make_unique<SoftwareUpdate>(dbus::Connection::session(), *settings);
        service->openSettings = [this] { ++settingsOpened; };
        service->bootId = [this] { return boot; };
        ASSERT_TRUE(service->publish());
        m_proxy = dbus::Proxy(dbus::Connection::session(), dbus::Connection::session()->uniqueName(),
                              "/org/dot/Services/SoftwareUpdate", "org.dot.Services.SoftwareUpdate");
        m_changed = m_proxy.onPropertiesChanged([this](const dbus::VariantMap &changed,
                                                       const std::vector<std::string> &) {
            for (const auto &[name, value] : changed)
                m_properties.insert_or_assign(name, value);
        });
    }

    size_t updateCount()
    {
        std::optional<dbus::Reply> reply;
        dbus::PendingCall pending = m_proxy.getPropertyAsync("updates", [&](const dbus::Reply &answer) {
            reply = answer;
        });
        testsupport::waitFor(loop, [&] { return reply.has_value(); });
        const std::optional<dbus::Variant> value = reply ? reply->value<dbus::Variant>() : std::nullopt;
        using Entries = std::vector<std::tuple<std::string, std::string, std::string>>;
        return value ? value->get<Entries>().value_or(Entries()).size() : 0;
    }

    // As the last PropertiesChanged had it.
    std::string state()
    {
        const auto it = m_properties.find("state");
        return it == m_properties.end() ? std::string() : it->second.value<std::string>();
    }

    // Asks the service, which answers on this thread, so the call cannot block.
    std::string read(const std::string &name)
    {
        std::optional<dbus::Reply> reply;
        dbus::PendingCall pending = m_proxy.getPropertyAsync(name, [&](const dbus::Reply &answer) { reply = answer; });
        testsupport::waitFor(loop, [&] { return reply.has_value(); });
        const std::optional<dbus::Variant> value = reply ? reply->value<dbus::Variant>() : std::nullopt;
        return value ? value->get<std::string>().value_or(std::string()) : std::string();
    }

    // Calls the service as Settings does; the reply comes once the loop runs.
    std::optional<dbus::Reply> call(const std::string &method)
    {
        std::optional<dbus::Reply> reply;
        dbus::PendingCall pending = m_proxy.callAsync(method, [&](const dbus::Reply &answer) { reply = answer; });
        testsupport::waitFor(loop, [&] { return reply.has_value(); });
        return reply;
    }

    bool settlesIn(const std::string &expected)
    {
        return testsupport::waitFor(loop, [&] { return state() == expected; });
    }

    bool calledTimes(size_t count)
    {
        return testsupport::waitFor(loop, [&] { return calls().size() >= count; });
    }

    void settle() { testsupport::wait(loop, 150ms); }

    EventLoop loop;
    Fakes fakes;
    std::unique_ptr<Settings> settings;
    std::unique_ptr<SoftwareUpdate> service;
    std::string boot = "boot-a";
    int settingsOpened = 0;

private:
    std::string m_directory;
    std::string m_log;
    dbus::Proxy m_proxy;
    dbus::Match m_changed;
    dbus::VariantMap m_properties;
};

} // namespace

TEST_F(SoftwareUpdateTest, ASessionStartsFromTheKnownLists)
{
    start();
    ASSERT_TRUE(settlesIn("available"));
    EXPECT_EQ(calls(), (std::vector<std::string> {"list"}));
    EXPECT_EQ(updateCount(), 2u);
    settle();
    EXPECT_TRUE(fakes.notices.empty());
    EXPECT_FALSE(settings->contains("SoftwareUpdate/LastCheck"));
}

TEST_F(SoftwareUpdateTest, ADueCheckAnnouncesTheUpdates)
{
    start();
    ASSERT_TRUE(settlesIn("available"));
    forgetCalls();

    service->checkIfDue();
    ASSERT_TRUE(testsupport::waitFor(loop, [&] { return fakes.notices.size() == 1; }));
    EXPECT_EQ(calls(), (std::vector<std::string> {"list --refresh"}));
    EXPECT_EQ(fakes.notices[0].summary, "Software Updates Available");
    EXPECT_EQ(fakes.notices[0].body, "2 updates are available for this computer.");
    EXPECT_EQ(fakes.notices[0].actions, (std::vector<std::string> {"default", ""}));
    const int64_t lastCheck = settings->intValue("SoftwareUpdate/LastCheck", 0);
    EXPECT_LE(std::time(nullptr) - lastCheck, 5);

    // Not again on the same day.
    service->checkIfDue();
    settle();
    EXPECT_EQ(calls().size(), 1u);
    EXPECT_EQ(fakes.notices.size(), 1u);

    fakes.click(1);
    ASSERT_TRUE(testsupport::waitFor(loop, [&] { return settingsOpened == 1; }));
}

TEST_F(SoftwareUpdateTest, ADayAfterTheLastCheckItChecksAgain)
{
    settings->setValue("SoftwareUpdate/LastCheck", int64_t(std::time(nullptr) - 3600));
    start();
    ASSERT_TRUE(settlesIn("available"));
    service->checkIfDue();
    settle();
    EXPECT_EQ(calls(), (std::vector<std::string> {"list"}));

    settings->setValue("SoftwareUpdate/LastCheck", int64_t(std::time(nullptr) - 25 * 3600));
    service->checkIfDue();
    ASSERT_TRUE(testsupport::waitFor(loop, [&] { return fakes.notices.size() == 1; }));
    EXPECT_EQ(calls(), (std::vector<std::string> {"list", "list --refresh"}));
}

TEST_F(SoftwareUpdateTest, AFailedBackgroundCheckStaysQuiet)
{
    start();
    ASSERT_TRUE(settlesIn("available"));
    setenv("FAKE_LIST_RC", "1", 1);
    service->checkIfDue();
    ASSERT_TRUE(calledTimes(2));
    settle();
    EXPECT_EQ(read("state"), "available");
    EXPECT_EQ(read("error"), "");
    EXPECT_EQ(updateCount(), 2u);
    EXPECT_TRUE(fakes.notices.empty());
    // Tried again at the next hour.
    EXPECT_FALSE(settings->contains("SoftwareUpdate/LastCheck"));
}

TEST_F(SoftwareUpdateTest, AnInstallSuggestsARestart)
{
    start();
    ASSERT_TRUE(settlesIn("available"));
    // The updates are gone once they are installed.
    setenv("FAKE_LIST", "", 1);
    setenv("FAKE_RUN", "phase\tdownloading\nprogress\t100\nphase\tinstalling\nprogress\t100\n", 1);
    ASSERT_TRUE(call("update"));
    ASSERT_TRUE(settlesIn("restart"));
    EXPECT_EQ(calls(), (std::vector<std::string> {"list", "apply --cancel-on-eof", "list"}));
    EXPECT_EQ(settings->stringValue("SoftwareUpdate/RestartBoot"), "boot-a");
    ASSERT_TRUE(testsupport::waitFor(loop, [&] { return fakes.notices.size() == 1; }));
    EXPECT_EQ(fakes.notices[0].summary, "Updates Installed");
    EXPECT_EQ(fakes.notices[0].body, "Restart the computer to finish installing them.");
    EXPECT_EQ(fakes.notices[0].actions, (std::vector<std::string> {"default", ""}));

    ASSERT_TRUE(call("restart"));
    ASSERT_TRUE(testsupport::waitFor(loop, [&] { return fakes.reboots == 1; }));
}

TEST_F(SoftwareUpdateTest, TheSuggestionLastsUntilTheNextBoot)
{
    setenv("FAKE_LIST", "", 1);
    settings->setValue("SoftwareUpdate/RestartBoot", std::string("boot-a"));
    start();
    ASSERT_TRUE(settlesIn("restart"));

    // Another start in the same boot still suggests it; the next boot does not.
    start();
    ASSERT_TRUE(settlesIn("restart"));
    boot = "boot-b";
    start();
    ASSERT_TRUE(settlesIn("up-to-date"));
}

TEST_F(SoftwareUpdateTest, SettingsStopsAnUpdate)
{
    start();
    ASSERT_TRUE(settlesIn("available"));
    setenv("FAKE_RUN", "phase\tdownloading\nprogress\t10\n", 1);
    setenv("FAKE_WAIT", "1", 1);
    ASSERT_TRUE(call("update"));
    ASSERT_TRUE(settlesIn("updating"));
    // The first records of the update have arrived.
    settle();
    ASSERT_TRUE(call("cancel"));
    ASSERT_TRUE(settlesIn("available"));
    EXPECT_EQ(calls(), (std::vector<std::string> {"list", "apply --cancel-on-eof"}));
    EXPECT_EQ(read("error"), "");
    EXPECT_EQ(updateCount(), 2u);
    EXPECT_FALSE(settings->contains("SoftwareUpdate/RestartBoot"));
}

TEST_F(SoftwareUpdateTest, AFailedUpdateIsAnErrorWithTheMessage)
{
    start();
    ASSERT_TRUE(settlesIn("available"));
    setenv("FAKE_RUN", "phase\tdownloading\nerror\tfailed to commit transaction\n", 1);
    setenv("FAKE_RUN_RC", "1", 1);
    ASSERT_TRUE(call("update"));
    ASSERT_TRUE(settlesIn("error"));
    EXPECT_EQ(read("error"), "failed to commit transaction");
    EXPECT_FALSE(settings->contains("SoftwareUpdate/RestartBoot"));
}

TEST_F(SoftwareUpdateTest, ACheckFromSettingsDoesNotNotify)
{
    start();
    ASSERT_TRUE(settlesIn("available"));
    ASSERT_TRUE(call("check"));
    ASSERT_TRUE(calledTimes(2));
    ASSERT_TRUE(settlesIn("available"));
    settle();
    EXPECT_EQ(calls(), (std::vector<std::string> {"list", "list --refresh"}));
    EXPECT_TRUE(fakes.notices.empty());
    EXPECT_TRUE(settings->contains("SoftwareUpdate/LastCheck"));
}

TEST_F(SoftwareUpdateTest, AToolThatCannotStartIsAnErrorNotACrash)
{
    setenv("DOT_UPDATE", "/nonexistent/dot-update", 1);
    start();
    // It fails while the service is being made, before anything can listen
    // to it: Settings asks for the state when it opens.
    EXPECT_EQ(read("state"), "error");
    EXPECT_FALSE(read("error").empty());
    service->checkIfDue();
    settle();
    EXPECT_EQ(read("state"), "error");
}
