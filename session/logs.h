// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "base/logging.h"

inline const dot::base::LogCategory& sessionLog()
{
    static const dot::base::LogCategory category("dot.session");
    return category;
}
