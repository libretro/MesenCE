#include "pch.h"
#include <algorithm>
#include <istream>
#include <ostream>
#include "AudioState.h"
#include "Shared/Emulator.h"
#include "Shared/Audio/SoundMixer.h"
#include "Shared/Audio/SoundResampler.h"
#include "Utilities/Audio/blip_buf.h"

//This is done here, rather than in the classes that own the data, to avoid merge conflicts with upstream

//This file is built instead of blip_buf.cpp, to keep track of the blip buffers used by all consoles
#define blip_new blip_new_base
#define blip_delete blip_delete_base
#include "Utilities/Audio/blip_buf.cpp"
#undef blip_new
#undef blip_delete

//Never freed: consoles can still be deleting their buffers when the core is unloaded
static vector<blip_t*>& _blipBuffers = *new vector<blip_t*>();

blip_t* blip_new(int size)
{
	blip_t* buffer = blip_new_base(size);
	if(buffer) {
		_blipBuffers.push_back(buffer);
	}
	return buffer;
}

void blip_delete(blip_t* buffer)
{
	_blipBuffers.erase(std::remove(_blipBuffers.begin(), _blipBuffers.end(), buffer), _blipBuffers.end());
	blip_delete_base(buffer);
}

//Gives access to private fields (access rules do not apply to explicit template instantiations)
template<typename Tag, typename Tag::Type Field>
struct PrivateField
{
	friend typename Tag::Type GetField(Tag) { return Field; }
};

#define PRIVATE_FIELD(Class, FieldType, Field) \
	struct Class##Field { typedef FieldType Class::* Type; friend Type GetField(Class##Field); }; \
	template struct PrivateField<Class##Field, &Class::Field>;

typedef double SampleHistory[4];

PRIVATE_FIELD(SoundMixer, unique_ptr<SoundResampler>, _resampler)
PRIVATE_FIELD(SoundResampler, HermiteResampler, _resampler)
PRIVATE_FIELD(HermiteResampler, SampleHistory, _prevLeft)
PRIVATE_FIELD(HermiteResampler, SampleHistory, _prevRight)
PRIVATE_FIELD(HermiteResampler, double, _fraction)
PRIVATE_FIELD(HermiteResampler, BiquadCascadeFilter, _lowpassFilter)
PRIVATE_FIELD(BiquadCascadeFilter, BiquadFilter, _stage1)
PRIVATE_FIELD(BiquadCascadeFilter, BiquadFilter, _stage2)
PRIVATE_FIELD(BiquadFilter, double, _d0Left)
PRIVATE_FIELD(BiquadFilter, double, _d1Left)
PRIVATE_FIELD(BiquadFilter, double, _d0Right)
PRIVATE_FIELD(BiquadFilter, double, _d1Right)

#define FIELD(object, Class, Field) ((object).*GetField(Class##Field()))

struct StateField
{
	void* Data;
	uint32_t Size;
};

static vector<StateField> GetStateFields(Emulator* emu)
{
	vector<StateField> fields;
	auto add = [&fields](auto& field) { fields.push_back({ &field, (uint32_t)sizeof(field) }); };

	HermiteResampler& resampler = FIELD(*FIELD(*emu->GetSoundMixer(), SoundMixer, _resampler), SoundResampler, _resampler);
	add(FIELD(resampler, HermiteResampler, _prevLeft));
	add(FIELD(resampler, HermiteResampler, _prevRight));
	add(FIELD(resampler, HermiteResampler, _fraction));

	BiquadCascadeFilter& filter = FIELD(resampler, HermiteResampler, _lowpassFilter);
	for(BiquadFilter* stage : { &FIELD(filter, BiquadCascadeFilter, _stage1), &FIELD(filter, BiquadCascadeFilter, _stage2) }) {
		add(FIELD(*stage, BiquadFilter, _d0Left));
		add(FIELD(*stage, BiquadFilter, _d1Left));
		add(FIELD(*stage, BiquadFilter, _d0Right));
		add(FIELD(*stage, BiquadFilter, _d1Right));
	}

	for(blip_t* buffer : _blipBuffers) {
		add(buffer->offset);
		add(buffer->integrator);
		//Samples that carry over to the next frame, once all available samples have been read
		fields.push_back({ SAMPLES(buffer) + buffer->avail, buf_extra * sizeof(buf_t) });
	}
	return fields;
}

struct AudioStateHeader
{
	char Magic[4] = { 'L', 'R', 'A', 'S' };
	uint32_t Size = 0;

	AudioStateHeader(const vector<StateField>& fields)
	{
		for(const StateField& field : fields) {
			Size += field.Size;
		}
	}
};

void SaveAudioState(Emulator* emu, std::ostream& out)
{
	vector<StateField> fields = GetStateFields(emu);
	AudioStateHeader header(fields);
	out.write((char*)&header, sizeof(header));
	for(const StateField& field : fields) {
		out.write((char*)field.Data, field.Size);
	}
}

void LoadAudioState(Emulator* emu, std::istream& in)
{
	AudioStateHeader expected(GetStateFields(emu));
	vector<char> data(sizeof(expected) + expected.Size);
	if(!in.read(data.data(), data.size()) || memcmp(data.data(), &expected, sizeof(expected)) != 0) {
		//Older save state, or one from another version of Mesen
		return;
	}

	for(blip_t* buffer : _blipBuffers) {
		blip_clear(buffer);
	}

	char* src = data.data() + sizeof(expected);
	for(const StateField& field : GetStateFields(emu)) {
		memcpy(field.Data, src, field.Size);
		src += field.Size;
	}
}
