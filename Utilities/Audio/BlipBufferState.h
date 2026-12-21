#pragma once
#include "pch.h"
#include "Utilities/Audio/blip_buf.h"
#include "Utilities/ISerializable.h"
#include "Utilities/Serializer.h"

//Saves/loads the part of a blip buffer that carries over from one frame to the next
//Without it, replaying a frame after loading a state causes an audible click
class BlipBufferState : public ISerializable
{
private:
	blip_t* _buffer;

public:
	BlipBufferState(blip_t* buffer) : _buffer(buffer) {}

	void Serialize(Serializer& s) override
	{
		blip_state_t blip = {};
		blip_get_state(_buffer, &blip);

		SV(blip.offset);
		SV(blip.integrator);
		SVArray(blip.samples, blip_state_samples);

		if(!s.IsSaving()) {
			blip_set_state(_buffer, &blip);
		}
	}
};
