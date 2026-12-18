#pragma once

namespace rex {
class Runtime;
}

namespace forza3 {
// Testing (forza3_debug_stall_ms): where the game's threads are while no frame comes.
void NoteSwap();                                // every swap (forza3_frame_pacing.cpp)
void StartStallSampler(rex::Runtime* runtime);  // once the runtime is up (Forza3App::OnPostSetup)
}  // namespace forza3
