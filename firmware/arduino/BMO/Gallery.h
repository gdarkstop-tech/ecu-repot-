#pragma once
// Photos kept on BMO's own flash: the FAT part of the partition scheme "16M Flash (3MB APP/9.9MB
// FATFS)". The settings (NVS) live in another part and are never touched. The newest 60 photos
// are kept (about 20 KB each); older ones are removed. Opened the first time a photo is saved or
// shown, not at start-up (the very first time it prepares the storage, which takes a few seconds).
#include <FFat.h>

static const int GALLERY_MAX = 60;
static uint32_t galleryIds[GALLERY_MAX];  // photo numbers, oldest first
static int galleryN = 0;
static int8_t galleryState = 0;  // 0 not opened yet, 1 ready, -1 not available

static String galleryPath(uint32_t id) {
  char b[24];
  snprintf(b, sizeof(b), "/photos/p%06lu.jpg", (unsigned long)id);
  return b;
}

static void galleryAdd(uint32_t id) {  // sorted; keeps the newest GALLERY_MAX
  int i = galleryN;
  while (i > 0 && galleryIds[i - 1] > id) i--;
  if (galleryN == GALLERY_MAX) {
    if (i == 0) return;
    memmove(galleryIds, galleryIds + 1, (i - 1) * sizeof(uint32_t));
    galleryIds[i - 1] = id;
    return;
  }
  memmove(galleryIds + i + 1, galleryIds + i, (galleryN - i) * sizeof(uint32_t));
  galleryIds[i] = id;
  galleryN++;
}

static bool galleryReady() {
  if (galleryState) return galleryState > 0;
  galleryState = -1;
  Serial.println("PHOTOS: opening BMO's photo storage...");
  if (!FFat.begin(true)) {  // true: prepare the FAT part if it is empty (only that part)
    Serial.println("PHOTOS: no storage. Tools > Partition Scheme must be \"16M Flash (3MB APP/9.9MB FATFS)\"");
    return false;
  }
  if (!FFat.exists("/photos")) FFat.mkdir("/photos");
  File dir = FFat.open("/photos");
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    String n = f.name();
    int k = n.lastIndexOf('p');
    if (k >= 0 && n.endsWith(".jpg")) galleryAdd((uint32_t)n.substring(k + 1).toInt());
  }
  galleryState = 1;
  Serial.printf("PHOTOS: %d saved, %u KB free\n", galleryN, (unsigned)((FFat.totalBytes() - FFat.usedBytes()) / 1024));
  return true;
}

static int galleryCount() { return galleryReady() ? galleryN : 0; }

static bool gallerySave(const uint8_t* jpg, size_t len) {
  if (!jpg || !len || !galleryReady()) return false;
  uint32_t id = galleryN ? galleryIds[galleryN - 1] + 1 : 1;
  if (galleryN == GALLERY_MAX) {  // the oldest makes room
    FFat.remove(galleryPath(galleryIds[0]));
    memmove(galleryIds, galleryIds + 1, (GALLERY_MAX - 1) * sizeof(uint32_t));
    galleryN--;
  }
  File f = FFat.open(galleryPath(id), FILE_WRITE);
  size_t written = f ? f.write(jpg, len) : 0;
  if (f) f.close();
  if (written != len) {
    FFat.remove(galleryPath(id));
    Serial.println("PHOTOS: could not save the photo (storage full?)");
    return false;
  }
  galleryAdd(id);
  Serial.printf("PHOTOS: saved as photo %d (%u bytes)\n", galleryN, (unsigned)len);
  return true;
}

static uint8_t* galleryLoad(int index, size_t& len) {  // index 0 = the newest; PSRAM, the caller frees it
  len = 0;
  if (!galleryReady() || index < 0 || index >= galleryN) return nullptr;
  File f = FFat.open(galleryPath(galleryIds[galleryN - 1 - index]));
  if (!f) return nullptr;
  len = f.size();
  uint8_t* b = (uint8_t*)heap_caps_malloc(len ? len : 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (b && f.read(b, len) != len) {
    heap_caps_free(b);
    b = nullptr;
  }
  f.close();
  return b;
}

static bool galleryDelete(int index) {
  if (!galleryReady() || index < 0 || index >= galleryN) return false;
  int k = galleryN - 1 - index;
  FFat.remove(galleryPath(galleryIds[k]));
  memmove(galleryIds + k, galleryIds + k + 1, (galleryN - 1 - k) * sizeof(uint32_t));
  galleryN--;
  return true;
}
