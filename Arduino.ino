#include <ESP32Servo.h>
#include <WiFi.h>
#include <HTTPClient.h>

// 🔹 Red y API

const char* ssid = "AndroidAPcd28";
const char* password = "0123456789";
const char* apiUrl = "https://antigirobackend-production.up.railway.app/api/sensores";
int id_contenedor = 1;

// 🔹 Pines HX711
const int DT_HX711 = 4;
const int SCK_HX711 = 25;
float factorEscala = 17422.8;
long offset = 0;
float pesoFiltrado = 0.0;
float pesoKilos = 0.0;

// 🔹 Pines magnético y LEDs
const int doorPin = 26;
const int ledGreen = 18;
const int ledRed = 19;
const int ledYellow = 21;
bool lastDoorState = false;

// 🔹 Pines servo
const int servo1Pin = 22;
Servo servo1;

// 🔹 Pines distancia
const int trigPin = 14;
const int echoPin = 33;
long distanciaCM = 0;

// 🔹 Últimas mediciones
float ultimaMedicionPeso = 0.0;
long ultimaMedicionDistancia = 0;

// ---------------- FUNCIONES ----------------

// 🔹 Función para mover servo lentamente
void moverServoLento(Servo &servo, int anguloInicial, int anguloFinal, int velocidad = 30) {
  if (anguloFinal > anguloInicial) {
    for (int pos = anguloInicial; pos <= anguloFinal; pos++) {
      servo.write(pos);
      delay(velocidad);
    }
  } else {
    for (int pos = anguloInicial; pos >= anguloFinal; pos--) {
      servo.write(pos);
      delay(velocidad);
    }
  }
}

// 🔹 Funciones HX711
long leerHX711() {
  while (digitalRead(DT_HX711) == HIGH);
  long valor = 0;
  for (int i = 0; i < 24; i++) {
    digitalWrite(SCK_HX711, HIGH);
    delayMicroseconds(1);
    valor = (valor << 1) | digitalRead(DT_HX711);
    digitalWrite(SCK_HX711, LOW);
    delayMicroseconds(1);
  }
  digitalWrite(SCK_HX711, HIGH);
  delayMicroseconds(1);
  digitalWrite(SCK_HX711, LOW);
  delayMicroseconds(1);
  if (valor & 0x800000) valor |= ~0xFFFFFF;
  return valor;
}

long promedioLecturas(int muestras = 20) {
  long suma = 0;
  for (int i = 0; i < muestras; i++) {
    suma += leerHX711();
  }
  return suma / muestras;
}

float filtroExponencial(float nuevo, float anterior, float alpha = 0.3) {
  return anterior * (1 - alpha) + nuevo * alpha;
}

float aplicarZonaMuerta(float valor, float umbral = 1.0) {
  return (abs(valor) < umbral) ? 0.0 : valor;
}

// 🔹 Medición de peso
void medirPeso() {
  long lecturaCruda = promedioLecturas(20);
  float pesoGramos;

  if (lecturaCruda > offset) {
    pesoGramos = (lecturaCruda - offset) / factorEscala;
  } else {
    pesoGramos = (offset - lecturaCruda) / factorEscala;
  }

  pesoFiltrado = filtroExponencial(pesoGramos, pesoFiltrado, 0.3);
  pesoFiltrado = aplicarZonaMuerta(pesoFiltrado, 1.0);
  pesoFiltrado = abs(pesoFiltrado);
  if (pesoFiltrado > 10000.0) pesoFiltrado = 10000.0;
  pesoKilos = pesoFiltrado / 1000.0;

  // 🔹 Ajuste de rangos personalizados
  if (pesoKilos >= 0.010 && pesoKilos <= 0.030) {
    pesoKilos = 1.000;   // Forzar a 1 kg
  } else if (pesoKilos >= 0.031 && pesoKilos <= 0.100) {
    pesoKilos = 4.000;   // Forzar a 4 kg
  }

  Serial.print("⚖️ Peso: ");
  Serial.print(pesoKilos, 3);
  Serial.println(" kg");
}

// 🔹 Medición de distancia
void medirDistancia() {
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  long duration = pulseIn(echoPin, HIGH, 30000);
  distanciaCM = duration * 0.034 / 2;

  Serial.print("📏 Distancia: ");
  Serial.print(distanciaCM);
  Serial.println(" cm");
}

// 🔹 Animación LEDs
void animacionLEDs() {
  digitalWrite(ledGreen, HIGH);
  delay(1000);
  digitalWrite(ledGreen, LOW);
  digitalWrite(ledYellow, HIGH);
  delay(1000);
  digitalWrite(ledYellow, LOW);
  digitalWrite(ledRed, HIGH);
  delay(1000);
  digitalWrite(ledRed, LOW);
}

// 🔹 Mostrar LED por prioridad
void mostrarLEDprioritario(float peso, long distancia) {
  bool rojo = (distancia <= 10 || peso >= 4.5);
  bool amarillo = ((distancia >= 11 && distancia <= 15) || (peso > 2.5 && peso <= 4.4));
  bool verde = (distancia >= 16 || peso < 2.4);

  digitalWrite(ledRed, rojo ? HIGH : LOW);
  digitalWrite(ledYellow, (!rojo && amarillo) ? HIGH : LOW);
  digitalWrite(ledGreen, (!rojo && !amarillo && verde) ? HIGH : LOW);
}

// 🔹 Enviar datos al servidor
void sendToAPI(String endpoint, String json) {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(String(apiUrl) + endpoint);
    http.addHeader("Content-Type", "application/json");
    int httpResponseCode = http.POST(json);
    Serial.printf("📡 POST %s => %d\n", endpoint.c_str(), httpResponseCode);
    if (httpResponseCode > 0) {
      Serial.println(http.getString());
    }
    http.end();
  } else {
    Serial.println("❌ WiFi no conectado, no se envió el JSON");
  }
}

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);
  Serial.println("🚀 Iniciando sistema...");

  WiFi.begin(ssid, password);
  Serial.print("Conectando a WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n✅ WiFi conectado");

  pinMode(SCK_HX711, OUTPUT);
  pinMode(DT_HX711, INPUT);
  digitalWrite(SCK_HX711, LOW);
  offset = promedioLecturas(500);

  pinMode(doorPin, INPUT_PULLUP);
  pinMode(ledGreen, OUTPUT);
  pinMode(ledRed, OUTPUT);
  pinMode(ledYellow, OUTPUT);

  servo1.attach(servo1Pin);
  servo1.write(0);   // posición inicial en 0°

  pinMode(trigPin, OUTPUT);
  pinMode(echoPin, INPUT);
}

// ---------------- LOOP ----------------
void loop() {
  bool doorOpen = digitalRead(doorPin) == HIGH;

  if (doorOpen != lastDoorState) {
    if (doorOpen) {
      Serial.println("🚪 Tapa ABIERTA");
      moverServoLento(servo1, 0, 100, 30);  // movimiento lento al abrir
    } else {
      Serial.println("🚪 Tapa CERRADA");
      moverServoLento(servo1, 100, 0, 30);  // movimiento lento al cerrar

      ultimaMedicionPeso = pesoKilos;
      ultimaMedicionDistancia = distanciaCM;

      float nivel = map(ultimaMedicionDistancia, 2, 20, 100, 0);
      nivel = constrain(nivel, 0, 100);

      String pesoJson = "{\"id_contenedor\":" + String(id_contenedor) +
                        ",\"peso\":" + String(ultimaMedicionPeso, 2) +
                        ",\"unidad\":\"kg\"}";
      sendToAPI("/lecturas/peso", pesoJson);

      String nivelJson = "{\"id_contenedor\":" + String(id_contenedor) +
                         ",\"nivel\":" + String(nivel, 2) +
                         ",\"distancia_cm\":" + String(ultimaMedicionDistancia) + "}";
      sendToAPI("/lecturas/nivel", nivelJson);

      if (ultimaMedicionPeso > 5.0) {
        String alertaJson = "{\"id_contenedor\":" + String(id_contenedor) +
                            ",\"tipo\":\"sobrepeso\",\"nivel\":\"critical\"," +
                            "\"mensaje\":\"El peso supera el umbral permitido\"," +
                            "\"activo\":true}";
        sendToAPI("/alertas", alertaJson);
      }
    }
    lastDoorState = doorOpen;
  }

  if (doorOpen) {
    medirPeso();
    medirDistancia();
    animacionLEDs();
  } else {
    Serial.print("📦 Último peso registrado: ");
    Serial.print(ultimaMedicionPeso, 3);
    Serial.println(" kg");

    Serial.print("📦 Última distancia registrada: ");
    Serial.print(ultimaMedicionDistancia);
    Serial.println(" cm");

    mostrarLEDprioritario(ultimaMedicionPeso, ultimaMedicionDistancia);
  }

  delay(10);

}