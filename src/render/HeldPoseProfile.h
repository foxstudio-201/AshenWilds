#pragma once
#include "raylib.h"

namespace wilds {
// Adjustments are expressed in metres relative to the grip or wrist.
struct HeldPoseOffset {
    Matrix matrix;
    bool active;
};
HeldPoseOffset ItemGripOffset(int item, bool firstPerson);
HeldPoseOffset FirstPersonWristOffset();
}
