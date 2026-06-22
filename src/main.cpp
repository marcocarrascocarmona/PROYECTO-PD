#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Adafruit_VL53L0X.h>
#include <Adafruit_SSD1306.h>
#include <Adafruit_GFX.h>

// =====================================================
// PINES
// =====================================================

#define PIN_SDA     21
#define PIN_SCL     22
#define PIN_BUZZER  25    // Buzzer activo
#define PIN_MOTOR   26    // Motor vibrador con transistor

// =====================================================
// WIFI DEL BASTON
// =====================================================

const char* WIFI_SSID = "SmartCane";
const char* WIFI_PASS = "12345678";

WebServer server(80);

// =====================================================
// PANTALLA OLED
// =====================================================

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1

Adafruit_VL53L0X sensor = Adafruit_VL53L0X();
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// =====================================================
// ESTADOS DEL SISTEMA
// =====================================================

enum EstadoSistema {
  SIN_SENAL,
  SEGURO,
  ATENCION,
  PRECAUCION,
  PELIGRO
};

EstadoSistema estadoActual = SIN_SENAL;

// =====================================================
// VARIABLES DE DISTANCIA
// =====================================================

const int DISTANCIA_MAXIMA = 999;

const int NUM_MUESTRAS = 5;
int muestras[NUM_MUESTRAS] = {999, 999, 999, 999, 999};
int indiceMuestra = 0;

int distanciaFiltrada = 999;

// =====================================================
// TEMPORIZADORES
// =====================================================

unsigned long tSensor = 0;
unsigned long tPantalla = 0;
unsigned long tSerial = 0;
unsigned long tBuzzer = 0;
unsigned long tMotor = 0;

const unsigned long INTERVALO_SENSOR = 100;
const unsigned long INTERVALO_PANTALLA = 150;
const unsigned long INTERVALO_SERIAL = 500;

bool buzzerEncendido = false;
bool motorEncendido = false;

unsigned long contadorPeligro = 0;
bool estabaEnPeligro = false;

// =====================================================
// WEB HTML ACCESIBLE
// =====================================================

const char PAGINA_WEB[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="es">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>SmartCane Assist</title>

  <style>
    body {
      font-family: Arial, sans-serif;
      background: #0b1020;
      color: white;
      margin: 0;
      padding: 20px;
      text-align: center;
    }

    main {
      max-width: 600px;
      margin: auto;
    }

    h1 {
      font-size: 2.2rem;
      margin-bottom: 10px;
    }

    .card {
      background: #172036;
      border-radius: 20px;
      padding: 25px;
      margin: 20px 0;
      box-shadow: 0 0 20px rgba(0,0,0,0.4);
    }

    .estado {
      font-size: 3rem;
      font-weight: bold;
      margin: 20px 0;
    }

    .distancia {
      font-size: 2.4rem;
      margin: 15px 0;
    }

    .seguro {
      color: #5cff8d;
    }

    .atencion {
      color: #ffe55c;
    }

    .precaucion {
      color: #ff9f43;
    }

    .peligro {
      color: #ff4d4d;
      animation: parpadeo 0.7s infinite;
    }

    .sinsenal {
      color: #aaaaaa;
    }

    @keyframes parpadeo {
      0% { opacity: 1; }
      50% { opacity: 0.35; }
      100% { opacity: 1; }
    }

    button {
      width: 100%;
      padding: 22px;
      margin: 10px 0;
      border: none;
      border-radius: 15px;
      font-size: 1.3rem;
      font-weight: bold;
      background: #2f80ed;
      color: white;
    }

    button:focus {
      outline: 5px solid yellow;
    }

    .danger {
      background: #d63031;
    }

    .secondary {
      background: #636e72;
    }

    .barra {
      width: 100%;
      height: 30px;
      background: #333;
      border-radius: 20px;
      overflow: hidden;
      margin-top: 20px;
    }

    .relleno {
      height: 100%;
      width: 0%;
      background: white;
      transition: width 0.3s;
    }

    .info {
      font-size: 1.1rem;
      line-height: 1.5;
      color: #dcdcdc;
    }
  </style>
</head>

<body>
  <main>
    <h1>SmartCane Assist</h1>

    <p class="info">
      Panel accesible del bastón inteligente. 
      Esta página puede leer en voz alta el estado del bastón y hacer vibrar el móvil.
    </p>

    <section class="card" aria-live="assertive" aria-label="Estado actual del bastón">
      <p>Estado actual</p>
      <div id="estado" class="estado sinsenal">SIN SEÑAL</div>

      <p>Distancia detectada</p>
      <div id="distancia" class="distancia">--- cm</div>

      <div class="barra" aria-hidden="true">
        <div id="barra" class="relleno"></div>
      </div>
    </section>

    <section class="card">
      <button onclick="repetirEstado()" aria-label="Repetir estado actual por voz">
        Repetir estado
      </button>

      <button onclick="toggleVoz()" aria-label="Activar o desactivar voz">
        Voz: <span id="vozTexto">ACTIVADA</span>
      </button>

      <button onclick="toggleVibracion()" aria-label="Activar o desactivar vibración del móvil">
        Vibración móvil: <span id="vibTexto">ACTIVADA</span>
      </button>

      <button class="secondary" onclick="leerAyuda()" aria-label="Escuchar ayuda de uso">
        Escuchar ayuda
      </button>
    </section>

    <section class="card">
      <p class="info" id="mensaje">
        Conectado al bastón. Esperando datos del sensor.
      </p>
      <p class="info">
        Red WiFi: SmartCane<br>
        Dirección: 192.168.4.1
      </p>
    </section>
  </main>

  <script>
    let vozActiva = true;
    let vibracionActiva = true;
    let ultimoEstado = "";
    let ultimoTextoHablado = "";
    let ultimaVibracion = 0;

    function hablar(texto) {
      if (!vozActiva) return;
      if (!("speechSynthesis" in window)) return;

      if (texto === ultimoTextoHablado) return;
      ultimoTextoHablado = texto;

      speechSynthesis.cancel();

      const mensaje = new SpeechSynthesisUtterance(texto);
      mensaje.lang = "es-ES";
      mensaje.rate = 1;
      mensaje.pitch = 1;
      speechSynthesis.speak(mensaje);
    }

    function vibrarPatron(estado) {
      if (!vibracionActiva) return;
      if (!navigator.vibrate) return;

      const ahora = Date.now();

      if (ahora - ultimaVibracion < 1200) return;
      ultimaVibracion = ahora;

      if (estado === "ATENCION") {
        navigator.vibrate([150]);
      } else if (estado === "PRECAUCION") {
        navigator.vibrate([150, 100, 150]);
      } else if (estado === "PELIGRO") {
        navigator.vibrate([500, 150, 500]);
      }
    }

    function textoParaVoz(estado, distancia) {
      if (estado === "SEGURO") {
        return "Camino seguro. No hay obstáculos cercanos.";
      }

      if (estado === "ATENCION") {
        return "Atención. Obstáculo detectado a " + distancia + " centímetros.";
      }

      if (estado === "PRECAUCION") {
        return "Precaución. Obstáculo cerca, a " + distancia + " centímetros.";
      }

      if (estado === "PELIGRO") {
        return "Peligro. Obstáculo muy cerca, a " + distancia + " centímetros.";
      }

      return "Sin señal del sensor.";
    }

    function claseEstado(estado) {
      if (estado === "SEGURO") return "estado seguro";
      if (estado === "ATENCION") return "estado atencion";
      if (estado === "PRECAUCION") return "estado precaucion";
      if (estado === "PELIGRO") return "estado peligro";
      return "estado sinsenal";
    }

    function actualizarBarra(estado) {
      const barra = document.getElementById("barra");

      if (estado === "SEGURO") barra.style.width = "15%";
      else if (estado === "ATENCION") barra.style.width = "40%";
      else if (estado === "PRECAUCION") barra.style.width = "70%";
      else if (estado === "PELIGRO") barra.style.width = "100%";
      else barra.style.width = "0%";
    }

    async function actualizarDatos() {
      try {
        const respuesta = await fetch("/api/status");
        const datos = await respuesta.json();

        const estado = datos.estado;
        const distancia = datos.distancia;
        const peligros = datos.peligros;

        const estadoDiv = document.getElementById("estado");
        const distanciaDiv = document.getElementById("distancia");
        const mensaje = document.getElementById("mensaje");

        estadoDiv.textContent = estado;
        estadoDiv.className = claseEstado(estado);

        if (distancia >= 999) {
          distanciaDiv.textContent = "--- cm";
        } else {
          distanciaDiv.textContent = distancia + " cm";
        }

        mensaje.textContent = "Alertas de peligro detectadas: " + peligros;

        actualizarBarra(estado);

        if (estado !== ultimoEstado) {
          hablar(textoParaVoz(estado, distancia));
          ultimoEstado = estado;
        }

        if (estado === "ATENCION" || estado === "PRECAUCION" || estado === "PELIGRO") {
          vibrarPatron(estado);
        }

      } catch (error) {
        document.getElementById("mensaje").textContent = "No se reciben datos del bastón.";
      }
    }

    function repetirEstado() {
      const estado = document.getElementById("estado").textContent;
      const distanciaTexto = document.getElementById("distancia").textContent;
      hablar("Estado actual: " + estado + ". Distancia: " + distanciaTexto);
    }

    function toggleVoz() {
      vozActiva = !vozActiva;
      document.getElementById("vozTexto").textContent = vozActiva ? "ACTIVADA" : "DESACTIVADA";

      if (vozActiva) {
        hablar("Voz activada");
      } else {
        speechSynthesis.cancel();
      }
    }

    function toggleVibracion() {
      vibracionActiva = !vibracionActiva;
      document.getElementById("vibTexto").textContent = vibracionActiva ? "ACTIVADA" : "DESACTIVADA";

      if (vibracionActiva && navigator.vibrate) {
        navigator.vibrate([200]);
      }
    }

    function leerAyuda() {
      hablar("SmartCane Assist. Esta página informa del estado del bastón. Si hay un obstáculo, el móvil puede hablar y vibrar. Usa el botón repetir estado para escuchar la información actual.");
    }

    setInterval(actualizarDatos, 500);
    actualizarDatos();
  </script>
</body>
</html>
)rawliteral";

// =====================================================
// FUNCIONES AUXILIARES
// =====================================================

String textoEstado(EstadoSistema estado) {
  switch (estado) {
    case SEGURO:
      return "SEGURO";
    case ATENCION:
      return "ATENCION";
    case PRECAUCION:
      return "PRECAUCION";
    case PELIGRO:
      return "PELIGRO";
    case SIN_SENAL:
    default:
      return "SIN_SENAL";
  }
}

EstadoSistema calcularEstado(int distancia) {
  if (distancia >= DISTANCIA_MAXIMA) {
    return SIN_SENAL;
  }

  if (distancia > 150) {
    return SEGURO;
  } else if (distancia > 100) {
    return ATENCION;
  } else if (distancia > 50) {
    return PRECAUCION;
  } else {
    return PELIGRO;
  }
}

int calcularMediaMovil(int nuevaLectura) {
  muestras[indiceMuestra] = nuevaLectura;
  indiceMuestra++;

  if (indiceMuestra >= NUM_MUESTRAS) {
    indiceMuestra = 0;
  }

  long suma = 0;

  for (int i = 0; i < NUM_MUESTRAS; i++) {
    suma += muestras[i];
  }

  return suma / NUM_MUESTRAS;
}

// =====================================================
// LECTURA DEL SENSOR
// =====================================================

void leerSensor() {
  VL53L0X_RangingMeasurementData_t medida;
  sensor.rangingTest(&medida, false);

  int distanciaNueva = DISTANCIA_MAXIMA;

  if (medida.RangeStatus != 4) {
    distanciaNueva = medida.RangeMilliMeter / 10;

    if (distanciaNueva <= 0 || distanciaNueva > 250) {
      distanciaNueva = DISTANCIA_MAXIMA;
    }
  }

  distanciaFiltrada = calcularMediaMovil(distanciaNueva);
  estadoActual = calcularEstado(distanciaFiltrada);

  if (estadoActual == PELIGRO && !estabaEnPeligro) {
    contadorPeligro++;
    estabaEnPeligro = true;
  }

  if (estadoActual != PELIGRO) {
    estabaEnPeligro = false;
  }
}

// =====================================================
// BUZZER ACTIVO
// =====================================================

void actualizarBuzzer() {
  unsigned long ahora = millis();

  unsigned long intervalo = 0;
  unsigned long duracionPitido = 0;

  switch (estadoActual) {
    case SEGURO:
    case SIN_SENAL:
      digitalWrite(PIN_BUZZER, LOW);
      buzzerEncendido = false;
      return;

    case ATENCION:
      intervalo = 1000;
      duracionPitido = 100;
      break;

    case PRECAUCION:
      intervalo = 500;
      duracionPitido = 120;
      break;

    case PELIGRO:
      intervalo = 200;
      duracionPitido = 160;
      break;
  }

  if (!buzzerEncendido && ahora - tBuzzer >= intervalo) {
    digitalWrite(PIN_BUZZER, HIGH);
    buzzerEncendido = true;
    tBuzzer = ahora;
  }

  if (buzzerEncendido && ahora - tBuzzer >= duracionPitido) {
    digitalWrite(PIN_BUZZER, LOW);
    buzzerEncendido = false;
  }
}

// =====================================================
// MOTOR VIBRADOR
// =====================================================

void actualizarMotor() {
  unsigned long ahora = millis();

  unsigned long intervalo = 0;
  unsigned long duracionVibracion = 0;

  switch (estadoActual) {
    case SEGURO:
    case SIN_SENAL:
      digitalWrite(PIN_MOTOR, LOW);
      motorEncendido = false;
      return;

    case ATENCION:
      intervalo = 1000;
      duracionVibracion = 150;
      break;

    case PRECAUCION:
      intervalo = 500;
      duracionVibracion = 220;
      break;

    case PELIGRO:
      digitalWrite(PIN_MOTOR, HIGH);
      motorEncendido = true;
      return;
  }

  if (!motorEncendido && ahora - tMotor >= intervalo) {
    digitalWrite(PIN_MOTOR, HIGH);
    motorEncendido = true;
    tMotor = ahora;
  }

  if (motorEncendido && ahora - tMotor >= duracionVibracion) {
    digitalWrite(PIN_MOTOR, LOW);
    motorEncendido = false;
  }
}

// =====================================================
// OLED
// =====================================================

void dibujarBarraPeligro() {
  int nivel = 0;

  switch (estadoActual) {
    case SEGURO:
      nivel = 1;
      break;
    case ATENCION:
      nivel = 3;
      break;
    case PRECAUCION:
      nivel = 6;
      break;
    case PELIGRO:
      nivel = 10;
      break;
    case SIN_SENAL:
    default:
      nivel = 0;
      break;
  }

  int x = 0;
  int y = 56;
  int anchoTotal = 120;
  int alto = 7;

  display.drawRect(x, y, anchoTotal, alto, SSD1306_WHITE);

  int anchoRelleno = map(nivel, 0, 10, 0, anchoTotal - 2);

  if (anchoRelleno > 0) {
    display.fillRect(x + 1, y + 1, anchoRelleno, alto - 2, SSD1306_WHITE);
  }
}

void actualizarPantalla() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("SmartCane ESP32");

  display.setCursor(0, 12);
  display.print("Estado: ");
  display.println(textoEstado(estadoActual));

  display.setTextSize(2);
  display.setCursor(0, 27);

  if (distanciaFiltrada < DISTANCIA_MAXIMA) {
    display.print(distanciaFiltrada);
    display.print(" cm");
  } else {
    display.print("--- cm");
  }

  display.setTextSize(1);
  display.setCursor(0, 47);
  display.print("IP: ");
  display.print(WiFi.softAPIP());

  dibujarBarraPeligro();

  display.display();
}

// =====================================================
// MONITOR SERIE
// =====================================================

void imprimirDiagnostico() {
  Serial.print("Distancia: ");

  if (distanciaFiltrada < DISTANCIA_MAXIMA) {
    Serial.print(distanciaFiltrada);
    Serial.print(" cm");
  } else {
    Serial.print("Fuera de rango");
  }

  Serial.print(" | Estado: ");
  Serial.print(textoEstado(estadoActual));

  Serial.print(" | Peligros: ");
  Serial.print(contadorPeligro);

  Serial.print(" | IP Web: ");
  Serial.println(WiFi.softAPIP());
}

// =====================================================
// SERVIDOR WEB
// =====================================================

void configurarServidorWeb() {
  server.on("/", []() {
    server.send_P(200, "text/html", PAGINA_WEB);
  });

  server.on("/api/status", []() {
    String json = "{";
    json += "\"distancia\":";
    json += distanciaFiltrada;
    json += ",";
    json += "\"estado\":\"";
    json += textoEstado(estadoActual);
    json += "\",";
    json += "\"peligros\":";
    json += contadorPeligro;
    json += "}";

    server.send(200, "application/json", json);
  });

  server.begin();

  Serial.println("Servidor web iniciado");
  Serial.print("Conectate a la red WiFi: ");
  Serial.println(WIFI_SSID);
  Serial.print("Contrasena: ");
  Serial.println(WIFI_PASS);
  Serial.print("Abre en el navegador: http://");
  Serial.println(WiFi.softAPIP());
}

// =====================================================
// ERRORES
// =====================================================

void errorSensor() {
  Serial.println("ERROR: Sensor VL53L0X no encontrado");

  while (true) {
    digitalWrite(PIN_BUZZER, HIGH);
    digitalWrite(PIN_MOTOR, HIGH);
    delay(150);

    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_MOTOR, LOW);
    delay(300);
  }
}

void errorPantalla() {
  Serial.println("ERROR: Pantalla OLED no encontrada");

  while (true) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(500);
    digitalWrite(PIN_BUZZER, LOW);
    delay(500);
  }
}

// =====================================================
// SETUP
// =====================================================

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_MOTOR, OUTPUT);

  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_MOTOR, LOW);

  Wire.begin(PIN_SDA, PIN_SCL);

  Serial.println();
  Serial.println("================================");
  Serial.println(" SmartCane ESP32 + Web Accesible");
  Serial.println("================================");

  if (!sensor.begin()) {
    errorSensor();
  }

  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    errorPantalla();
  }

  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_SSID, WIFI_PASS);

  configurarServidorWeb();

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(2);
  display.setCursor(0, 0);
  display.println("SmartCane");

  display.setTextSize(1);
  display.setCursor(0, 35);
  display.println("Web accesible ON");
  display.print("IP: ");
  display.println(WiFi.softAPIP());

  display.display();

  digitalWrite(PIN_BUZZER, HIGH);
  digitalWrite(PIN_MOTOR, HIGH);
  delay(200);
  digitalWrite(PIN_BUZZER, LOW);
  digitalWrite(PIN_MOTOR, LOW);

  delay(1500);

  Serial.println("Sistema listo.");
}

// =====================================================
// LOOP PRINCIPAL
// =====================================================

void loop() {
  unsigned long ahora = millis();

  server.handleClient();

  if (ahora - tSensor >= INTERVALO_SENSOR) {
    tSensor = ahora;
    leerSensor();
  }

  if (ahora - tPantalla >= INTERVALO_PANTALLA) {
    tPantalla = ahora;
    actualizarPantalla();
  }

  actualizarBuzzer();
  actualizarMotor();

  if (ahora - tSerial >= INTERVALO_SERIAL) {
    tSerial = ahora;
    imprimirDiagnostico();
  }
}