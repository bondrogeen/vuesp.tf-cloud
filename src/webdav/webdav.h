#ifndef VUESP_WEBDAV_H
#define VUESP_WEBDAV_H

#include <stdint.h>

// Minimal WebDAV server for the microSD card.  Runs on port 8080 and uses the
// same Basic Auth credentials as the Vuesp web UI.
void setupWebDav();
void loopWebDav(uint32_t now);

#endif
