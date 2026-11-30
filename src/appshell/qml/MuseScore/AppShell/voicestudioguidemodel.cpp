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
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "voicestudioguidemodel.h"

#include "appshell/appshellcommands.h"

using namespace mu::appshell;

VoiceStudioGuideModel::VoiceStudioGuideModel(QObject* parent)
    : QObject(parent), muse::Contextable(muse::iocCtxForQmlObject(this))
{
}

void VoiceStudioGuideModel::createEditableCopy()
{
    // Use the same guarded transaction as File → Create Voice Studio copy.
    // Never replace it with Save a copy: that does not initialize the session.
    commandDispatcher()->dispatch(APP_CREATE_EDITABLE_SCORE_COPY_COMMAND);
}
