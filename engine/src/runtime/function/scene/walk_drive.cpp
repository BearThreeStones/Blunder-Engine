#include "runtime/function/scene/walk_drive.h"

namespace Blunder {
namespace {
WalkDrive g_walk_drive{};
}  // namespace

WalkDrive currentWalkDrive() { return g_walk_drive; }

void setWalkDrive(const WalkDrive& drive) { g_walk_drive = drive; }

void clearWalkDrive() { g_walk_drive = WalkDrive{}; }

}  // namespace Blunder
