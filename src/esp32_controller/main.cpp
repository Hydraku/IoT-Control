/*
  ESP32 Controller — Hardware Trigger Server
  -------------------------------------------
  Board    : ESP32 (generic / DevKit)
  Function : Serves /start, /stop, /reset, /status over HTTP
            GPIO trigger wire → ATmega PB3 (button pin)

  ────────────────────────────────────────────────────────
  WIRING
  ────────────────────────────────────────────────────────
  ESP32 GPIO 12  →  ATmega PB3 (pin 11)
  ESP32 GND      →  ATmega GND    (shared ground — REQUIRED)

  How it works:
    - Normally GPIO 12 = HIGH (INPUT_PULLUP → does not interfere)
    - On /start:  pull GPIO 12 LOW for 120 ms  → ATmega sees button press
    - On /stop:   pull GPIO 12 LOW for 500 ms  → ATmega sees long press (reset)
    - On /reset:  same as /stop
  ────────────────────────────────────────────────────────
*/

// Include WiFi library for ESP32 wireless connection
#include <WiFi.h>

// Include ESP32 HTTP web server library
#include "esp_http_server.h"

// ─── CONFIGURE YOUR WIFI ─────────────────────────────────────────────────────

// WiFi network name
const char *ssid = "P_EXT_2.4G";

// WiFi password
const char *password = "PLDTWIFIqH26e";

// ─────────────────────────────────────────────────────────────────────────────

// ─── TRIGGER GPIO ─────────────────────────────────────────────────────────────

// GPIO pin used to simulate button press to ATmega328P
#define TRIGGER_GPIO 12 // Wire this → ATmega PB3

// ─────────────────────────────────────────────────────────────────────────────

// Handle for the HTTP server instance
httpd_handle_t ctrl_httpd = NULL;

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: trigger_pulse()
// PURPOSE : Simulates a button press by pulling GPIO LOW
// INPUT   : ms = duration in milliseconds
// ─────────────────────────────────────────────────────────────────────────────
static void trigger_pulse(uint32_t ms)
{

  // Set trigger pin as output
  pinMode(TRIGGER_GPIO, OUTPUT);

  // Pull pin LOW (simulate button press)
  digitalWrite(TRIGGER_GPIO, LOW);

  // Hold LOW for specified duration
  delay(ms);

  // Return pin HIGH
  digitalWrite(TRIGGER_GPIO, HIGH);

  // Return pin to INPUT_PULLUP mode (safe idle state)
  pinMode(TRIGGER_GPIO, INPUT_PULLUP);

  // Print debug message to Serial Monitor
  Serial.printf("[TRIGGER] Pulse LOW for %u ms\n", ms);
}

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: set_cors()
// PURPOSE : Enables CORS so dashboard/web app can access ESP32 API
// ─────────────────────────────────────────────────────────────────────────────
static void set_cors(httpd_req_t *req)
{

  // Allow requests from any origin
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

  // Allow GET and OPTIONS methods
  httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, OPTIONS");

  // Allow Content-Type header
  httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
}

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: start_handler()
// PURPOSE : Handles /start endpoint
// ACTION  : Sends short pulse (120 ms)
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t start_handler(httpd_req_t *req)
{

  // Enable CORS headers
  set_cors(req);

  // Print request info
  Serial.println("[HTTP] /start received");

  // Simulate short button press
  trigger_pulse(120);

  // Response type = JSON
  httpd_resp_set_type(req, "application/json");

  // Send JSON response
  return httpd_resp_sendstr(req, "{\"status\":\"ok\",\"action\":\"start\"}");
}

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: stop_handler()
// PURPOSE : Handles /stop endpoint
// ACTION  : Sends long pulse (500 ms)
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t stop_handler(httpd_req_t *req)
{

  // Enable CORS headers
  set_cors(req);

  // Print request info
  Serial.println("[HTTP] /stop received");

  // Simulate long button hold
  trigger_pulse(500);

  // Response type = JSON
  httpd_resp_set_type(req, "application/json");

  // Send JSON response
  return httpd_resp_sendstr(req, "{\"status\":\"ok\",\"action\":\"stop\"}");
}

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: reset_handler()
// PURPOSE : Handles /reset endpoint
// ACTION  : Same as stop (500 ms pulse)
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t reset_handler(httpd_req_t *req)
{

  // Enable CORS headers
  set_cors(req);

  // Print request info
  Serial.println("[HTTP] /reset received");

  // Send long reset pulse
  trigger_pulse(500);

  // Response type = JSON
  httpd_resp_set_type(req, "application/json");

  // Send JSON response
  return httpd_resp_sendstr(req, "{\"status\":\"ok\",\"action\":\"reset\"}");
}

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: status_handler()
// PURPOSE : Health/status endpoint for dashboard polling
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t status_handler(httpd_req_t *req)
{

  // Enable CORS headers
  set_cors(req);

  // Response type = JSON
  httpd_resp_set_type(req, "application/json");

  // Send device status response
  return httpd_resp_sendstr(req, "{\"status\":\"ok\",\"hw\":\"atmega328p\"}");
}

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: index_handler()
// PURPOSE : Serves simple HTML homepage
// ─────────────────────────────────────────────────────────────────────────────
static esp_err_t index_handler(httpd_req_t *req)
{

  // Response type = HTML
  httpd_resp_set_type(req, "text/html");

  // Create HTML page
  String html = "<html><body style='background:#111;color:#0f0;font-family:monospace'>";

  // Page title
  html += "<h2>ESP32 · PCB Etch Controller</h2>";

  // Show available endpoints
  html += "<p>Endpoints: <b>/start</b> &nbsp; <b>/stop</b> &nbsp; <b>/reset</b> &nbsp; <b>/status</b></p>";

  // Close HTML tags
  html += "</body></html>";

  // Send webpage to browser
  return httpd_resp_send(req, html.c_str(), html.length());
}

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: startControlServer()
// PURPOSE : Starts HTTP web server and registers endpoints
// ─────────────────────────────────────────────────────────────────────────────
void startControlServer()
{

  // Create default server configuration
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();

  // Set server port
  config.server_port = 80;

  // Maximum number of endpoints
  config.max_uri_handlers = 8;

  // Define all HTTP routes/endpoints
  httpd_uri_t uris[] = {

      // Homepage
      {.uri = "/", .method = HTTP_GET, .handler = index_handler, .user_ctx = NULL},

      // Start command
      {.uri = "/start", .method = HTTP_GET, .handler = start_handler, .user_ctx = NULL},

      // Stop command
      {.uri = "/stop", .method = HTTP_GET, .handler = stop_handler, .user_ctx = NULL},

      // Reset command
      {.uri = "/reset", .method = HTTP_GET, .handler = reset_handler, .user_ctx = NULL},

      // Status check
      {.uri = "/status", .method = HTTP_GET, .handler = status_handler, .user_ctx = NULL},
  };

  // Start HTTP server
  if (httpd_start(&ctrl_httpd, &config) == ESP_OK)
  {

    // Register all endpoints
    for (auto &u : uris)
      httpd_register_uri_handler(ctrl_httpd, &u);

    // Print server status
    Serial.println("HTTP server started");

    // Print available endpoints
    Serial.println("Endpoints: /start  /stop  /reset  /status");
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: setup()
// PURPOSE : Runs once during startup
// ─────────────────────────────────────────────────────────────────────────────
void setup()
{

  // Start Serial Monitor
  Serial.begin(115200);

  // Trigger pin idle state
  // INPUT_PULLUP prevents interference with ATmega button line
  pinMode(TRIGGER_GPIO, INPUT_PULLUP);

  // Connect to WiFi
  WiFi.begin(ssid, password);

  // Disable WiFi sleep for better responsiveness
  WiFi.setSleep(false);

  // Print connecting message
  Serial.print("Connecting to WiFi");

  // Wait until connected
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    Serial.print(".");
  }

  // Connected successfully
  Serial.println("\nWiFi connected!");

  // Print controller IP address
  Serial.print("Controller IP: http://");
  Serial.println(WiFi.localIP());

  // Start HTTP control server
  startControlServer();

  // Ready message
  Serial.println("\nReady! Enter the IP above into the dashboard CTRL IP field.");
}

// ─────────────────────────────────────────────────────────────────────────────
// FUNCTION: loop()
// PURPOSE : Main loop (nothing needed because server runs in background)
// ─────────────────────────────────────────────────────────────────────────────
void loop()
{

  // Idle delay
  delay(10000);
}