/* SPDX-License-Identifier: GPL-3.0-only
 * Ecotronic-Register und Betriebsphasen aus vitohome, siehe NOTICE.md.
 */
#include "profile.h"
#include <inttypes.h>
#include <stdio.h>

static int16_t signed_le(const uint8_t bytes[2])
{
    int raw = bytes[0] | ((int)bytes[1] << 8);
    return (int16_t)(raw < 0x8000 ? raw : raw - 65536);
}

static sample_t identify_vitoligno(const opto_io_t *io, opto_protocol_t protocol)
{
    sample_t s = {.status = READ_ERROR, .protocol = protocol};
    s.error = opto_begin(io, protocol);
    if (s.error != OPTO_OK) return s;
    uint8_t data[4];
    s.address = 0x00f8;
    s.error = opto_read(io, protocol, s.address, data, 4);
    if (s.error != OPTO_OK) return s;
    s.identified = true;
    s.id = (uint16_t)(data[0] << 8 | data[1]);
    s.hw = data[2];
    s.sw = data[3];
    if (s.id != 0x2035) {
        s.status = WRONG_CONTROLLER;
        return s;
    }
    s.address = 0;
    s.status = PROBING;
    return s;
}

sample_t measure_vitoligno(const opto_io_t *io, opto_protocol_t protocol)
{
    sample_t s = identify_vitoligno(io, protocol);
    if (s.status != PROBING) return s;
    s.status = READ_ERROR;
    uint8_t data[2];
    s.address = 0x0b12;
    s.error = opto_read(io, protocol, s.address, data, 2);
    if (s.error != OPTO_OK) return s;
    s.boiler_deci_c = signed_le(data);
    s.address = 0x0b16;
    s.error = opto_read(io, protocol, s.address, data, 2);
    if (s.error != OPTO_OK) return s;
    s.flue_deci_c = signed_le(data);
    s.status = MEASURED;
    s.address = 0;
    return s;
}

const extra_field_t extra_fields[EXTRA_COUNT] = {
    [OXYGEN]          = {"oxygen_pct", "restsauerstoff", 0x0b18, 2, TENTHS},
    [FLAP]            = {"flap_pct", "sekundaerluftklappe", 0x0b1b, 1, WHOLE_NUMBER},
    [FAN]             = {"fan_rpm", "geblaese_ist", 0x0b1e, 2, WHOLE_NUMBER},
    [PHASE]           = {"operating_phase", "betriebsphase", 0x5158, 2, PHASE_TEXT},
    [RELATIVE_POWER]  = {"relative_power_pct", "relative_leistung", 0x0b20, 1, WHOLE_NUMBER},
    [FULL_LOAD_HOURS] = {"full_load_hours", "volllaststunden", 0x5104, 2, WHOLE_NUMBER},
    [TOP]             = {"buffer_top_c", "puffertemperatur_oben", 0x0810, 2, TENTHS},
    [MIDDLE]          = {"buffer_middle_c", "puffertemperatur_mitte", 0x0812, 2, TENTHS},
    [BOTTOM]          = {"buffer_bottom_c", "puffertemperatur_unten", 0x0820, 2, TENTHS},
    [MEAN]            = {"buffer_mean_c", "puffertemperatur_mittel", 0x0826, 2, TENTHS},
    [CHARGE]          = {"buffer_charge_pct", "pufferladezustand", 0x5112, 1, WHOLE_NUMBER},
};

// Ecotronic_100 / Ecotronic_Kessel_Gesamtstatus, register 0x5158.
static const char *phase_name(uint16_t code)
{
    switch (code) {
    case 0x0032: return "Kessel aus";
    case 0x0064: return "Kessel Luftklappen nullen";
    case 0x0065: return "Kessel Brennraum spülen";
    case 0x0066: return "Kessel Dosierbehälter füllen";
    case 0x0067: return "Kessel Schnecke füllen";
    case 0x0068: return "Kessel Feuerraum füllen";
    case 0x0069: return "Kessel Zünden";
    case 0x006A: return "Kessel Zünden Glutstock";
    case 0x006B: return "Kessel Zünden Nachfüllen";
    case 0x006C: return "Kessel Lastbetrieb";
    case 0x006D: return "Kessel Nachlauf";
    case 0x006E: return "Kessel Standby";
    case 0x006F: return "Kessel Leerfahren";
    case 0x0073: return "Kessel Einschubrohr warm";
    case 0x0074: return "Kessel Rostreinigung";
    case 0x0075: return "Kessel Tagesbehälter leer";
    case 0x0076: return "Kessel Sonde automatisch abgleichen";
    case 0x0077: return "Kessel Aschebehälter voll";
    case 0x0078: return "Kessel Messbetrieb";
    case 0x0082: return "Restwärmenutzung";
    case 0x008C: return "Wärme abführen";
    case 0x00A0: return "Brenner";
    case 0x00BE: return "Ventile schliessen";
    case 0x00C8: return "Wärmeentnahme Puffer";
    case 0x012C: return "Freigabe zusätzlicher Kessel";
    case 0x0190: return "Kessel Anheizen";
    case 0x0191: return "Kessel Nachlegen erlaubt";
    case 0x0192: return "Kessel Holz nachlegen";
    default: return NULL;
    }
}

bool format_extra(extra_id_t id, int32_t raw, char *out, size_t size)
{
    int n;
    switch (extra_fields[id].format) {
    case PHASE_TEXT: {
        const char *label = phase_name((uint16_t)raw);
        n = label ? snprintf(out, size, "%s", label)
                  : snprintf(out, size, "0x%04X", (unsigned)(uint16_t)raw);
        break;
    }
    case TENTHS:
        n = snprintf(out, size, "%.1f", raw / 10.0);
        break;
    default:
        n = snprintf(out, size, "%" PRId32, raw);
        break;
    }
    return n >= 0 && (size_t)n < size;
}

void read_extras(const opto_io_t *io, sample_t *s)
{
    if (s->status != MEASURED) return;
    bool resync = false;
    bool no_buffer = false;
    for (unsigned i = 0; i < EXTRA_COUNT; ++i) {
        const extra_field_t *f = &extra_fields[i];
        if (resync) {
            sample_t check = identify_vitoligno(io, s->protocol);
            if (check.status != PROBING) {
                for (; i < EXTRA_COUNT; ++i) s->issue[i] = "lost_session";
                return;
            }
            resync = false;
        }
        // A missing diagnostic register does not by itself invalidate the measurement.
        // On a failed transaction, re-identify before continuing on the optical link.
        uint8_t data[2];
        uint16_t diagnostic = 0;
        if (i == OXYGEN) diagnostic = 0x0834;
        if (i == TOP) diagnostic = 0x5800;
        if (i == BOTTOM && !no_buffer) diagnostic = 0x0835;
        if (diagnostic) {
            opto_result_t status = opto_read(io, s->protocol, diagnostic, data, 1);
            if (status != OPTO_OK) {
                if (identify_vitoligno(io, s->protocol).status != PROBING) {
                    for (; i < EXTRA_COUNT; ++i) s->issue[i] = "lost_session";
                    return;
                }
            } else if (i == TOP) {
                no_buffer = data[0] == 0;
            } else if (data[0] == 1 || data[0] == 2 || data[0] == 6) {
                s->issue[i] = "sensor_unavailable";
                continue;
            }
        }
        if (i >= TOP && no_buffer) {
            s->issue[i] = "not_configured";
            continue;
        }
        opto_result_t result = opto_read(io, s->protocol, f->address, data, f->length);
        if (result != OPTO_OK) {
            s->issue[i] = opto_result_name(result);
            resync = true;
            continue;
        }
        unsigned raw = f->length == 1 ? data[0] : data[0] | ((unsigned)data[1] << 8);
        bool temperature = i >= TOP && i <= MEAN;
        int32_t value = temperature ? signed_le(data) : (int32_t)raw;
        if ((raw == 0xffff && i != FULL_LOAD_HOURS) || (temperature && (value < -500 || value > 1500)) ||
            ((i == FLAP || i == CHARGE || i == RELATIVE_POWER) && value > 100) || (i == OXYGEN && value > 1000)) {
            s->issue[i] = "invalid_value";
        } else {
            s->extra[i] = value;
            s->issue[i] = NULL;
        }
    }
}
