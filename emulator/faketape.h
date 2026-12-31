/*  This file is part of BKBTL.
    Copyright (C) 2026 Stanislav Maslovski
    BKBTL is free software: you can redistribute it and/or modify it under the terms
of the GNU Lesser General Public License as published by the Free Software Foundation,
either version 3 of the License, or (at your option) any later version.
    BKBTL is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
See the GNU Lesser General Public License for more details.
    You should have received a copy of the GNU Lesser General Public License along with
BKBTL. If not, see <http://www.gnu.org/licenses/>. */

#ifndef FAKETAPE_H
#define FAKETAPE_H

// Fake tape: when a BK program uses the tape driver of the system ROM and no real (WAV) tape is in use,
// load and save .BIN files instead of the tape signal.

// Check if the tape driver waits for the tape now, and serve it; call after every frame
void FakeTape_Process();
// A file dialog is open now, so the emulation must wait
bool FakeTape_IsBusy();

#endif // FAKETAPE_H
