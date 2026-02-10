#include <SoftwareSerial.h>

// --- Configuración de Pines ---
const int SENSOR_TEMP_PIN = A0; 
const int HALL_PIN = 2;         

// --- CALIBRACIÓN ---
const unsigned long INTERVALO_ENVIO = 1000; 
const float CALIBRACION_TEMP = 6.0;         

const int MUESTRAS_PROMEDIO = 20;

// --- Variables del Sensor Hall ---
volatile unsigned long microsUltimoPulso = 0;
volatile unsigned long periodoMicros = 0;
volatile bool hayNuevosDatos = false;

// Variables de visualización
float rpmReales = 0.0;

SoftwareSerial bluetooth(10, 11); 

// INTERRUPCIÓN
void detectarPasoIman() {
  unsigned long tiempoActual = micros();
  // Filtro de 5ms
  if (tiempoActual - microsUltimoPulso > 5000) { 
    if (microsUltimoPulso > 0) {
      periodoMicros = tiempoActual - microsUltimoPulso;
      hayNuevosDatos = true;
    }
    microsUltimoPulso = tiempoActual;
  }
}

// LECTURA DE TEMPERATURA
float obtenerTemperatura() {
  int suma = 0;
  for(int i=0; i<MUESTRAS_PROMEDIO; i++) {
    suma += analogRead(SENSOR_TEMP_PIN);
    delay(2);
  }
  float promedio = suma / (float)MUESTRAS_PROMEDIO;
  
  float voltaje = promedio * (5.0 / 1023.0);
  float tempBase = (voltaje - 0.5) * 100.0;
  
  return tempBase + CALIBRACION_TEMP;
}

void setup() {
  pinMode(HALL_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(HALL_PIN), detectarPasoIman, FALLING);

  Serial.begin(9600);
  bluetooth.begin(9600);
  
  Serial.println("--- Sistema Iniciado ---");
}

void loop() {
  static unsigned long ultimaVezEnviado = 0;
  unsigned long ahora = millis();

  // 1. CÁLCULO DE RPM
  if (hayNuevosDatos) {
    unsigned long p;
    noInterrupts();
    p = periodoMicros;
    hayNuevosDatos = false;
    interrupts();
    
    if (p > 0) {
      rpmReales = (60.0f * 1000000.0f) / p;
    }
  }
  
  // Timeout: Si no hay señal en 2 segundos, es 0 RPM
  if (micros() - microsUltimoPulso > 2000000UL) {
    rpmReales = 0; 
  }

  // 2. ENVÍO DE DATOS
  if (ahora - ultimaVezEnviado >= INTERVALO_ENVIO) {
    ultimaVezEnviado = ahora;

    float tempC = obtenerTemperatura();

    // Enviar a la App
    bluetooth.print(tempC, 1);
    bluetooth.print(",");
    bluetooth.println(rpmReales, 0);

    // Monitor Serie
    Serial.print("Temp: "); Serial.print(tempC, 1);
    Serial.print(" C | RPM: "); Serial.println(rpmReales, 0);
  }
}
