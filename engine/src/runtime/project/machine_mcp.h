#pragma once

#include "runtime/project/editor_launch.h"
#include "runtime/project/machine_adapter.h"

#include <string>

namespace Blunder {

bool mcpStdinHasBytes();
bool mcpStdinClosed();
bool mcpReadMessage(std::string& json);
void mcpWriteMessage(const std::string& json);
/// Duplicate stdin/stdout before SDL_Log AttachConsole replaces them.
/// Prefers GetStdHandle pipes over CRT FILE* (Cursor/Node stdio).
void mcpCaptureStdioHandles();
/// Point CRT fd 0/1 at NUL so iostream cannot drain the MCP pipes.
void mcpDetachCrtStdio();
/// Handshake methods (`initialize`, `initialized`, `tools/list`, `ping`) do
/// not need Slang, GPU, or a loaded `--project-root`. Only `tools/call` does.
bool mcpMessageNeedsEngine(const std::string& request);
std::string mcpHandleMessage(const std::string& request,
                             const EditorSessionLaunch& session,
                             MachineAdapterHost& host);

/// Well-known local pipe / socket. Not a TCP or HTTP port.
const char* mcpListenPipeName();

bool mcpListenStart();
bool mcpListenStartOn(const char* pipe_name);
void mcpListenStop();
bool mcpListenTakeMessage(std::string& json);
void mcpListenWriteMessage(const std::string& json);

/// Cursor stdio bridge onto `mcpListenPipeName()`. No Session, no OAuth.
int mcpRunAttachStdio();
int mcpRunAttachStdioTo(const char* pipe_name);

}  // namespace Blunder
