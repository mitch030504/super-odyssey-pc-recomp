// Nextendo Network's pinned TLS roots (docs/NEXTENDO.md, B2): the only certificates the client's trust store accepts.
// The two SHA-256 fingerprints are the ones published in Nextendo's integration guide; they are over the DER of
// data/nextendo/nextendo-network-ca.pem and data/nextendo/nextendo-npln-class2-ca-g3.pem.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "tls.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const uint8_t nextendo_root_pins[2][32];

// data/nextendo (next to the executable, or in the checkout like the runtime's other data files), loaded as a pinned
// trust store. NULL with a short reason in why on failure.
TlsTrust *nextendo_trust_load(char *why, size_t why_size);

#ifdef __cplusplus
}
#endif
