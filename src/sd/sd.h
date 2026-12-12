#ifndef VUESP_SD_H
#define VUESP_SD_H

#include <stdint.h>

// microSD on the BTT TF Cloud V1.0.
//
// The board shares the card bus with the printer.  Card select is GPIO4 and
// the printer CS sense input is GPIO5.  While the printer drives the sense
// line low the ESP releases the bus; the card is mounted again on demand.
void setupSD();
void loopSD(uint32_t now);

// Mounts the card on demand.  Returns false when the printer currently owns
// the bus.  Every successful call must be paired with sdRelease().
bool sdAcquire();
void sdRelease();

bool sdIsMounted();
bool sdHostBusy();
uint8_t sdCsPin();
uint8_t sdSensePin();

bool sdReadInfo(uint64_t& total, uint64_t& used);
// Formats the card as the requested FAT type.  SdFat refuses to format a
// mounted volume, so the card is unmounted first and remounted afterwards.
// The type must match the card size: FAT16 below 2 GiB, FAT32 at/above 2 GiB.
bool sdFormat(uint8_t fatType = 16);
void sdMarkDirty();
void sdEventsStart();

// Pass-through mode: the ESP releases the shared SD bus and never mounts the
// card, so an external reader (camera, USB card reader) can own it.
void sdSetPassive(bool on);
bool sdIsPassive();

void sdLed(bool on);

#endif
