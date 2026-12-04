// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The touchpad and the motion of the controller in hand into one's own console's controller state
// (the console library's), as ct_console_set_touches() and ct_console_set_motion() set them.

#include "ctguest_internal.h"

#include <chiaki/controller.h>

namespace ctguest {

void ExtrasInto(const void *owner, ChiakiControllerState &state)
{
	coplay::PadState x;
	TouchAndMotionInto(x, Extras(owner, x), state);
}

void TouchAndMotionInto(const coplay::PadState &x, bool moves, ChiakiControllerState &state)
{
	state.touch_id_next = x.touch_id_next;
	for(int i = 0; i < CHIAKI_CONTROLLER_TOUCHES_MAX && i < 2; i++)
	{
		state.touches[i].x = x.touches[i].x;
		state.touches[i].y = x.touches[i].y;
		state.touches[i].id = x.touches[i].id;
	}
	if(!moves)
		return; // without sensors it keeps lying still, as the library set it
	state.gyro_x = x.gyro[0];
	state.gyro_y = x.gyro[1];
	state.gyro_z = x.gyro[2];
	state.accel_x = x.accel[0];
	state.accel_y = x.accel[1];
	state.accel_z = x.accel[2];
	state.orient_x = x.orient[0];
	state.orient_y = x.orient[1];
	state.orient_z = x.orient[2];
	state.orient_w = x.orient[3];
}

} // namespace ctguest
