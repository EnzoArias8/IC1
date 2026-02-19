#include <SoftwareSerial.h>

const int SENSOR_TEMP_PIN = A0; 
const int POTENCIOMETRO_PIN = A1; 
const int HALL_PIN = 2;           
const int PIN_MOTOR_PWM = 6;      

const unsigned long INTERVALO_ENVIO = 1000; 
const float CALIBRACION_TEMP = 2.5;         

const float TEMP_ENCENDIDO = 25.0;   
const float TEMP_MAXIMA = 40.0;      
const int PWM_MINIMO = 60;           
const int PWM_MAXIMO = 180;          

volatile unsigned long microsUltimoPulso = 0;
volatile unsigned long periodoMicros = 0;
volatile bool hayNuevosDatos = false;

float rpmReales = 0.0;
unsigned long ultimoPulsoValido = 0; 
bool modoAutomatico = false; 
int velocidadPWM = 0;        
bool motorEstabaGirando = false; 

SoftwareSerial bluetooth(10, 11); 

void detectarPasoIman() {
  delayMicroseconds(200); 
  if (digitalRead(HALL_PIN) == HIGH) return; 

  unsigned long tiempoActual = micros();
  if (tiempoActual - microsUltimoPulso > 10000) { 
    if (microsUltimoPulso > 0) {
      periodoMicros = tiempoActual - microsUltimoPulso;
      hayNuevosDatos = true;
    }
    microsUltimoPulso = tiempoActual;
  }
}

float obtenerTemperatura() {
  long suma = 0;
  for(int i=0; i<10; i++) {
    suma += analogRead(SENSOR_TEMP_PIN);
    delay(1);
  }
  float promedio = suma / 10.0;
  
  float voltaje = promedio * (5.0 / 1023.0);
  return ((voltaje - 0.5) * 100.0) + CALIBRACION_TEMP;
}

void setup() {
  pinMode(HALL_PIN, INPUT_PULLUP);
  pinMode(PIN_MOTOR_PWM, OUTPUT); 
  pinMode(POTENCIOMETRO_PIN, INPUT); 

  attachInterrupt(digitalPinToInterrupt(HALL_PIN), detectarPasoIman, FALLING);

  Serial.begin(9600);
  bluetooth.begin(9600);
  
  Serial.println("--- Sistema Centralizado (Escudo EMI Activado) ---");
  Serial.println("Modo Inicial: MANUAL (Use el Potenciometro)");
}

void loop() {
  static unsigned long ultimaVezEnviado = 0;
  static float tempC = 25.0; 
  unsigned long ahora = millis();

  // COMANDOS BLUETOOTH
  if (bluetooth.available()) {
    char dato = bluetooth.read();
    if (dato == 'M' || dato == 'm') { 
      modoAutomatico = false; 
      Serial.println("Comando: MODO MANUAL");
    }
    if (dato == 'A' || dato == 'a') { 
      modoAutomatico = true; 
      Serial.println("Comando: MODO AUTOMATICO");
    }
  }

  // MODO MANUAL
  if (!modoAutomatico) {
    int lecturaPote = analogRead(POTENCIOMETRO_PIN); 
    
    if (motorEstabaGirando) {
      if (lecturaPote < 10) {
        velocidadPWM = 0;
        motorEstabaGirando = false;
      } else {
        velocidadPWM = map(lecturaPote, 10, 1023, PWM_MINIMO, 255);
      }
    } else {
      if (lecturaPote > 30) {
        velocidadPWM = map(lecturaPote, 30, 1023, PWM_MINIMO, 255);
        analogWrite(PIN_MOTOR_PWM, 200); 
        delay(80);                       
        motorEstabaGirando = true;       
      } else {
        velocidadPWM = 0;
      }
    }
    analogWrite(PIN_MOTOR_PWM, velocidadPWM);
  }

  // CALCULO Y SUAVIZADO DE RPM
  if (hayNuevosDatos) {
    unsigned long p;
    noInterrupts();
    p = periodoMicros;
    hayNuevosDatos = false;
    interrupts();
    
    if (p > 0) {
      float rpmInstante = (60.0f * 1000000.0f) / p;
      
      // FILTRO INTELIGENTE: Validar límites lógicos físicos (< 6000 RPM)
      if (rpmInstante < 6000) {
        if (rpmReales == 0) {
          rpmReales = rpmInstante; 
        } else {
          // Filtro suavizador para amortiguar saltos visuales
          rpmReales = (rpmReales * 0.80) + (rpmInstante * 0.20); 
        }
        ultimoPulsoValido = micros(); 
      }
    }
  }
  
  // Timeout: Verificamos cuánto tiempo pasó desde el ÚLTIMO PULSO VÁLIDO.
  if (micros() - ultimoPulsoValido > 2000000UL) {
    rpmReales = 0; 
  }

  // ENVIO DE DATOS (1 vez por segundo)
  if (ahora - ultimaVezEnviado >= INTERVALO_ENVIO) {
    ultimaVezEnviado = ahora;

    analogWrite(PIN_MOTOR_PWM, 0); 
    delay(5); 
    tempC = obtenerTemperatura(); 

    // MODO AUTOMATICO
    if (modoAutomatico) {
      if (motorEstabaGirando) {
        if (tempC < (TEMP_ENCENDIDO - 1.0)) {
          velocidadPWM = 0;
          motorEstabaGirando = false;
        } else if (tempC > TEMP_MAXIMA) {
          velocidadPWM = PWM_MAXIMO;
        } else {
          velocidadPWM = map(tempC, (TEMP_ENCENDIDO - 1.0), TEMP_MAXIMA, PWM_MINIMO, PWM_MAXIMO);
        }
      } else {
        if (tempC >= TEMP_ENCENDIDO) {
          velocidadPWM = map(tempC, TEMP_ENCENDIDO, TEMP_MAXIMA, PWM_MINIMO, PWM_MAXIMO);
          analogWrite(PIN_MOTOR_PWM, 200); 
          delay(80);
          motorEstabaGirando = true;
        } else {
          velocidadPWM = 0;
        }
      }
      analogWrite(PIN_MOTOR_PWM, velocidadPWM);
    }

    bluetooth.print(tempC, 1);
    bluetooth.print(",");
    bluetooth.println(rpmReales, 0);

    Serial.print("Modo: "); Serial.print(modoAutomatico ? "AUTO" : "MANUAL");
    Serial.print(" | PWM: "); Serial.print(velocidadPWM);
    Serial.print(" | Temp Limpia: "); Serial.print(tempC, 1);
    Serial.print(" C | RPM: "); Serial.println(rpmReales, 0);
  }
}
