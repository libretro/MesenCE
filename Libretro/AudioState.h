#pragma once
#include <iosfwd>

class Emulator;

//Saves/loads the audio state that the emulator's own save states leave out
//Without it, replaying a frame after loading a state (run-ahead, etc.) causes an audible click
void SaveAudioState(Emulator* emu, std::ostream& out);
void LoadAudioState(Emulator* emu, std::istream& in);
