#ifndef FAKETAPE_H
#define FAKETAPE_H

// Fake tape: when a BK program uses the tape driver of the system ROM and no real (WAV) tape is in use,
// load and save .BIN files instead of the tape signal.

// Check if the tape driver waits for the tape now, and serve it; call after every frame
void FakeTape_Process();
// A file dialog is open now, so the emulation must wait
bool FakeTape_IsBusy();

#endif // FAKETAPE_H
