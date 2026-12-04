#pragma once
#include "opto.h"

typedef enum { STARTING, PROBING, WRONG_CONTROLLER, READ_ERROR, MEASURED } sample_status_t;

typedef enum {
    OXYGEN, FLAP, FAN, PHASE, RELATIVE_POWER, FULL_LOAD_HOURS,
    TOP, MIDDLE, BOTTOM, MEAN, CHARGE, EXTRA_COUNT
} extra_id_t;
typedef enum { WHOLE_NUMBER, TENTHS, PHASE_TEXT } field_format_t;
typedef struct {
    const char *key, *topic;
    uint16_t address;
    uint8_t length;
    field_format_t format;
} extra_field_t;
extern const extra_field_t extra_fields[EXTRA_COUNT];

typedef struct {
    sample_status_t status;
    opto_protocol_t protocol;
    opto_result_t error;
    uint16_t address;
    bool identified;
    uint16_t id;
    uint8_t hw, sw;
    int16_t boiler_deci_c, flue_deci_c;
    int32_t extra[EXTRA_COUNT];
    const char *issue[EXTRA_COUNT]; // NULL only for a valid measurement after read_extras.

} sample_t;

// Single-topic payload. PHASE_TEXT uses fixed catalog labels or an unknown code in hex.
bool format_extra(extra_id_t id, int32_t raw, char *out, size_t size);
void read_extras(const opto_io_t *io, sample_t *s);
sample_t measure_vitoligno(const opto_io_t *io, opto_protocol_t protocol);
