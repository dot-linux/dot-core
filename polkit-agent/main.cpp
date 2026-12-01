// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "polkitagentlistener.h"

#include "base/dbus.h"
#include "ui/application.h"

int main(int argc, char *argv[])
{
    dot::ui::Application app(argc, argv);
    app.setApplicationId("dot-polkit-agent");

    PolKitAgentListener listener(dot::base::dbus::Connection::system());

    if (!listener.registerAgent("/org/dot/PolicyKit1/AuthenticationAgent"))
        return -1;

    return app.run();
}
