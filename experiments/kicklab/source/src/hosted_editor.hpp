// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <cstdint>
#include <filesystem>

namespace lab {
class Engine;

// The editor is a child window. The plug-in owns the engine and host state.
class HostedEditor {
public:
    virtual ~HostedEditor() = default;
    virtual Engine& editorEngine() = 0;
    virtual std::filesystem::path editorDirectory() const = 0;
    virtual void suspendEditorAudio(bool suspend) = 0;
    virtual bool followsHost() const = 0;
    virtual void setFollowHost(bool enabled) = 0;
    virtual void projectEdited(bool replaced) = 0;
    virtual uint64_t restoredRevision() const = 0;
};

void* attachHostedEditor(void* parent, HostedEditor& host, int width, int height);
void detachHostedEditor(void* child);
} // namespace lab
