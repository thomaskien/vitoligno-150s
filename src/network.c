#include "network.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "mbedtls/base64.h"
#include "mqtt_client.h"
#include "nvs_flash.h"

#define ROOT "vitoligno150s"
static const char *TAG = "vitoligno";
static esp_mqtt_client_handle_t mqtt;
static esp_netif_t *station;
static TaskHandle_t publisher;
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static struct {
    sample_t sample;
    uint32_t rx, seq;
    int64_t taken_us;
    bool connected;
} shared;
static char web_auth[128], ca_pem[4096], ntp_host[128];

void network_sample(sample_t sample, uint32_t rx_bytes)
{
    portENTER_CRITICAL(&lock);
    shared.sample = sample;
    shared.rx = rx_bytes;
    shared.taken_us = esp_timer_get_time();
    ++shared.seq;
    portEXIT_CRITICAL(&lock);
    xTaskNotifyGive(publisher);
}

typedef struct {
    char json[1536];
    char extra[EXTRA_COUNT][48];
    char boiler[16], flue[16];
    bool measured;
} telemetry_t;

static bool snapshot(telemetry_t *message)
{
    portENTER_CRITICAL(&lock);
    sample_t s = shared.sample;
    uint32_t seq = shared.seq, rx = shared.rx;
    int64_t taken = shared.taken_us;
    bool connected = shared.connected;
    portEXIT_CRITICAL(&lock);
    int64_t now = esp_timer_get_time();
    int64_t age = (now - taken) / 1000000;
    static const char *const names[] = {"starting", "probing", "wrong_controller", "read_error", "measured"};
    const char *status = names[s.status];
    if (s.status == MEASURED && age > 75) status = "stale";
    char id[12] = "null", hw[8] = "null", sw[8] = "null";
    char addr[12] = "null";
    if (s.identified) {
        snprintf(id, sizeof(id), "\"0x%04X\"", s.id);
        snprintf(hw, sizeof(hw), "%u", s.hw);
        snprintf(sw, sizeof(sw), "%u", s.sw);
    }
    message->measured = s.status == MEASURED && age <= 75;
    if (message->measured) {
        snprintf(message->boiler, sizeof(message->boiler), "%.1f", s.boiler_deci_c / 10.0);
        snprintf(message->flue, sizeof(message->flue), "%.1f", s.flue_deci_c / 10.0);
    }
    // Each fixed key is below 20 bytes and every issue is a static protocol/status name.
    char extra_json[512] = "", issues[512] = "";
    size_t used = 0, issue_used = 0;
    for (unsigned i = 0; i < EXTRA_COUNT; ++i) {
        const extra_field_t *f = &extra_fields[i];
        char *value = message->extra[i];
        bool valid = message->measured && !s.issue[i];
        if (valid) {
            if (!format_extra(i, s.extra[i], value, sizeof(message->extra[i]))) return false;
        } else {
            strcpy(value, "null");
        }
        // Phase labels are fixed strings from the Ecotronic catalog.
        const char *quote = valid && f->format == PHASE_TEXT ? "\"" : "";
        int n = snprintf(extra_json + used, sizeof(extra_json) - used, ",\"%s\":%s%s%s",
                         f->key, quote, value, quote);
        if (n < 0 || (size_t)n >= sizeof(extra_json) - used) return false;
        used += n;
        if (message->measured && s.issue[i]) {
            n = snprintf(issues + issue_used, sizeof(issues) - issue_used, "%s\"%s\":\"%s\"",
                         issue_used ? "," : "", f->key, s.issue[i]);
            if (n < 0 || (size_t)n >= sizeof(issues) - issue_used) return false;
            issue_used += n;
        }
    }
    if (s.address) snprintf(addr, sizeof(addr), "\"0x%04X\"", s.address);
    esp_netif_ip_info_t ip = {0};
    esp_netif_get_ip_info(station, &ip);
    wifi_ap_record_t ap;
    char rssi[8] = "null";
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK)
        snprintf(rssi, sizeof(rssi), "%d", ap.rssi);
    int size = snprintf(message->json, sizeof(message->json),
             "{\"seq\":%" PRIu32 ",\"uptime_s\":%" PRId64 ",\"age_s\":%" PRId64
             ",\"status\":\"%s\",\"protocol\":\"%s\",\"controller_id\":%s,\"hw\":%s,\"sw\":%s,"
             "\"boiler_c\":%s,\"flue_c\":%s,\"error\":\"%s\",\"address\":%s,\"rx_bytes\":%" PRIu32
             "%s,\"optional_errors\":{%s},\"firmware\":\"%s\",\"mqtt_online\":%s,\"wifi_rssi_dbm\":%s,\"ip\":\"" IPSTR "\"}",
             seq, now / 1000000, age, status, s.protocol == OPTO_KW ? "KW" : "P300",
             id, hw, sw, message->measured ? message->boiler : "null",
             message->measured ? message->flue : "null", opto_result_name(s.error), addr, rx,
             extra_json, issues, esp_app_get_description()->version, connected ? "true" : "false", rssi, IP2STR(&ip.ip));
    return size > 0 && (size_t)size < sizeof(message->json) && connected;
}

static void publish_task(void *unused)
{
    (void)unused;
    telemetry_t message;
    for (;;) {
        bool changed = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(15000)) != 0;
        if (snapshot(&message)) {
            // QoS 0 avoids replaying queued, outdated readings after a broker outage.
            esp_mqtt_client_publish(mqtt, ROOT "/state", message.json, 0, 0, false);
            if (changed && message.measured) {
                esp_mqtt_client_publish(mqtt, ROOT "/kesseltemperatur", message.boiler, 0, 0, false);
                esp_mqtt_client_publish(mqtt, ROOT "/abgastemperatur", message.flue, 0, 0, false);
                for (unsigned i = 0; i < EXTRA_COUNT; ++i) {
                    char topic[64];
                    int n = snprintf(topic, sizeof(topic), ROOT "/%s", extra_fields[i].topic);
                    if (n > 0 && (size_t)n < sizeof(topic))
                        esp_mqtt_client_publish(mqtt, topic, message.extra[i], 0, 0, false);
                }
            }
        }
    }
}

static void mqtt_event(void *arg, esp_event_base_t base, int32_t event_id, void *data)
{
    (void)arg; (void)base; (void)data;
    if (event_id != MQTT_EVENT_CONNECTED && event_id != MQTT_EVENT_DISCONNECTED) return;
    bool online = event_id == MQTT_EVENT_CONNECTED;
    if (online) esp_mqtt_client_publish(mqtt, ROOT "/availability", "online", 0, 1, true);
    portENTER_CRITICAL(&lock);
    shared.connected = online;
    portEXIT_CRITICAL(&lock);
    xTaskNotifyGive(publisher);
}

static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)data;
    if (base == WIFI_EVENT && (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        esp_wifi_connect();
    }
}

static esp_err_t view(httpd_req_t *req)
{
    char supplied[sizeof(web_auth)];
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (httpd_req_get_hdr_value_str(req, "Authorization", supplied, sizeof(supplied)) != ESP_OK ||
        strcmp(web_auth, supplied) != 0) {
        httpd_resp_set_status(req, "401 Unauthorized");
        httpd_resp_set_hdr(req, "WWW-Authenticate", "Basic realm=\"Vitoligno\"");
        return httpd_resp_send(req, NULL, 0);
    }
    if (strcmp(req->uri, "/state") == 0) {
        telemetry_t message;
        snapshot(&message);
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, message.json);
    }
    extern const char page_start[] asm("_binary_status_html_start");
    extern const char page_end[] asm("_binary_status_html_end");
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, page_start, page_end - page_start);
}

static void get_string(nvs_handle_t config, const char *key, char *out, size_t size)
{
    esp_err_t err = nvs_get_str(config, key, out, &size);
    if (err == ESP_ERR_NVS_NOT_FOUND) out[0] = 0;
    else ESP_ERROR_CHECK(err);
}

bool network_start(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nvs_flash_init_partition("opto_cfg"));
    nvs_handle_t conf;
    esp_err_t err = nvs_open_from_partition("opto_cfg", "network", NVS_READONLY, &conf);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGE(TAG, "Netzwerkkonfiguration fehlt: opto_cfg vor dem Einsatz provisionieren");
        return false;
    }
    ESP_ERROR_CHECK(err);
    char ssid[33], wifi_pass[65], uri[256], user[65], pass[129], web_pass[65];
    get_string(conf, "ssid", ssid, sizeof(ssid));
    get_string(conf, "wifi_pass", wifi_pass, sizeof(wifi_pass));
    get_string(conf, "mqtt_uri", uri, sizeof(uri));
    get_string(conf, "mqtt_user", user, sizeof(user));
    get_string(conf, "mqtt_pass", pass, sizeof(pass));
    get_string(conf, "web_pass", web_pass, sizeof(web_pass));
    get_string(conf, "ca_pem", ca_pem, sizeof(ca_pem));
    get_string(conf, "ntp_host", ntp_host, sizeof(ntp_host));
    nvs_close(conf);
    if (!*ssid || (strncmp(uri, "mqtt://", 7) && strncmp(uri, "mqtts://", 8))) {
        ESP_LOGE(TAG, "Ungueltige Netzwerkkonfiguration");
        return false;
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    station = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(esp_netif_set_hostname(station, "vitoligno-150s"));
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
    wifi_config_t cfg = {0};
    memcpy(cfg.sta.ssid, ssid, strlen(ssid));
    memcpy(cfg.sta.password, wifi_pass, strlen(wifi_pass));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    if (*ntp_host) {
        esp_sntp_config_t time_config = ESP_NETIF_SNTP_DEFAULT_CONFIG(ntp_host);
        ESP_ERROR_CHECK(esp_netif_sntp_init(&time_config));
    }
    esp_mqtt_client_config_t broker = {
        .broker.address.uri = uri,
        .credentials.username = *user ? user : NULL,
        .credentials.authentication.password = *pass ? pass : NULL,
        .session.last_will = {.topic = ROOT "/availability", .msg = "offline", .qos = 1, .retain = true},
        .session.keepalive = 20,
    };
    if (strncmp(uri, "mqtts://", 8) == 0) {
        if (*ca_pem) broker.broker.verification.certificate = ca_pem;
        else broker.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
    }
    mqtt = esp_mqtt_client_init(&broker);
    ESP_ERROR_CHECK(mqtt ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(xTaskCreate(publish_task, "telemetry", 7168, NULL, 4, &publisher) == pdPASS
                    ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_mqtt_client_register_event(mqtt, ESP_EVENT_ANY_ID, mqtt_event, NULL));
    ESP_ERROR_CHECK(esp_mqtt_client_start(mqtt));

    if (*web_pass) {
        char plain[80];
        int n = snprintf(plain, sizeof(plain), "vitoligno:%s", web_pass);
        size_t used;
        memcpy(web_auth, "Basic ", 6);
        ESP_ERROR_CHECK(mbedtls_base64_encode((unsigned char *)web_auth + 6, sizeof(web_auth) - 6,
                                              &used, (unsigned char *)plain, n) == 0 ? ESP_OK : ESP_FAIL);
        httpd_handle_t server;
        httpd_config_t config = HTTPD_DEFAULT_CONFIG();
        config.stack_size = 8192;
        ESP_ERROR_CHECK(httpd_start(&server, &config));
        const httpd_uri_t home = {.uri = "/", .method = HTTP_GET, .handler = view};
        const httpd_uri_t state = {.uri = "/state", .method = HTTP_GET, .handler = view};
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &home));
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &state));
    }
    ESP_LOGI(TAG, "WLAN/MQTT und optische Diagnose gestartet");
    return true;
}
