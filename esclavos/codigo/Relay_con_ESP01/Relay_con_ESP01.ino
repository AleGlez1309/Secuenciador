#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPClient.h>

// ======================================================
// CONFIGURACIÓN WIFI
// ======================================================

const char* WIFI_SSID = "CONTROL_ESP32";
const char* WIFI_PASSWORD = "12345678";

IPAddress MASTER_IP(192, 168, 4, 1);

// ======================================================
// RELÉ
// ======================================================

// IMPORTANTE:
// El relé está conectado al GPIO 0

const int RELAY_PIN = 0;

// Si tu módulo de relé es activo en HIGH:
// HIGH = ON
// LOW  = OFF

// Si tu módulo es activo en LOW, cambia estas dos constantes.

const int RELAY_ON = HIGH;
const int RELAY_OFF = LOW;


// ======================================================
// SERVIDOR
// ======================================================

ESP8266WebServer server(80);


// ======================================================
// IDENTIFICACIÓN
// ======================================================

String deviceID;


// ======================================================
// REGISTRO
// ======================================================

unsigned long ultimoRegistro = 0;

const unsigned long INTERVALO_REGISTRO = 10000;


// ======================================================
// FUNCIONES
// ======================================================

void encenderRelay() {

  digitalWrite(RELAY_PIN, RELAY_ON);

  Serial.println("RELAY ON");
}


void apagarRelay() {

  digitalWrite(RELAY_PIN, RELAY_OFF);

  Serial.println("RELAY OFF");
}


// ======================================================
// PÁGINA WEB DEL ESCLAVO
// ======================================================

void handleRoot() {

  bool relayON =
    digitalRead(RELAY_PIN) == RELAY_ON;

  String html;

  html += "<!DOCTYPE html>";
  html += "<html>";

  html += "<head>";

  html += "<meta charset='UTF-8'>";

  html += "<meta name='viewport' content='width=device-width,initial-scale=1'>";

  html += "<title>";
  html += deviceID;
  html += "</title>";

  html += "<style>";

  html += "body{";
  html += "font-family:Arial;";
  html += "text-align:center;";
  html += "background:#eeeeee;";
  html += "padding:20px;";
  html += "}";

  html += ".card{";
  html += "background:white;";
  html += "padding:20px;";
  html += "border-radius:10px;";
  html += "}";

  html += "button{";
  html += "padding:15px 30px;";
  html += "margin:10px;";
  html += "font-size:20px;";
  html += "border:0;";
  html += "border-radius:8px;";
  html += "}";

  html += ".on{";
  html += "background:#4CAF50;";
  html += "color:white;";
  html += "}";

  html += ".off{";
  html += "background:#f44336;";
  html += "color:white;";
  html += "}";

  html += "</style>";

  html += "</head>";

  html += "<body>";

  html += "<div class='card'>";

  html += "<h1>";
  html += deviceID;
  html += "</h1>";

  html += "<p><b>RELAY: ";

  if (relayON) {
    html += "ON";
  } else {
    html += "OFF";
  }

  html += "</b></p>";

  html += "<a href='/on'>";
  html += "<button class='on'>ON</button>";
  html += "</a>";

  html += "<a href='/off'>";
  html += "<button class='off'>OFF</button>";
  html += "</a>";

  html += "</div>";

  html += "</body>";

  html += "</html>";

  server.send(200, "text/html", html);
}


// ======================================================
// ON
// ======================================================

void handleOn() {

  encenderRelay();

  server.sendHeader("Location", "/");
  server.send(303);
}


// ======================================================
// OFF
// ======================================================

void handleOff() {

  apagarRelay();

  server.sendHeader("Location", "/");
  server.send(303);
}


// ======================================================
// REGISTRARSE EN EL ESP32
// ======================================================

void registrarEnMaster() {

  if (WiFi.status() != WL_CONNECTED) {
    return;
  }

  WiFiClient client;

  HTTPClient http;

  String url =
    "http://192.168.4.1/registrar";

  String datos =
    "id=" + deviceID +
    "&ip=" + WiFi.localIP().toString();

  Serial.println();
  Serial.println("Registrando en maestro...");

  if (!http.begin(client, url)) {

    Serial.println("No se pudo conectar al maestro.");

    return;
  }

  http.addHeader(
    "Content-Type",
    "application/x-www-form-urlencoded"
  );

  int codigo =
    http.POST(datos);

  Serial.print("Respuesta maestro: ");
  Serial.println(codigo);

  if (codigo > 0) {

    String respuesta =
      http.getString();

    Serial.print("Estado: ");
    Serial.println(respuesta);
  }

  http.end();
}


// ======================================================
// SETUP
// ======================================================

void setup() {

  Serial.begin(115200);

  // ==================================================
  // RELÉ
  // ==================================================

  pinMode(RELAY_PIN, OUTPUT);

  apagarRelay();


  // ==================================================
  // CREAR ID ÚNICO
  // ==================================================

  uint8_t mac[6];

  WiFi.macAddress(mac);

  char id[30];

  sprintf(
    id,
    "ESP01_%02X%02X%02X%02X%02X%02X",
    mac[0],
    mac[1],
    mac[2],
    mac[3],
    mac[4],
    mac[5]
  );

  deviceID = String(id);


  // ==================================================
  // WIFI
  // ==================================================

  WiFi.mode(WIFI_STA);

  WiFi.begin(
    WIFI_SSID,
    WIFI_PASSWORD
  );

  Serial.println();
  Serial.println("=================================");
  Serial.println("ESP-01 ESCLAVO");
  Serial.println("=================================");

  Serial.print("ID: ");
  Serial.println(deviceID);

  Serial.println("Conectando al ESP32...");


  int intentos = 0;

  while (
    WiFi.status() != WL_CONNECTED &&
    intentos < 30
  ) {

    delay(500);

    Serial.print(".");

    intentos++;
  }

  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("WiFi conectado.");

    Serial.print("IP: ");
    Serial.println(WiFi.localIP());

    Serial.print("Gateway: ");
    Serial.println(WiFi.gatewayIP());

  } else {

    Serial.println(
      "No se pudo conectar al ESP32."
    );
  }


  // ==================================================
  // SERVIDOR
  // ==================================================

  server.on("/", handleRoot);

  server.on("/on", handleOn);

  server.on("/off", handleOff);

  server.begin();

  Serial.println("Servidor del esclavo iniciado.");
}


// ======================================================
// LOOP
// ======================================================

void loop() {

  server.handleClient();


  // ==================================================
  // REGISTRO PERIÓDICO
  // ==================================================

  if (
    WiFi.status() == WL_CONNECTED &&
    millis() - ultimoRegistro >= INTERVALO_REGISTRO
  ) {

    ultimoRegistro = millis();

    registrarEnMaster();
  }
}