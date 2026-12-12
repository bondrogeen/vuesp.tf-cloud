#include "./sd.h"

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <SDFS.h>


#include "../config/ConfigStore.h"
#include "../const/features.h"
#include "../device/device.h"
#include "../files/storage.h"
#if VUESP_SCRIPT
#include "../runner/bytecode/BytecodeService.h"
#endif

// microSD is wired to the ESP8266 HSPI bus:
//   SCK 14, MISO 12, MOSI 13, CS 4, printer CS sense 5.
// The card bus is shared with the printer SD slot.  The card is mounted only
// on demand and released when the printer asserts its CS line.
static constexpr uint8_t kSdSck = 14;
static constexpr uint8_t kSdMiso = 12;
static constexpr uint8_t kSdMosi = 13;
static constexpr uint8_t kSdCsPin = 4;
static constexpr uint8_t kSdSensePin = 5;

static bool mounted = false;
static uint8_t active = 0;
static uint32_t lastCheck = 0;
static uint32_t lastInfo = 0;
static uint32_t lastPresent = 0;
static uint32_t lastRelease = 0;
static uint32_t lastMountTry = 0;
static uint64_t totalBytes = 0;
static uint64_t usedBytes = 0;
static uint32_t sdFiles = 0;
static uint64_t sdFree = 0;
static bool usedDirty = true;
static bool markerOk = false;
static bool cardPresent = false;
static bool passive = false;

static bool sdEventsEnabled = false;
static uint8_t lastEventPresent = 0;

static const char kMarker[] = "/.vuesp";

void sdLed(bool on) {
  digitalWrite(2, on ? LOW : HIGH);
}

static uint8_t devReady = 0;
static uint8_t devBusy = 0;
static uint8_t devMounted = 0;
static uint8_t devCs = 0;
static uint8_t devSense = 0;
static uint8_t devPresent = 0;
static uint64_t devTotal = 0;
static uint64_t devUsed = 0;
static uint32_t devFiles = 0;
static uint64_t devFree = 0;
static uint16_t devVersion = 0;
static uint16_t sdVersion = 0;
static uint8_t devPassive = 0;

// Keep the shared Device structure in sync.  The UI and scripts read these
// fields instead of polling /sd/info.
static void updateDevice(bool force = false) {
  const uint8_t ready = mounted ? 1 : 0;
  const uint8_t busy = sdHostBusy() ? 1 : 0;
  const uint8_t mountedNow = mounted ? 1 : 0;
  const uint8_t cs = mounted ? kSdCsPin : 0;
  const uint8_t sense = kSdSensePin;
  const uint8_t present = cardPresent ? 1 : 0;
  const uint8_t passiveNow = passive ? 1 : 0;

  if (!force && ready == devReady && busy == devBusy && mountedNow == devMounted &&
      cs == devCs && sense == devSense && present == devPresent && totalBytes == devTotal &&
      usedBytes == devUsed && sdFiles == devFiles && sdFree == devFree &&
      sdVersion == devVersion && passiveNow == devPassive) {
    return;
  }

  devReady = ready;
  devBusy = busy;
  devMounted = mountedNow;
  devCs = cs;
  devSense = sense;
  devPresent = present;
  devTotal = totalBytes;
  devUsed = usedBytes;
  devFiles = sdFiles;
  devFree = sdFree;
  devVersion = sdVersion;
  devPassive = passiveNow;

  device.sdPassive = passiveNow;
  device.sdReady = ready;
  device.sdBusy = busy;
  device.sdMounted = mountedNow;
  device.sdCs = cs;
  device.sdSense = sense;
  device.sdPresent = present;
  device.sdTotal = totalBytes;
  device.sdUsed = usedBytes;
  device.sdFiles = sdFiles;
  device.sdFree = sdFree;
  device.sdVersion = sdVersion;
  onSendDevice();

#if VUESP_SCRIPT
  if (sdEventsEnabled && present != lastEventPresent) {
    lastEventPresent = present;
    bytecodeService.vm().emitEvent("sd", 1, (int)present);
  }
#endif
}

static bool isMarkerName(const String& name) {
  return name == kMarker || name == ".vuesp" || name.endsWith(kMarker);
}

// A tiny marker file lets us detect card removal without a card-detect GPIO.
// Reading it hits the card; if it fails, the card is gone.
static bool ensureMarker() {
  fs::File file = SDFS.open(kMarker, "r");
  if (file) {
    uint8_t value = 0;
    const bool ok = file.read(&value, 1) == 1 && value == '1';
    file.close();
    if (ok) return true;
  }

  file = SDFS.open(kMarker, "w");
  if (!file) return false;
  const uint8_t value = '1';
  const bool ok = file.write(&value, 1) == 1;
  file.close();
  return ok;
}

static bool sdPresentCheck() {
  if (!mounted) return false;

  if (!markerOk) {
    markerOk = ensureMarker();
    cardPresent = markerOk;
    if (!markerOk) return true;  // read-only card: cannot verify
  }

  fs::File file = SDFS.open(kMarker, "r");
  if (!file) {
    markerOk = ensureMarker();
    cardPresent = markerOk;
    return markerOk;
  }
  uint8_t value = 0;
  const bool ok = file.read(&value, 1) == 1 && value == '1';
  file.close();
  if (!ok) {
    markerOk = ensureMarker();
    cardPresent = markerOk;
    return markerOk;
  }
  cardPresent = true;
  return true;
}

static uint64_t dirStats(const String& path, uint32_t& files) {
  fs::File dir = SDFS.open(path, "r");
  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return 0;
  }

  uint64_t sum = 0;
  fs::File entry = dir.openNextFile();
  while (entry) {
    const String name = entry.name();
    if (isMarkerName(name)) {
      entry.close();
      entry = dir.openNextFile();
      continue;
    }
    if (entry.isDirectory()) {
      sum += dirStats(storage::childPath(path, name), files);
    } else {
      sum += entry.size();
      files++;
    }
    entry.close();
    entry = dir.openNextFile();
  }
  dir.close();
  return sum;
}

// SdFat's freeClusterCount() scans the whole FAT and returns -1 on this card,
// so used space is calculated from the directory tree instead.  The tree walk
// is expensive on a large card: run it on mount, after a mutation and on an
// explicit /sd/info request, never on a timer.
static void updateInfo(bool force) {
  if (!mounted) return;
  if (!force && !usedDirty) return;

  uint32_t files = 0;
  usedBytes = dirStats("/", files);
  sdFiles = files;
  sdFree = totalBytes > usedBytes ? totalBytes - usedBytes : 0;
  usedDirty = false;
}

static void releaseBus() {
  if (!mounted) return;
  SD.end();
  mounted = false;
  active = 0;
  markerOk = false;
  totalBytes = 0;
  usedBytes = 0;
  sdFiles = 0;
  sdFree = 0;
  usedDirty = true;

  pinMode(kSdSck, INPUT);
  pinMode(kSdMiso, INPUT);
  pinMode(kSdMosi, INPUT);
  pinMode(kSdCsPin, INPUT);
  pinMode(kSdSensePin, INPUT_PULLUP);
  sdLed(false);
  updateDevice(true);

#if VUESP_LOG_LEVEL >= 2
  Serial.println("[sd] released");
#endif
}

static bool tryMount() {
  constexpr uint8_t cs = kSdCsPin;
  pinMode(cs, OUTPUT);
  digitalWrite(cs, HIGH);
  delay(5);

  // Probe the volume with SdFat to get the real size without calling
  // freeClusterCount(), which fails on this card.
  uint64_t total = 0;
  {
    SdFat probe;
    if (probe.begin(cs, SD_SCK_MHZ(1))) {
      total = (uint64_t)probe.vol()->clusterCount() * probe.vol()->bytesPerCluster();
    }
    SPI.end();
  }
  delay(5);

  const bool ok = SD.begin(cs, SD_SCK_MHZ(4));
  if (!ok) {
    SD.end();
    pinMode(cs, INPUT);
    return false;
  }

  mounted = true;
  cardPresent = true;
  pinMode(kSdSensePin, INPUT_PULLUP);
  totalBytes = total;
  usedDirty = true;
  markerOk = ensureMarker();
  lastPresent = millis();
  updateInfo(true);
  updateDevice(true);

#if VUESP_LOG_LEVEL >= 2
  Serial.printf("[sd] mounted, cs=%u sense=%u total=%llu used=%llu\n",
                (unsigned)kSdCsPin, (unsigned)kSdSensePin,
                (unsigned long long)totalBytes, (unsigned long long)usedBytes);
#endif
  return true;
}

void setupSD() {
  pinMode(2, OUTPUT);
  sdLed(false);

  passive = device.sdPassive == 1;

  // The card select and the printer sense lines are inputs with pull-ups
  // until the first mount.
  pinMode(kSdCsPin, INPUT_PULLUP);
  pinMode(kSdSensePin, INPUT_PULLUP);
  pinMode(kSdSck, INPUT);
  pinMode(kSdMiso, INPUT);
  pinMode(kSdMosi, INPUT);
  pinMode(kSdSensePin, INPUT_PULLUP);
  updateDevice(true);

  if (passive) {
    // External reader mode: the ESP releases the SD bus and does not mount
    // the card at all.  Switch the mode off to give the card back to the ESP.
#if VUESP_LOG_LEVEL >= 2
    Serial.println("[sd] external reader mode: bus released");
#endif
    return;
  }

  // Mount once at boot so the Device structure has the card state without a
  // UI request.  The printer CS sense still protects the shared bus.
  if (!sdHostBusy() && sdAcquire()) sdRelease();

#if VUESP_LOG_LEVEL >= 2
  Serial.println("[sd] ready");
#endif
}

void loopSD(uint32_t now) {
  if (now - lastCheck < 1000) return;
  lastCheck = now;

  // External reader mode: the ESP never touches the shared SD bus.
  if (passive) {
    if (mounted) releaseBus();
    updateDevice(false);
    sdLed(false);
    return;
  }

  if (mounted && active == 0) {
    if (sdHostBusy()) {
      if (now - lastRelease > 300) {
#if VUESP_LOG_LEVEL >= 2
        Serial.println("[sd] printer owns the bus, release");
#endif
        releaseBus();
      }
    } else if (now - lastPresent > 5000) {
      // The marker read hits the card, so checking it every tick is wasteful.
      lastPresent = now;
      if (!sdPresentCheck()) {
#if VUESP_LOG_LEVEL >= 2
        Serial.println("[sd] card removed, release");
#endif
        releaseBus();
      }
    }
  }

  if (mounted && now - lastInfo > 10000) {
    lastInfo = now;
    updateInfo(false);
  }

  // When the card is inserted later, try to mount it in the background.  This
  // is a state check in the SD module, not a UI poll.
  if (!mounted && !sdHostBusy() && now - lastMountTry > 5000) {
    lastMountTry = now;
    if (sdAcquire()) sdRelease();
  }

  updateDevice(false);
  sdLed(active > 0);
}

bool sdAcquire() {
  if (passive) return false;

  if (mounted) {
    if (!sdPresentCheck()) {
      releaseBus();
      return false;
    }
    active++;
    lastRelease = millis();
    return true;
  }
  if (sdHostBusy()) return false;

  if (tryMount()) {
    active++;
    lastRelease = millis();
    return true;
  }
  return false;
}

void sdRelease() {
  if (active > 0) active--;
  lastRelease = millis();
}

bool sdIsMounted() {
  return mounted;
}

bool sdHostBusy() {
  return digitalRead(kSdSensePin) == LOW;
}

uint8_t sdCsPin() {
  return mounted ? kSdCsPin : 0;
}

uint8_t sdSensePin() {
  return kSdSensePin;
}

bool sdReadInfo(uint64_t& total, uint64_t& used) {
  if (!mounted) return false;
  if (!sdPresentCheck()) {
    releaseBus();
    return false;
  }
  updateInfo(false);
  updateDevice(false);
  total = totalBytes;
  used = usedBytes;
  return true;
}

bool sdFormat(uint8_t fatType) {
  if (!mounted || sdHostBusy()) return false;

  // SdFat chooses FAT16 below 2 GiB and FAT32 at/above it.  Reject a request
  // for the other type before touching the card.
  const bool wantsFat32 = totalBytes >= (uint64_t)0x400000 * 512;
  if ((fatType == 32) != wantsFat32) return false;

  // SdFat's formatter returns false for a mounted volume.  Drop the mount
  // first, format, then mount again so the caller sees a usable empty card.
  SD.end();
  mounted = false;
  active = 0;
  markerOk = false;

  const bool ok = SDFS.format();

  totalBytes = 0;
  usedBytes = 0;
  sdFiles = 0;
  sdFree = 0;
  usedDirty = true;
  cardPresent = ok;
  sdVersion++;
  updateDevice(true);

  // Recreate the marker and refresh the size.  If formatting failed, this
  // also brings the previous volume back.
  tryMount();
  updateDevice(true);

#if VUESP_LOG_LEVEL >= 2
  Serial.printf("[sd] format: %s\n", ok ? "ok" : "failed");
#endif
  return ok;
}

void sdMarkDirty() {
  usedDirty = true;
  lastInfo = 0;
  sdVersion++;
  // Push the version/ready state immediately; the slow directory scan for
  // used space stays in loopSD() and never runs inside an HTTP handler.
  updateDevice(true);
}

void sdEventsStart() {
  sdEventsEnabled = true;
  lastEventPresent = cardPresent ? 1 : 0;
}

// External reader mode: the ESP releases the shared bus and does not mount
// the card.  Switch it off to give the card back to the ESP.
void sdSetPassive(bool on) {
  if (passive == on) return;
  passive = on;

  if (on) {
    releaseBus();
  } else {
    lastMountTry = 0;
  }

  updateDevice(true);
  configStore.write("device", &device, sizeof(device), CONFIG_DEVICE_VERSION);

#if VUESP_LOG_LEVEL >= 2
  Serial.printf("[sd] passive=%u\n", (unsigned)(passive ? 1 : 0));
#endif
}

bool sdIsPassive() {
  return passive;
}
