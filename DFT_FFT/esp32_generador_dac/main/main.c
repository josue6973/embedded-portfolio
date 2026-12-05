#include <stdio.h>
#include <string.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_http_server.h"
#include "driver/dac_oneshot.h"
#include "driver/gptimer.h"

#define TAG "GEN_DAC"
#define SAMPLE_RATE 20000.0f  // 20 kHz frecuencia de actualización del DAC
#define LUT_SIZE 256          // Resolución de la tabla de búsqueda
#define PI 3.14159265358979323846f

// Tipos de onda
typedef enum {
    WAVE_SINE = 0,
    WAVE_TRIANGLE = 1,
    WAVE_SQUARE = 2
} wave_type_t;

// Parámetros volátiles compartidos entre Web e Interrupción
static volatile wave_type_t current_wave = WAVE_SINE;
static volatile float current_freq = 100.0f;    // Hz (10 Hz - 1000 Hz)
static volatile uint8_t current_amp = 220;      // Amplitud pico a pico (0 - 255)
static volatile uint32_t phase_acc = 0;
static volatile uint32_t phase_step = 0;

// Tablas de búsqueda (Look-Up Tables)
static uint8_t sine_lut[LUT_SIZE];
static uint8_t tri_lut[LUT_SIZE];
static uint8_t sqr_lut[LUT_SIZE];

static dac_oneshot_handle_t dac_handle;

// Recalcular el incremento de fase (DDS - Direct Digital Synthesis)
static void update_phase_step(void) {
    // Acumulador de fase de 32 bits: step = (freq * 2^32) / SAMPLE_RATE
    double step = ((double)current_freq * 4294967296.0) / (double)SAMPLE_RATE;
    phase_step = (uint32_t)step;
}

// Inicializar tablas de ondas centradas en 128 (~1.65V)
static void init_luts(void) {
    for (int i = 0; i < LUT_SIZE; i++) {
        float norm = (float)i / (float)LUT_SIZE;
        // Senoidal (-1 a +1)
        sine_lut[i] = (uint8_t)(127.5f + 127.5f * sinf(2.0f * PI * norm));
        // Triangular
        if (i < LUT_SIZE / 2) {
            tri_lut[i] = (uint8_t)((i * 255) / (LUT_SIZE / 2));
        } else {
            tri_lut[i] = (uint8_t)(255 - ((i - LUT_SIZE / 2) * 255) / (LUT_SIZE / 2));
        }
        // Cuadrada
        sqr_lut[i] = (i < LUT_SIZE / 2) ? 255 : 0;
    }
}

// Interrupción de Timer de Hardware a 20 kHz
static bool IRAM_ATTR on_timer_alarm(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata, void *user_ctx) {
    phase_acc += phase_step;
    uint8_t index = (phase_acc >> 24) & 0xFF; // Los 8 bits superiores dan el índice 0-255

    uint8_t raw_val = 128;
    switch (current_wave) {
        case WAVE_SINE:     raw_val = sine_lut[index]; break;
        case WAVE_TRIANGLE: raw_val = tri_lut[index];  break;
        case WAVE_SQUARE:   raw_val = sqr_lut[index];  break;
    }

    // Escalar amplitud manteniendo el offset DC en 128 (~1.65V)
    int32_t centered = (int32_t)raw_val - 128;
    int32_t scaled = 128 + ((centered * (int32_t)current_amp) / 255);
    if (scaled < 0) scaled = 0;
    if (scaled > 255) scaled = 255;

    dac_oneshot_output_voltage(dac_handle, (uint8_t)scaled);
    return false;
}

// Página HTML embebida
static const char* HTML_PAGE =
"<!DOCTYPE html><html><head><meta charset='UTF-8'>"
"<meta name='viewport' content='width=device-width, initial-scale=1.0'>"
"<title>Generador DAC ESP32</title>"
"<style>"
"body{font-family:sans-serif;background:#121212;color:#eee;text-align:center;padding:20px;}"
".card{background:#1e1e1e;max-width:400px;margin:auto;padding:20px;border-radius:12px;box-shadow:0 4px 10px rgba(0,0,0,0.5);}"
"h2{color:#00e676;margin-top:0;} label{display:block;margin-top:15px;font-weight:bold;}"
"input[type=range]{width:100%;margin:10px 0;} select{width:100%;padding:10px;border-radius:6px;background:#2c2c2c;color:#fff;border:1px solid #444;}"
".val{color:#00e676;font-size:1.2em;}"
"</style></head><body><div class='card'>"
"<h2>Generador de Funciones</h2>"
"<p>Salida: <b>GPIO 25 (DAC1)</b> | Offset: <b>1.65V</b></p>"
"<label>Forma de Onda:</label>"
"<select id='wave' onchange='sendCfg()'>"
"<option value='0'>Senoidal</option>"
"<option value='1'>Triangular</option>"
"<option value='2'>Cuadrada</option>"
"</select>"
"<label>Frecuencia: <span id='f_val' class='val'>100</span> Hz</label>"
"<input type='range' id='freq' min='10' max='1000' step='5' value='100' oninput='upd()' onchange='sendCfg()'>"
"<label>Amplitud (0-3.3V): <span id='a_val' class='val'>2.85</span> Vpp</label>"
"<input type='range' id='amp' min='10' max='255' step='5' value='220' oninput='upd()' onchange='sendCfg()'>"
"</div><script>"
"function upd(){"
"document.getElementById('f_val').innerText=document.getElementById('freq').value;"
"let v=(document.getElementById('amp').value*3.3/255).toFixed(2);"
"document.getElementById('a_val').innerText=v;"
"}"
"function sendCfg(){"
"let w=document.getElementById('wave').value;"
"let f=document.getElementById('freq').value;"
"let a=document.getElementById('amp').value;"
"fetch(`/set?w=${w}&f=${f}&a=${a}`);"
"}"
"</script></body></html>";

// Manejador ruta principal "/"
static esp_err_t root_get_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, HTML_PAGE, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

// Manejador actualización "/set?w=X&f=Y&a=Z"
static esp_err_t set_get_handler(httpd_req_t *req) {
    char buf[64];
    if (httpd_req_get_url_query_str(req, buf, sizeof(buf)) == ESP_OK) {
        char param[16];
        if (httpd_query_key_value(buf, "w", param, sizeof(param)) == ESP_OK) {
            int w = atoi(param);
            if (w >= 0 && w <= 2) current_wave = (wave_type_t)w;
        }
        if (httpd_query_key_value(buf, "f", param, sizeof(param)) == ESP_OK) {
            float f = atof(param);
            if (f >= 1.0f && f <= 2000.0f) {
                current_freq = f;
                update_phase_step();
            }
        }
        if (httpd_query_key_value(buf, "a", param, sizeof(param)) == ESP_OK) {
            int a = atoi(param);
            if (a >= 0 && a <= 255) current_amp = (uint8_t)a;
        }
        ESP_LOGI(TAG, "Onda=%d | Freq=%.1f Hz | Amp=%d", current_wave, current_freq, current_amp);
    }
    httpd_resp_send(req, "OK", HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

static void start_webserver(void) {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    httpd_handle_t server = NULL;
    if (httpd_start(&server, &config) == ESP_OK) {
        httpd_uri_t root_uri = { .uri = "/", .method = HTTP_GET, .handler = root_get_handler };
        httpd_uri_t set_uri  = { .uri = "/set", .method = HTTP_GET, .handler = set_get_handler };
        httpd_register_uri_handler(server, &root_uri);
        httpd_register_uri_handler(server, &set_uri);
    }
}

static void wifi_init_softap(void) {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t wifi_config = {
        .ap = {
            .ssid = "ESP32_Generador",
            .ssid_len = strlen("ESP32_Generador"),
            .channel = 1,
            .password = "12345678",
            .max_connection = 4,
            .authmode = WIFI_AUTH_WPA_WPA2_PSK
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "Wi-Fi AP iniciado. SSID: ESP32_Generador | IP: 192.168.4.1");
}

void app_main(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    init_luts();
    update_phase_step();

    // Configurar DAC Canal 0 (GPIO 25)
    dac_oneshot_config_t dac_cfg = { .chan_id = DAC_CHAN_0 };
    ESP_ERROR_CHECK(dac_oneshot_new_channel(&dac_cfg, &dac_handle));

    // Configurar Timer de Hardware (1 MHz base -> alarma cada 50 us = 20 kHz)
    gptimer_handle_t gptimer = NULL;
    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000, // 1 tick = 1 us
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &gptimer));

    gptimer_event_callbacks_t cbs = { .on_alarm = on_timer_alarm };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(gptimer, &cbs, NULL));

    gptimer_alarm_config_t alarm_config = {
        .reload_count = 0,
        .alarm_count = 50, // 50 us -> 20,000 Hz
        .flags.auto_reload_on_alarm = true,
    };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(gptimer, &alarm_config));
    ESP_ERROR_CHECK(gptimer_enable(gptimer));
    ESP_ERROR_CHECK(gptimer_start(gptimer));

    // Iniciar Wi-Fi y Servidor Web
    wifi_init_softap();
    start_webserver();
}