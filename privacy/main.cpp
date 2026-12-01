// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "privacyservice.h"

#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/logging.h"

// The udev rules test the files in here; systemd's StateDirectory creates it.
static constexpr char kStateDirectory[] = "/var/lib/dot-privacy";

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    dot::base::EventLoop loop;
    static const dot::base::LogCategory log("dot.privacy");

    PrivacyService service(kStateDirectory);

    dot::base::dbus::Connection *bus = dot::base::dbus::Connection::system(&loop);
    if (!bus || !service.exportTo(bus) || !bus->requestName("org.dot.Privacy")) {
        CF_WARNING(log) << "dot-privacy: cannot register on the system bus";
        return 1;
    }

    service.onIdle = [&loop] {
        loop.quit();
    };

    return loop.run();
}
