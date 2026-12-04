#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { OPTO_MAX_READ = 32 };

typedef enum { OPTO_P300, OPTO_KW } opto_protocol_t;
typedef enum {
    OPTO_OK, OPTO_ARGUMENT, OPTO_TX, OPTO_ENQ_TIMEOUT, OPTO_SYNC,
    OPTO_REPLY_TIMEOUT, OPTO_ACK, OPTO_FRAME, OPTO_CHECKSUM, OPTO_MISMATCH
} opto_result_t;

typedef struct {
    void *ctx;
    bool (*send)(void *, const uint8_t *, size_t);
    bool (*receive)(void *, uint8_t *, size_t, unsigned timeout_ms);
    void (*discard)(void *);
} opto_io_t;

const char *opto_result_name(opto_result_t result);
opto_result_t opto_begin(const opto_io_t *io, opto_protocol_t protocol);
opto_result_t opto_read(const opto_io_t *io, opto_protocol_t protocol, uint16_t address,
                        uint8_t *value, size_t count);
