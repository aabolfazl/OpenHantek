// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QString>

class InstrumentShell;
class McpServer;
struct DsoSettingsScope;
struct DsoSettingsView;
namespace Dso {
struct ControlSpecification;
}

struct ScopeToolContext {
    InstrumentShell *shell = nullptr;
    DsoSettingsScope *scope = nullptr;
    DsoSettingsView *view = nullptr;
    const Dso::ControlSpecification *spec = nullptr;
    QString deviceName;
};

void registerScopeTools( McpServer *server, const ScopeToolContext &context );
QString scopeToolInstructions();
