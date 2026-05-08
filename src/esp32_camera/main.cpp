/*
  ESP32-CAM Stream Server for Teachable Machine + OpenCV
  -------------------------------------------------------
  This code creates a live MJPEG streaming server using
  the AI Thinker ESP32-CAM module.

  FEATURES:
  - Connects ESP32-CAM to WiFi
  - Starts a web server
  - Streams live camera feed at /stream
  - Provides simple HTML preview page
  - Compatible with Python OpenCV streaming

  STREAM URL:
  http://<ESP32-IP>/stream
*/

#include "esp_camera.h"     // Camera driver library
#include <WiFi.h>           // WiFi library
#include "esp_http_server.h"// HTTP web server library

// ======================================================
// WIFI CONFIGURATION
// ======================================================

// Replace with your WiFi credentials
const char* ssid     = "P_EXT_2.4G";
const char* password = "PLDTWIFIqH26e";

// ======================================================
// AI THINKER ESP32-CAM PIN DEFINITIONS
// ======================================================

// Camera power down pin
#define PWDN_GPIO_NUM     32

// Camera reset pin (-1 means unused)
#define RESET_GPIO_NUM    -1

// Camera XCLK pin
#define XCLK_GPIO_NUM      0

// SCCB data pin
#define SIOD_GPIO_NUM     26

// SCCB clock pin
#define SIOC_GPIO_NUM     27

// Camera data pins
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5

// Synchronization pins
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22

// ======================================================
// MJPEG STREAM SETTINGS
// ======================================================

// Boundary used for MJPEG stream packets
#define PART_BOUNDARY "123456789000000000000987654321"

// Content type for MJPEG stream
static const char* _STREAM_CONTENT_TYPE =
  "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;

// Stream boundary separator
static const char* _STREAM_BOUNDARY =
  "\r\n--" PART_BOUNDARY "\r\n";

// Header for each JPEG frame
static const char* _STREAM_PART =
  "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

// ======================================================
// GLOBAL HTTP SERVER HANDLE
// ======================================================

// Stores the HTTP server instance
httpd_handle_t stream_httpd = NULL;

// ======================================================
// STREAM HANDLER FUNCTION
// ======================================================
//
// This function continuously captures frames from
// the camera and sends them to the browser/client
// as an MJPEG stream.
//
// URL:
// http://ESP32-IP/stream
//
// ======================================================

static esp_err_t stream_handler(httpd_req_t *req) {

  // Camera frame buffer pointer
  camera_fb_t *fb = NULL;

  // Result status variable
  esp_err_t res = ESP_OK;

  // JPEG buffer length
  size_t _jpg_buf_len = 0;

  // JPEG buffer pointer
  uint8_t *_jpg_buf = NULL;

  // Temporary buffer for stream headers
  char part_buf[64];

  // Set response type as MJPEG stream
  res = httpd_resp_set_type(req, _STREAM_CONTENT_TYPE);

  // Stop if failed
  if (res != ESP_OK) return res;

  // Allow access from any device/browser
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

  // Infinite streaming loop
  while (true) {

    // Capture image frame from camera
    fb = esp_camera_fb_get();

    // Check if capture failed
    if (!fb) {
      Serial.println("Camera capture failed");
      res = ESP_FAIL;
      break;
    }

    // ==================================================
    // JPEG CONVERSION
    // ==================================================
    //
    // If image is not already JPEG,
    // convert it into JPEG format
    //
    // ==================================================

    if (fb->format != PIXFORMAT_JPEG) {

      bool jpeg_converted =
        frame2jpg(fb, 80, &_jpg_buf, &_jpg_buf_len);

      // Return framebuffer after conversion
      esp_camera_fb_return(fb);
      fb = NULL;

      // Check if conversion failed
      if (!jpeg_converted) {
        Serial.println("JPEG compression failed");
        res = ESP_FAIL;
        break;
      }

    } else {

      // Use existing JPEG data directly
      _jpg_buf_len = fb->len;
      _jpg_buf = fb->buf;
    }

    // ==================================================
    // SEND STREAM DATA
    // ==================================================

    // Send boundary separator
    if (res == ESP_OK) {
      res = httpd_resp_send_chunk(
        req,
        _STREAM_BOUNDARY,
        strlen(_STREAM_BOUNDARY)
      );
    }

    // Send JPEG header
    if (res == ESP_OK) {

      size_t hlen = snprintf(
        part_buf,
        64,
        _STREAM_PART,
        _jpg_buf_len
      );

      res = httpd_resp_send_chunk(req, part_buf, hlen);
    }

    // Send JPEG image bytes
    if (res == ESP_OK) {
      res = httpd_resp_send_chunk(
        req,
        (const char*)_jpg_buf,
        _jpg_buf_len
      );
    }

    // ==================================================
    // CLEANUP MEMORY
    // ==================================================

    if (fb) {

      // Return framebuffer to camera driver
      esp_camera_fb_return(fb);

      fb = NULL;
      _jpg_buf = NULL;

    } else if (_jpg_buf) {

      // Free allocated JPEG buffer
      free(_jpg_buf);

      _jpg_buf = NULL;
    }

    // Stop stream if error occurred
    if (res != ESP_OK) break;
  }

  return res;
}

// ======================================================
// INDEX PAGE HANDLER
// ======================================================
//
// Serves a simple HTML page with embedded stream preview.
//
// URL:
// http://ESP32-IP/
//
// ======================================================

static esp_err_t index_handler(httpd_req_t *req) {

  // Set content type as HTML
  httpd_resp_set_type(req, "text/html");

  // Build HTML page
  String html =
    "<html><body style='background:#111;color:#0f0;font-family:monospace'>";

  html += "<h2>ESP32-CAM Stream</h2>";

  // Embed live stream
  html += "<img src='/stream' style='max-width:100%'>";

  html += "<p>Stream URL: <b>/stream</b></p>";

  html += "</body></html>";

  // Send webpage to browser
  return httpd_resp_send(req, html.c_str(), html.length());
}

// ======================================================
// START CAMERA SERVER FUNCTION
// ======================================================
//
// Creates HTTP server and registers routes.
//
// Routes:
// "/"       -> index page
// "/stream" -> MJPEG live stream
//
// ======================================================

void startCameraServer() {

  // Load default server configuration
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();

  // Set web server port
  config.server_port = 80;

  // ==============================================
  // INDEX PAGE ROUTE
  // ==============================================

  httpd_uri_t index_uri = {

    .uri       = "/",
    .method    = HTTP_GET,
    .handler   = index_handler,
    .user_ctx  = NULL
  };

  // ==============================================
  // STREAM ROUTE
  // ==============================================

  httpd_uri_t stream_uri = {

    .uri       = "/stream",
    .method    = HTTP_GET,
    .handler   = stream_handler,
    .user_ctx  = NULL
  };

  // ==============================================
  // START HTTP SERVER
  // ==============================================

  if (httpd_start(&stream_httpd, &config) == ESP_OK) {

    // Register webpage route
    httpd_register_uri_handler(
      stream_httpd,
      &index_uri
    );

    // Register stream route
    httpd_register_uri_handler(
      stream_httpd,
      &stream_uri
    );

    Serial.println("HTTP server started");
  }
}

// ======================================================
// SETUP FUNCTION
// ======================================================
//
// Runs once during boot.
//
// Tasks:
// - Initialize serial monitor
// - Configure camera
// - Connect WiFi
// - Start web server
//
// ======================================================

void setup() {

  // Start serial communication
  Serial.begin(115200);

  // Disable debug logs
  Serial.setDebugOutput(false);

  Serial.println();

  // ==============================================
  // TURN ON BUILT-IN FLASH LED
  // ==============================================

  pinMode(4, OUTPUT);

  digitalWrite(4, HIGH);

  // ==============================================
  // CAMERA CONFIGURATION
  // ==============================================

  camera_config_t config;

  // LEDC settings for camera clock
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;

  // Camera data pins
  config.pin_d0       = Y2_GPIO_NUM;
  config.pin_d1       = Y3_GPIO_NUM;
  config.pin_d2       = Y4_GPIO_NUM;
  config.pin_d3       = Y5_GPIO_NUM;
  config.pin_d4       = Y6_GPIO_NUM;
  config.pin_d5       = Y7_GPIO_NUM;
  config.pin_d6       = Y8_GPIO_NUM;
  config.pin_d7       = Y9_GPIO_NUM;

  // Camera control pins
  config.pin_xclk     = XCLK_GPIO_NUM;
  config.pin_pclk     = PCLK_GPIO_NUM;
  config.pin_vsync    = VSYNC_GPIO_NUM;
  config.pin_href     = HREF_GPIO_NUM;

  // SCCB communication pins
  config.pin_sscb_sda = SIOD_GPIO_NUM;
  config.pin_sscb_scl = SIOC_GPIO_NUM;

  // Power/reset pins
  config.pin_pwdn     = PWDN_GPIO_NUM;
  config.pin_reset    = RESET_GPIO_NUM;

  // Camera clock frequency
  config.xclk_freq_hz = 20000000;

  // Use JPEG image format
  config.pixel_format = PIXFORMAT_JPEG;

  // ==============================================
  // CAMERA RESOLUTION SETTINGS
  // ==============================================

  if (psramFound()) {

    // Higher resolution if PSRAM exists
    config.frame_size   = FRAMESIZE_VGA; // 640x480

    // Better quality
    config.jpeg_quality = 10;

    // Double frame buffers
    config.fb_count     = 2;

  } else {

    // Lower resolution without PSRAM
    config.frame_size   = FRAMESIZE_QVGA; // 320x240

    // Slightly lower quality
    config.jpeg_quality = 12;

    // Single frame buffer
    config.fb_count     = 1;
  }

  // ==============================================
  // INITIALIZE CAMERA
  // ==============================================

  esp_err_t err = esp_camera_init(&config);

  // Check initialization result
  if (err != ESP_OK) {

    Serial.printf(
      "Camera init failed: 0x%x\n",
      err
    );

    return;
  }

  // ==============================================
  // OPTIONAL IMAGE SETTINGS
  // ==============================================

  sensor_t *s = esp_camera_sensor_get();

  // Flip image vertically
  s->set_vflip(s, 0);

  // Mirror image horizontally
  s->set_hmirror(s, 0);

  // ==============================================
  // CONNECT TO WIFI
  // ==============================================

  WiFi.begin(ssid, password);

  // Disable WiFi sleep for better streaming
  WiFi.setSleep(false);

  Serial.print("Connecting to WiFi");

  // Wait until connected
  while (WiFi.status() != WL_CONNECTED) {

    delay(500);

    Serial.print(".");
  }

  Serial.println("\nWiFi connected!");

  // ==============================================
  // PRINT STREAM URL
  // ==============================================

  Serial.print("Camera Stream URL: http://");

  Serial.print(WiFi.localIP());

  Serial.println("/stream");

  // ==============================================
  // START WEB SERVER
  // ==============================================

  startCameraServer();

  Serial.println(
    "Ready! Use the IP above in your Python script."
  );
}

// ======================================================
// LOOP FUNCTION
// ======================================================
//
// Runs continuously after setup().
//
// Nothing needed because web server runs in
// background FreeRTOS tasks.
//
// ======================================================

void loop() {

  // Idle delay
  delay(10000);
}