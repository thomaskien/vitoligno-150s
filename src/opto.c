#include "opto.h"
#include <string.h>

enum { EOT = 0x04, ENQ = 0x05, ACK = 0x06, NACK = 0x15, REPLY_MS = 1200 };

const char *opto_result_name(opto_result_t result)
{
    static const char *const names[] = {
        "ok", "invalid_argument", "uart_tx_failed", "no_enq", "sync_failed",
        "reply_timeout", "expected_ack", "bad_frame", "bad_checksum", "unexpected_reply"
    };
    return (unsigned)result < sizeof(names) / sizeof(*names) ? names[result] : "unknown";
}

static opto_result_t wait_enq(const opto_io_t *io)
{
    uint8_t byte;
    // Do not keep waiting indefinitely on an inverted input or a noisy line.
    for (unsigned i = 0; i < 16; ++i) {
        if (!io->receive(io->ctx, &byte, 1, i == 0 ? 4200 : 150)) break;
        if (byte == ENQ) return OPTO_OK;
    }
    return OPTO_ENQ_TIMEOUT;
}

static bool send_byte(const opto_io_t *io, uint8_t byte)
{
    return io->send(io->ctx, &byte, 1);
}

opto_result_t opto_begin(const opto_io_t *io, opto_protocol_t protocol)
{
    static const uint8_t sync[] = {0x16, 0, 0};
    uint8_t byte;
    io->discard(io->ctx);
    if (!send_byte(io, EOT)) return OPTO_TX;
    if (protocol == OPTO_KW) return OPTO_OK;
    if (protocol != OPTO_P300) return OPTO_ARGUMENT;
    opto_result_t result = wait_enq(io);
    if (result != OPTO_OK) return result;
    if (!io->send(io->ctx, sync, sizeof(sync))) return OPTO_TX;
    if (!io->receive(io->ctx, &byte, 1, REPLY_MS) || byte != ACK) return OPTO_SYNC;
    return OPTO_OK;
}

static uint8_t checksum(const uint8_t *bytes, size_t size)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < size; ++i) sum += bytes[i];
    return sum;
}

static opto_result_t read_p300(const opto_io_t *io, uint16_t address, uint8_t *out, uint8_t n)
{
    uint8_t request[] = {0x41, 5, 0, 1, address >> 8, (uint8_t)address, n, 0};
    request[7] = checksum(request + 1, 6);
    if (!io->send(io->ctx, request, sizeof(request))) return OPTO_TX;

    uint8_t ack, header[2], body[5 + OPTO_MAX_READ + 1];
    if (!io->receive(io->ctx, &ack, 1, REPLY_MS)) return OPTO_REPLY_TIMEOUT;
    if (ack != ACK) return OPTO_ACK;
    if (!io->receive(io->ctx, header, 2, REPLY_MS)) return OPTO_REPLY_TIMEOUT;
    if (header[0] != 0x41 || header[1] < 5 || header[1] > 5 + OPTO_MAX_READ) return OPTO_FRAME;
    uint8_t length = header[1];
    if (!io->receive(io->ctx, body, length + 1, REPLY_MS)) return OPTO_REPLY_TIMEOUT;
    if ((uint8_t)(length + checksum(body, length)) != body[length]) {
        return send_byte(io, NACK) ? OPTO_CHECKSUM : OPTO_TX;
    }
    if (!send_byte(io, ACK)) return OPTO_TX;
    if (length != 5 + n || body[0] != 1 || body[1] != 1 ||
        body[2] != request[4] || body[3] != request[5] || body[4] != n)
        return OPTO_MISMATCH;
    memcpy(out, body + 5, n);
    return OPTO_OK;
}

opto_result_t opto_read(const opto_io_t *io, opto_protocol_t protocol, uint16_t address,
                        uint8_t *value, size_t count)
{
    if (!value || count == 0 || count > OPTO_MAX_READ) return OPTO_ARGUMENT;
    if (protocol == OPTO_P300) return read_p300(io, address, value, (uint8_t)count);
    if (protocol != OPTO_KW) return OPTO_ARGUMENT;
    io->discard(io->ctx);
    opto_result_t result = wait_enq(io);
    if (result != OPTO_OK) return result;
    uint8_t request[] = {1, 0xf7, address >> 8, (uint8_t)address, (uint8_t)count};
    uint8_t buffer[OPTO_MAX_READ];
    if (!io->send(io->ctx, request, sizeof(request))) return OPTO_TX;
    if (!io->receive(io->ctx, buffer, count, REPLY_MS)) return OPTO_REPLY_TIMEOUT;
    memcpy(value, buffer, count);
    return OPTO_OK;
}
