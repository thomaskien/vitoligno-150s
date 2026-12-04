#include "profile.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t input[128], output[128];
    size_t available, consumed, sent, discards;
} trace_t;

static bool receive(void *ctx, uint8_t *out, size_t count, unsigned timeout)
{
    trace_t *t = ctx;
    assert(timeout > 0 && timeout <= 5000);
    if (t->available - t->consumed < count) return false;
    memcpy(out, t->input + t->consumed, count);
    t->consumed += count;
    return true;
}

static bool send(void *ctx, const uint8_t *bytes, size_t count)
{
    trace_t *t = ctx;
    assert(t->sent + count <= sizeof(t->output));
    memcpy(t->output + t->sent, bytes, count);
    t->sent += count;
    return true;
}

static void discard(void *ctx)
{
    // input is the sequence of future responses, not a pre-filled UART buffer.
    ++((trace_t *)ctx)->discards;
}

static opto_io_t channel(trace_t *t)
{
    return (opto_io_t){.ctx = t, .send = send, .receive = receive, .discard = discard};
}

static void append(trace_t *t, const uint8_t *data, size_t n)
{
    assert(n + t->available <= sizeof(t->input));
    memcpy(t->input + t->available, data, n);
    t->available += n;
}

static void full_p300(void)
{
    // Fixed simulated telegrams including checksum. No production encoder in expectations.
    const uint8_t bytes[] = {5, 6,
        6, 0x41,9,1,1,0,0xf8,4,0x20,0x35,1,2,0x5f,
        6, 0x41,7,1,1,0x0b,0x12,2,0x24,0x02,0x4e,
        6, 0x41,7,1,1,0x0b,0x16,2,0x1d,0x04,0x4d};
    trace_t t = {0};
    append(&t, bytes, sizeof(bytes));
    opto_io_t io = channel(&t);
    sample_t s = measure_vitoligno(&io, OPTO_P300);
    assert(s.status == MEASURED && s.id == 0x2035 && s.hw == 1 && s.sw == 2);
    assert(s.boiler_deci_c == 548 && s.flue_deci_c == 1053);
    const uint8_t expected[] = {4,0x16,0,0,
        0x41,5,0,1,0,0xf8,4,2,6,
        0x41,5,0,1,0x0b,0x12,2,0x25,6,
        0x41,5,0,1,0x0b,0x16,2,0x29,6};
    assert(t.sent == sizeof(expected) && !memcmp(t.output, expected, sizeof(expected)));
}

static void full_kw(void)
{
    trace_t t = {0};
    const uint8_t bytes[] = {5,0x20,0x35,3,7, 5,0xf6,0xff, 5,0x10,0x01};
    append(&t, bytes, sizeof(bytes));
    opto_io_t io = channel(&t);
    sample_t s = measure_vitoligno(&io, OPTO_KW);
    assert(s.status == MEASURED && s.hw == 3 && s.sw == 7);
    assert(s.boiler_deci_c == -10 && s.flue_deci_c == 272 && t.discards == 4);
    const uint8_t expected[] = {4, 1,0xf7,0,0xf8,4, 1,0xf7,0x0b,0x12,2, 1,0xf7,0x0b,0x16,2};
    assert(t.sent == sizeof(expected) && !memcmp(t.output, expected, sizeof(expected)));
}

static void failed_profile(void)
{
    trace_t t = {0};
    opto_io_t io = channel(&t);
    sample_t s = measure_vitoligno(&io, OPTO_P300);
    assert(s.status == READ_ERROR && s.error == OPTO_ENQ_TIMEOUT && !s.identified && t.sent == 1);
    const uint8_t wrong[] = {5,0x20,0xc5,1,0x28};
    append(&t, wrong, sizeof(wrong));
    s = measure_vitoligno(&io, OPTO_KW);
    assert(s.status == WRONG_CONTROLLER && s.id == 0x20c5 && t.sent == 7);
    const uint8_t partial[] = {5,0x20,0x35,1,0, 5,0x30,0x01, 5,0xe2};
    append(&t, partial, sizeof(partial));
    s = measure_vitoligno(&io, OPTO_KW);
    assert(s.status == READ_ERROR && s.identified && s.address == 0x0b16);
    assert(s.error == OPTO_REPLY_TIMEOUT);
}

static void reply_faults(void)
{
    const uint8_t good[] = {6,0x41,7,1,1,0x55,0x25,2,7,1,0x8d};
    for (unsigned i = 0; i < 6; ++i) {
        trace_t t = {0};
        opto_io_t io = channel(&t);
        append(&t, good, sizeof(good));
        uint8_t out[2] = {0xaa,0xaa};
        opto_result_t want = OPTO_OK;
        switch (i) {
        case 0: break;
        case 1: t.input[0] = 0x15; want = OPTO_ACK; break;
        case 2: t.input[10]--; want = OPTO_CHECKSUM; break;
        case 3: t.input[6]++; t.input[10]++; want = OPTO_MISMATCH; break;
        case 4: t.available--; want = OPTO_REPLY_TIMEOUT; break;
        case 5: t.input[2] = 0xff; want = OPTO_FRAME; break;
        }
        assert(opto_read(&io, OPTO_P300, 0x5525, out, 2) == want);
        if (want == OPTO_OK) assert(out[0] == 7 && out[1] == 1);
        else assert(out[0] == 0xaa && out[1] == 0xaa);
        if (want == OPTO_CHECKSUM) assert(t.output[t.sent-1] == 0x15);
        assert(opto_read(&io, OPTO_P300, 0, out, OPTO_MAX_READ + 1) == OPTO_ARGUMENT);
    }
    trace_t t = {0};
    opto_io_t io = channel(&t);
    const uint8_t bad_sync[] = {5, 0x15};
    append(&t, bad_sync, sizeof(bad_sync));
    assert(opto_begin(&io, OPTO_P300) == OPTO_SYNC);
}

static void extended_reads(void)
{
    // One 29-byte block as served by the P300 controller, followed by its checksum.
    trace_t t = {0};
    uint8_t frame[38] = {6,0x41,34,1,1,0xa3,0x0b,29};
    for (unsigned i=0; i<29; ++i) frame[8+i] = i;
    for (unsigned i=2; i<37; ++i) frame[37] += frame[i];
    append(&t, frame, sizeof(frame));
    opto_io_t io = channel(&t);
    uint8_t out[OPTO_MAX_READ];
    assert(opto_read(&io, OPTO_P300, 0xa30b, out, 29) == OPTO_OK);
    assert(!memcmp(out, frame+8, 29) && t.output[t.sent-1] == 6);

    const uint8_t kw[] = {5,0, 5,0x51,0, 5,40, 5,0x4c,4, 5,0x6c,0, 5,99, 5,0x03,0x0c,
                          5,3, 5,0xfa,2, 5,0x2a,2, 5,0, 5,0xae,1, 5,0x30,2, 5,42};
    t = (trace_t){0};
    append(&t, kw, sizeof(kw));
    sample_t sample = {.status=MEASURED,.protocol=OPTO_KW};
    read_extras(&io, &sample);
    const int32_t expected[] = {81,40,1100,108,99,3075,762,554,430,560,42};
    for (unsigned i=0; i<EXTRA_COUNT; ++i)
        assert(!sample.issue[i] && sample.extra[i] == expected[i]);
    assert(t.consumed == sizeof(kw));
    const uint16_t registers[] = {0x0834,0x0b18,0x0b1b,0x0b1e,0x5158,0x0b20,0x5104,
                                  0x5800,0x0810,0x0812,0x0835,0x0820,0x0826,0x5112};
    assert(t.sent == sizeof(registers)/sizeof(*registers)*5);
    for (size_t i=0; i<sizeof(registers)/sizeof(*registers); ++i) {
        const uint8_t *request = t.output + i*5;
        assert(request[0]==1 && request[1]==0xf7);
        assert((request[2]<<8 | request[3]) == registers[i]);
    }
    char text[48];
    assert(format_extra(PHASE, sample.extra[PHASE], text, sizeof(text)) && !strcmp(text,"Kessel Lastbetrieb"));
    assert(format_extra(PHASE, 0x192, text, sizeof(text)) && !strcmp(text,"Kessel Holz nachlegen"));
    assert(format_extra(PHASE, 0x9876, text, sizeof(text)) && !strcmp(text,"0x9876"));
    assert(!format_extra(PHASE, 0x6c, text, 2));
    assert(format_extra(RELATIVE_POWER, sample.extra[RELATIVE_POWER], text, sizeof(text)) && !strcmp(text,"99"));
    assert(format_extra(FULL_LOAD_HOURS, sample.extra[FULL_LOAD_HOURS], text, sizeof(text)) && !strcmp(text,"3075"));

    // Missing sensor, invalid position, zero RPM, and explicitly absent buffer.
    t = (trace_t){0};
    const uint8_t missing[] = {5,6, 5,255, 5,0,0, 5,0x32,0, 5,255, 5,0xfe,0xff, 5,0};
    append(&t, missing, sizeof(missing));
    read_extras(&io, &sample);
    assert(!strcmp(sample.issue[0],"sensor_unavailable") && !strcmp(sample.issue[1],"invalid_value"));
    assert(!sample.issue[FAN] && sample.extra[FAN] == 0);
    assert(!sample.issue[PHASE] && sample.extra[PHASE]==0x32);
    assert(!strcmp(sample.issue[RELATIVE_POWER], "invalid_value"));
    assert(!sample.issue[FULL_LOAD_HOURS] && sample.extra[FULL_LOAD_HOURS]==65534);
    for (unsigned i=TOP; i<EXTRA_COUNT; ++i) assert(!strcmp(sample.issue[i],"not_configured"));
    assert(t.consumed == sizeof(missing) && sample.status == MEASURED);

    // A P300 register rejection must preserve the main pair and allow later fields
    // after a fresh identity check. The remaining absent packets force a clean stop.
    t = (trace_t){0};
    const uint8_t recover[] = {
        6,0x41,6,1,1,0x08,0x34,1,0,0x45, // O2 sensor OK
        0x15,                              // O2 register rejected
        5,6, 6,0x41,9,1,1,0,0xf8,4,0x20,0x35,1,2,0x5f,
        6,0x41,6,1,1,0x0b,0x1b,1,0x28,0x57
    };
    append(&t, recover, sizeof(recover));
    sample = (sample_t){.status=MEASURED,.protocol=OPTO_P300,.boiler_deci_c=690,.flue_deci_c=1291};
    read_extras(&io, &sample);
    assert(sample.status==MEASURED && sample.boiler_deci_c==690 && sample.flue_deci_c==1291);
    assert(!strcmp(sample.issue[0],"expected_ack") && !sample.issue[1] && sample.extra[1]==40);
    assert(!strcmp(sample.issue[2],"reply_timeout") && !strcmp(sample.issue[3],"lost_session"));
    t = (trace_t){0};
    read_extras(&io, &sample);
    assert(sample.status == MEASURED && !strcmp(sample.issue[0],"lost_session"));
}

int main(void)
{
    full_p300();
    full_kw();
    failed_profile();
    reply_faults();
    extended_reads();
    puts("P300, KW, controller identity, temperatures and error handling passed");
}
