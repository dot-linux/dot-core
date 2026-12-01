// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "log.h"

namespace services {

const dot::base::LogCategory &log()
{
    static const dot::base::LogCategory category("dot.services");
    return category;
}

} // namespace services
