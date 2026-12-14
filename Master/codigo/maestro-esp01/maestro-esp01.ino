#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPClient.h>
#include "secrets.h"

// ======================================================
// CONFIGURACIÓN WIFI
// ======================================================

const char* AP_SSID = WIFI_SSID;
const char* AP_PASSWORD = WIFI_PASSWORD;

IPAddress local_IP(192, 168, 4, 1);
IPAddress gateway(192, 168, 4, 1);
IPAddress subnet(255, 255, 255, 0);

ESP8266WebServer server(80);


// ======================================================
// CONFIGURACIÓN DE ESCLAVOS
// ======================================================

#define MAX_ESCLAVOS 10

struct Esclavo {

  String id;

  IPAddress ip;

  bool usado;
  bool registrado;
  bool bloqueado;

  bool estadoRelay;

  unsigned long ultimoRegistro;

  // Retardo ANTES de encender este esclavo
  unsigned long retardoSiguiente;
};

Esclavo esclavos[MAX_ESCLAVOS];


// ======================================================
// SECUENCIA
// ======================================================

bool secuenciaActiva = false;

int ordenSecuencia[MAX_ESCLAVOS];

int cantidadSecuencia = 0;

int posicionSecuencia = 0;

unsigned long proximoEvento = 0;


// ======================================================
// BUSCAR POR ID
// ======================================================

int buscarPorID(String id) {

  for (int i = 0; i < MAX_ESCLAVOS; i++) {

    if (esclavos[i].usado &&
        esclavos[i].id == id) {

      return i;
    }
  }

  return -1;
}


// ======================================================
// BUSCAR POSICIÓN LIBRE
// ======================================================

int buscarLibre() {

  for (int i = 0; i < MAX_ESCLAVOS; i++) {

    if (!esclavos[i].usado) {
      return i;
    }
  }

  return -1;
}


// ======================================================
// ESTADO DE CONEXIÓN
// ======================================================

String estadoConexion(int i) {

  if (!esclavos[i].usado)
    return "OFFLINE";

  if (!esclavos[i].registrado)
    return "OFFLINE";

  if (esclavos[i].bloqueado)
    return "OFFLINE";

  if (millis() - esclavos[i].ultimoRegistro > 30000)
    return "OFFLINE";

  return "ONLINE";
}


// ======================================================
// CONSULTAR ESTADO REAL DEL RELÉ
// ======================================================

void actualizarEstadoRelay(int i) {

  if (i < 0 || i >= MAX_ESCLAVOS)
    return;

  if (!esclavos[i].usado)
    return;

  if (!esclavos[i].registrado)
    return;

  if (esclavos[i].bloqueado)
    return;

  if (estadoConexion(i) != "ONLINE")
    return;

  WiFiClient client;

  HTTPClient http;

  String url =
    "http://" +
    esclavos[i].ip.toString() +
    "/estado";

  if (!http.begin(client, url)) {
    return;
  }

  http.setTimeout(1000);

  int codigo = http.GET();

  if (codigo == 200) {

    String respuesta = http.getString();

    respuesta.trim();

    if (respuesta == "ON") {

      esclavos[i].estadoRelay = true;
    }

    else if (respuesta == "OFF") {

      esclavos[i].estadoRelay = false;
    }
  }

  http.end();
}


// ======================================================
// ACTUALIZAR ESTADOS DE TODOS LOS ESCLAVOS
// ======================================================

void actualizarTodosLosEstados() {

  for (int i = 0; i < MAX_ESCLAVOS; i++) {

    if (!esclavos[i].usado)
      continue;

    if (!esclavos[i].registrado)
      continue;

    if (esclavos[i].bloqueado)
      continue;

    if (estadoConexion(i) != "ONLINE")
      continue;

    actualizarEstadoRelay(i);
  }
}


// ======================================================
// ENVIAR COMANDO AL ESP-01
// ======================================================

bool enviarComando(int indice, String comando) {

  if (indice < 0 || indice >= MAX_ESCLAVOS)
    return false;

  if (!esclavos[indice].usado)
    return false;

  if (esclavos[indice].bloqueado)
    return false;

  if (estadoConexion(indice) != "ONLINE")
    return false;

  WiFiClient client;

  HTTPClient http;

  String url =
    "http://" +
    esclavos[indice].ip.toString() +
    "/" +
    comando;

  if (!http.begin(client, url)) {

    return false;
  }

  http.setTimeout(1500);

  int codigo = http.GET();

  http.end();

  if (codigo == 200) {

    // Después de enviar el comando,
    // consultamos el estado REAL.

    actualizarEstadoRelay(indice);

    return true;
  }

  return false;
}


// ======================================================
// REGISTRO DE ESCLAVOS
// ======================================================

void handleRegistrar() {

  if (!server.hasArg("id")) {

    server.send(
      400,
      "text/plain",
      "Falta ID"
    );

    return;
  }

  String id =
    server.arg("id");

  // La IP real viene de la conexión
  IPAddress ip =
    server.client().remoteIP();


  // ==================================================
  // BUSCAR SI YA EXISTE
  // ==================================================

  int indice =
    buscarPorID(id);


  // ==================================================
  // ESCLAVO EXISTENTE
  // ==================================================

  if (indice >= 0) {

    esclavos[indice].ip = ip;

    esclavos[indice].ultimoRegistro =
      millis();


    // Si está eliminado/bloqueado,
    // no lo volvemos a activar.

    if (esclavos[indice].bloqueado) {

      server.send(
        200,
        "text/plain",
        "BLOQUEADO"
      );

      return;
    }


    // Si está agregado
    if (esclavos[indice].registrado) {

      server.send(
        200,
        "text/plain",
        "OK"
      );

      return;
    }


    // Está pendiente
    server.send(
      200,
      "text/plain",
      "PENDIENTE"
    );

    return;
  }


  // ==================================================
  // NUEVO ESCLAVO
  // ==================================================

  int libre =
    buscarLibre();

  if (libre < 0) {

    server.send(
      200,
      "text/plain",
      "LLENO"
    );

    return;
  }


  esclavos[libre].id = id;

  esclavos[libre].ip = ip;

  esclavos[libre].usado = true;

  esclavos[libre].registrado = false;

  esclavos[libre].bloqueado = false;

  esclavos[libre].estadoRelay = false;

  esclavos[libre].ultimoRegistro =
    millis();

  esclavos[libre].retardoSiguiente = 10;


  server.send(
    200,
    "text/plain",
    "PENDIENTE"
  );
}


// ======================================================
// AGREGAR
// ======================================================

void handleAgregar() {

  if (!server.hasArg("idx")) {

    server.send(
      400,
      "text/plain",
      "Falta indice"
    );

    return;
  }

  int idx =
    server.arg("idx").toInt();

  if (idx < 0 || idx >= MAX_ESCLAVOS) {

    server.send(
      400,
      "text/plain",
      "Indice invalido"
    );

    return;
  }

  if (!esclavos[idx].usado) {

    server.send(
      400,
      "text/plain",
      "No existe"
    );

    return;
  }

  esclavos[idx].bloqueado = false;

  esclavos[idx].registrado = true;

  server.sendHeader(
    "Location",
    "/"
  );

  server.send(
    303
  );
}


// ======================================================
// ELIMINAR
// ======================================================

void handleEliminar() {

  if (!server.hasArg("idx")) {

    server.send(
      400,
      "text/plain",
      "Falta indice"
    );

    return;
  }

  int idx =
    server.arg("idx").toInt();

  if (idx < 0 || idx >= MAX_ESCLAVOS) {

    server.send(
      400,
      "text/plain",
      "Indice invalido"
    );

    return;
  }


  esclavos[idx].registrado = false;

  esclavos[idx].bloqueado = true;

  esclavos[idx].estadoRelay = false;


  secuenciaActiva = false;


  server.sendHeader(
    "Location",
    "/"
  );

  server.send(
    303
  );
}


// ======================================================
// ENCENDER
// ======================================================

void handleEncender() {

  if (!server.hasArg("idx")) {

    server.send(
      400,
      "text/plain",
      "Falta indice"
    );

    return;
  }

  int idx =
    server.arg("idx").toInt();

  enviarComando(
    idx,
    "on"
  );

  server.sendHeader(
    "Location",
    "/"
  );

  server.send(
    303
  );
}


// ======================================================
// APAGAR
// ======================================================

void handleApagar() {

  if (!server.hasArg("idx")) {

    server.send(
      400,
      "text/plain",
      "Falta indice"
    );

    return;
  }

  int idx =
    server.arg("idx").toInt();

  enviarComando(
    idx,
    "off"
  );

  server.sendHeader(
    "Location",
    "/"
  );

  server.send(
    303
  );
}


// ======================================================
// GUARDAR TIEMPO
// ======================================================

void handleGuardarTiempo() {

  if (!server.hasArg("idx") ||
      !server.hasArg("tiempo")) {

    server.send(
      400,
      "text/plain",
      "Faltan datos"
    );

    return;
  }

  int idx =
    server.arg("idx").toInt();

  unsigned long tiempo =
    server.arg("tiempo").toInt();

  if (idx >= 0 &&
      idx < MAX_ESCLAVOS) {

    esclavos[idx].retardoSiguiente =
      tiempo;
  }

  server.sendHeader(
    "Location",
    "/"
  );

  server.send(
    303
  );
}


// ======================================================
// INICIAR SECUENCIA
// ======================================================

void handleIniciarSecuencia() {

  secuenciaActiva = false;

  cantidadSecuencia = 0;

  posicionSecuencia = 0;


  // ==================================================
  // CREAR ORDEN
  // ==================================================

  for (int i = 0; i < MAX_ESCLAVOS; i++) {

    if (!esclavos[i].usado)
      continue;

    if (!esclavos[i].registrado)
      continue;

    if (esclavos[i].bloqueado)
      continue;

    if (estadoConexion(i) != "ONLINE")
      continue;


    ordenSecuencia[
      cantidadSecuencia
    ] = i;

    cantidadSecuencia++;


    if (cantidadSecuencia >=
        MAX_ESCLAVOS) {

      break;
    }
  }


  // ==================================================
  // NO HAY ESCLAVOS
  // ==================================================

  if (cantidadSecuencia == 0) {

    server.sendHeader(
      "Location",
      "/"
    );

    server.send(
      303
    );

    return;
  }


  // ==================================================
  // PRIMER RETARDO
  // ==================================================

  int primero =
    ordenSecuencia[0];

  proximoEvento =
    millis() +
    (
      esclavos[primero]
      .retardoSiguiente
      * 1000UL
    );


  secuenciaActiva = true;


  server.sendHeader(
    "Location",
    "/"
  );

  server.send(
    303
  );
}


// ======================================================
// DETENER SECUENCIA
// ======================================================

void handleDetenerSecuencia() {

  secuenciaActiva = false;

  server.sendHeader(
    "Location",
    "/"
  );

  server.send(
    303
  );
}


// ======================================================
// PROCESAR SECUENCIA
// ======================================================

void procesarSecuencia() {

  if (!secuenciaActiva)
    return;

  if (cantidadSecuencia == 0) {

    secuenciaActiva = false;

    return;
  }


  // Todavía no llegó el momento
  if (
    (long)(
      millis() -
      proximoEvento
    ) < 0
  ) {

    return;
  }


  // ==================================================
  // ESCLAVO ACTUAL
  // ==================================================

  int idx =
    ordenSecuencia[
      posicionSecuencia
    ];


  // ==================================================
  // ENCENDER
  // ==================================================

  if (
    !esclavos[idx].bloqueado &&
    esclavos[idx].registrado &&
    estadoConexion(idx) == "ONLINE"
  ) {

    enviarComando(
      idx,
      "on"
    );
  }


  // ==================================================
  // SIGUIENTE
  // ==================================================

  posicionSecuencia++;


  // ==================================================
  // TERMINÓ
  // ==================================================

  if (
    posicionSecuencia >=
    cantidadSecuencia
  ) {

    secuenciaActiva = false;

    return;
  }


  // ==================================================
  // PROGRAMAR SIGUIENTE
  // ==================================================

  int siguiente =
    ordenSecuencia[
      posicionSecuencia
    ];

  proximoEvento =
    millis() +
    (
      esclavos[siguiente]
      .retardoSiguiente
      * 1000UL
    );
}


// ======================================================
// PÁGINA WEB
// ======================================================

void handleRoot() {

  // Primero actualizamos el estado REAL
  // de los relés.

  actualizarTodosLosEstados();


  String html;

  html += "<!DOCTYPE html>";
  html += "<html>";

  html += "<head>";

  html += "<meta charset='UTF-8'>";

  html += "<meta name='viewport' ";
  html += "content='width=device-width,initial-scale=1'>";

  html += "<meta http-equiv='refresh' content='5'>";

  html += "<title>CONTROL ESP32</title>";


  // ==================================================
  // CSS
  // ==================================================

  html += "<style>";

  html += "body{";
  html += "font-family:Arial;";
  html += "background:#eeeeee;";
  html += "margin:0;";
  html += "padding:15px;";
  html += "}";

  html += "h1{text-align:center;}";

  html += ".card{";
  html += "background:white;";
  html += "padding:15px;";
  html += "margin-bottom:15px;";
  html += "border-radius:10px;";
  html += "box-shadow:0 2px 5px rgba(0,0,0,.2);";
  html += "}";

  html += ".online{";
  html += "color:green;";
  html += "font-weight:bold;";
  html += "}";

  html += ".offline{";
  html += "color:red;";
  html += "font-weight:bold;";
  html += "}";

  html += "button{";
  html += "padding:10px 15px;";
  html += "margin:4px;";
  html += "border:0;";
  html += "border-radius:6px;";
  html += "font-size:16px;";
  html += "}";

  html += ".on{";
  html += "background:#4CAF50;";
  html += "color:white;";
  html += "}";

  html += ".off{";
  html += "background:#f44336;";
  html += "color:white;";
  html += "}";

  html += ".delete{";
  html += "background:#555;";
  html += "color:white;";
  html += "}";

  html += ".add{";
  html += "background:#2196F3;";
  html += "color:white;";
  html += "}";

  html += "input{";
  html += "width:80px;";
  html += "padding:8px;";
  html += "font-size:16px;";
  html += "}";

  html += "</style>";

  html += "</head>";

  html += "<body>";

  html += "<h1>CONTROL ESP32</h1>";


  // ==================================================
  // ESCLAVOS
  // ==================================================

  html += "<h2>ESCLAVOS</h2>";

  bool hayActivos = false;


  for (int i = 0;
       i < MAX_ESCLAVOS;
       i++) {

    if (!esclavos[i].usado)
      continue;

    if (!esclavos[i].registrado)
      continue;

    if (esclavos[i].bloqueado)
      continue;


    hayActivos = true;


    String estado =
      estadoConexion(i);


    html += "<div class='card'>";


    html += "<h3>";
    html += esclavos[i].id;
    html += "</h3>";


    // ==================================================
    // ONLINE / OFFLINE
    // ==================================================

    if (estado == "ONLINE") {

      html += "<p class='online'>";
      html += "ONLINE";
      html += "</p>";

    } else {

      html += "<p class='offline'>";
      html += "OFFLINE";
      html += "</p>";
    }


    // ==================================================
    // IP
    // ==================================================

    html += "<p>IP: ";

    html +=
      esclavos[i].ip.toString();

    html += "</p>";


    // ==================================================
    // RELAY
    // ==================================================

    html += "<p><b>RELAY: ";

    if (esclavos[i].estadoRelay) {

      html += "ON";

    } else {

      html += "OFF";
    }

    html += "</b></p>";


    // ==================================================
    // BOTONES
    // ==================================================

    if (estado == "ONLINE") {

      html += "<a href='/encender?idx=";
      html += String(i);
      html += "'>";

      html += "<button class='on'>";
      html += "ON";
      html += "</button>";

      html += "</a>";


      html += "<a href='/apagar?idx=";
      html += String(i);
      html += "'>";

      html += "<button class='off'>";
      html += "OFF";
      html += "</button>";

      html += "</a>";
    }


    // ==================================================
    // RETARDO
    // ==================================================

    html += "<form ";
    html += "action='/guardarTiempo' ";
    html += "method='GET'>";

    html += "Retardo antes de ON: ";

    html += "<input ";
    html += "type='number' ";
    html += "min='0' ";
    html += "name='tiempo' ";
    html += "value='";

    html +=
      String(
        esclavos[i].retardoSiguiente
      );

    html += "'>";

    html += " s ";


    html += "<input ";
    html += "type='hidden' ";
    html += "name='idx' ";
    html += "value='";

    html += String(i);

    html += "'>";


    html += "<button ";
    html += "type='submit'>";
    html += "GUARDAR";
    html += "</button>";


    html += "</form>";


    // ==================================================
    // ELIMINAR
    // ==================================================

    html += "<a href='/eliminar?idx=";

    html += String(i);

    html += "'>";

    html += "<button class='delete'>";
    html += "ELIMINAR";
    html += "</button>";

    html += "</a>";


    html += "</div>";
  }


  if (!hayActivos) {

    html += "<div class='card'>";
    html += "No hay esclavos agregados.";
    html += "</div>";
  }


  // ==================================================
  // PENDIENTES
  // ==================================================

  bool hayPendientes = false;


  for (int i = 0;
       i < MAX_ESCLAVOS;
       i++) {

    if (!esclavos[i].usado)
      continue;

    if (esclavos[i].bloqueado)
      continue;

    if (esclavos[i].registrado)
      continue;


    hayPendientes = true;


    html += "<div class='card'>";

    html += "<h3>NUEVO ESCLAVO</h3>";

    html += "<p>";
    html += esclavos[i].id;
    html += "</p>";

    html += "<p>";
    html += esclavos[i].ip.toString();
    html += "</p>";


    html += "<a href='/agregar?idx=";

    html += String(i);

    html += "'>";

    html += "<button class='add'>";
    html += "AGREGAR";
    html += "</button>";

    html += "</a>";


    html += "</div>";
  }


  // ==================================================
  // ELIMINADOS
  // ==================================================

  html += "<h2>ELIMINADOS</h2>";

  bool hayEliminados = false;


  for (int i = 0;
       i < MAX_ESCLAVOS;
       i++) {

    if (!esclavos[i].usado)
      continue;

    if (!esclavos[i].bloqueado)
      continue;


    hayEliminados = true;


    html += "<div class='card'>";

    html += "<h3>";
    html += esclavos[i].id;
    html += "</h3>";


    html += "<p>IP: ";
    html += esclavos[i].ip.toString();
    html += "</p>";


    html += "<a href='/agregar?idx=";

    html += String(i);

    html += "'>";

    html += "<button class='add'>";
    html += "AGREGAR NUEVAMENTE";
    html += "</button>";

    html += "</a>";


    html += "</div>";
  }


  if (!hayEliminados) {

    html += "<div class='card'>";
    html += "No hay esclavos eliminados.";
    html += "</div>";
  }


  // ==================================================
  // SECUENCIA
  // ==================================================

  html += "<div class='card'>";

  html += "<h2>SECUENCIA</h2>";


  if (secuenciaActiva) {

    html += "<p>";
    html += "<b>SECUENCIA ACTIVA</b>";
    html += "</p>";


    html += "<a href='/detenerSecuencia'>";

    html += "<button class='off'>";
    html += "DETENER SECUENCIA";
    html += "</button>";

    html += "</a>";

  }

  else {

    html += "<p>";
    html += "SECUENCIA DETENIDA";
    html += "</p>";


    html += "<a href='/iniciarSecuencia'>";

    html += "<button class='on'>";
    html += "INICIAR SECUENCIA";
    html += "</button>";

    html += "</a>";
  }


  html += "</div>";


  html += "</body>";

  html += "</html>";


  server.send(
    200,
    "text/html",
    html
  );
}


// ======================================================
// SETUP
// ======================================================

void setup() {

  Serial.begin(115200);


  // ==================================================
  // INICIALIZAR TABLA
  // ==================================================

  for (int i = 0;
       i < MAX_ESCLAVOS;
       i++) {

    esclavos[i].id = "";

    esclavos[i].ip =
      IPAddress(0, 0, 0, 0);

    esclavos[i].usado = false;

    esclavos[i].registrado = false;

    esclavos[i].bloqueado = false;

    esclavos[i].estadoRelay = false;

    esclavos[i].ultimoRegistro = 0;

    esclavos[i].retardoSiguiente = 10;
  }


  // ==================================================
  // ACCESS POINT
  // ==================================================

  WiFi.mode(WIFI_AP);


  WiFi.softAPConfig(
    local_IP,
    gateway,
    subnet
  );


  WiFi.softAP(
    AP_SSID,
    AP_PASSWORD
  );


  Serial.println();

  Serial.println(
    "================================="
  );

  Serial.println(
    "ESP-01 MAESTRO"
  );

  Serial.println(
    "================================="
  );


  Serial.print(
    "SSID: "
  );

  Serial.println(
    AP_SSID
  );


  Serial.print(
    "IP: "
  );

  Serial.println(
    WiFi.softAPIP()
  );


  // ==================================================
  // RUTAS
  // ==================================================

  server.on(
    "/",
    handleRoot
  );

  server.on(
    "/registrar",
    HTTP_POST,
    handleRegistrar
  );

  server.on(
    "/agregar",
    handleAgregar
  );

  server.on(
    "/eliminar",
    handleEliminar
  );

  server.on(
    "/encender",
    handleEncender
  );

  server.on(
    "/apagar",
    handleApagar
  );

  server.on(
    "/guardarTiempo",
    handleGuardarTiempo
  );

  server.on(
    "/iniciarSecuencia",
    handleIniciarSecuencia
  );

  server.on(
    "/detenerSecuencia",
    handleDetenerSecuencia
  );


  server.begin();


  Serial.println(
    "Servidor iniciado."
  );
}


// ======================================================
// LOOP
// ======================================================

void loop() {

  server.handleClient();

  procesarSecuencia();
}