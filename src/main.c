#include "network.h"
#include "esp_timer.h"
#include "driver/uart.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum { OPTICAL_UART = UART_NUM_2, RX_GPIO = 16, TX_GPIO = 17 };
static uint32_t received;

static bool uart_send(void *unused, const uint8_t *bytes, size_t count)
{
    (void)unused;
    return uart_write_bytes(OPTICAL_UART, bytes, count) == (int)count &&
           uart_wait_tx_done(OPTICAL_UART, pdMS_TO_TICKS(100)) == ESP_OK;
}

static bool uart_receive(void *unused, uint8_t *bytes, size_t count, unsigned timeout_ms)
{
    (void)unused;
    int n = uart_read_bytes(OPTICAL_UART, bytes, count, pdMS_TO_TICKS(timeout_ms));
    if (n > 0) received += n;
    return n == (int)count;
}

static void uart_discard(void *unused)
{
    (void)unused;
    uart_flush_input(OPTICAL_UART);
}

void app_main(void)
{
    if (!network_start()) return;
    const uart_config_t cfg = {
        .baud_rate = 4800, .data_bits = UART_DATA_8_BITS, .parity = UART_PARITY_EVEN,
        .stop_bits = UART_STOP_BITS_2, .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    ESP_ERROR_CHECK(uart_driver_install(OPTICAL_UART, 512, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(OPTICAL_UART, &cfg));
    ESP_ERROR_CHECK(uart_set_pin(OPTICAL_UART, TX_GPIO, RX_GPIO, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
    // KW expects the response very shortly after its single-byte ENQ.
    ESP_ERROR_CHECK(uart_set_rx_full_threshold(OPTICAL_UART, 1));
    const opto_io_t io = {.send = uart_send, .receive = uart_receive, .discard = uart_discard};
    opto_protocol_t protocol = OPTO_P300;
    for (;;) {
        int64_t cycle_start = esp_timer_get_time();
        network_sample((sample_t){.status = PROBING, .protocol = protocol}, received);
        sample_t sample = measure_vitoligno(&io, protocol);
        if (sample.status == MEASURED) read_extras(&io, &sample);
        network_sample(sample, received);
        int64_t next_cycle = sample.status == MEASURED ? cycle_start + 60000000
                                                        : esp_timer_get_time() + 10000000;
        if (!sample.identified) protocol = protocol == OPTO_P300 ? OPTO_KW : OPTO_P300;
        int64_t delay_ms = (next_cycle - esp_timer_get_time()) / 1000;
        if (delay_ms > 0) vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}
