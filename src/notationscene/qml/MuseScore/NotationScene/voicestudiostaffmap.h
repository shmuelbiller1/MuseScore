/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2026 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 */
#pragma once

#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace mu::notation::voice {
// The indices are zero-based score staves. Never silently choose the first
// four instruments of an orchestral score as the four choir parts.
inline QVariantList suggestChoirStaves(const QStringList& names)
{
    const QStringList roles { QStringLiteral("S"), QStringLiteral("A"), QStringLiteral("T"), QStringLiteral("B") };
    int matches[] = { -1, -1, -1, -1 };
    for (int staff = 0; staff < names.size(); ++staff) {
        QString name = names[staff].toLower().simplified();
        name.replace('-', ' ');
        name = QStringLiteral(" ") + name + QStringLiteral(" ");
        if (name.contains(QStringLiteral(" solo "))) {
            continue;
        }
        const bool choir = name.contains(QStringLiteral(" coro ")) || name.contains(QStringLiteral(" choir "))
                           || name.contains(QStringLiteral(" chor "));
        const bool exactRole = name == QStringLiteral(" soprano ") || name == QStringLiteral(" sopran ")
                               || name == QStringLiteral(" alto ") || name == QStringLiteral(" alt ")
                               || name == QStringLiteral(" tenor ") || name == QStringLiteral(" bass ")
                               || name == QStringLiteral(" basso ");
        if (!choir && !exactRole) {
            continue;
        }
        const bool roleFound[] = {
            name.contains(QStringLiteral(" soprano ")) || name.contains(QStringLiteral(" sopran ")),
            name.contains(QStringLiteral(" alto ")) || name.contains(QStringLiteral(" alt ")),
            name.contains(QStringLiteral(" tenor ")),
            name.contains(QStringLiteral(" bass ")) || name.contains(QStringLiteral(" basso "))
        };
        int roleIndex = -1;
        for (int role = 0; role < 4; ++role) {
            if (roleFound[role]) {
                // A combined or ambiguous part must be mapped by the user.
                roleIndex = roleIndex < 0 ? role : -2;
            }
        }
        if (roleIndex >= 0 && matches[roleIndex] != -2) {
            matches[roleIndex] = matches[roleIndex] == -1 ? staff : -2;
        }
    }
    QVariantList result;
    for (int role = 0; role < 4; ++role) {
        if (matches[role] >= 0) {
            result.append(QVariantMap { { QStringLiteral("name"), roles[role] }, { QStringLiteral("staff"), matches[role] } });
        }
    }
    return result;
}
}
