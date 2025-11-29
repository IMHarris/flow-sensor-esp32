/*
 * Flow Sensor Reader for XIAO ESP32C3
 * Reads flow sensor pulses and communicates via UART with Raspberry Pi
 *
 * Hardware: Seeed Studio XIAO ESP32C3
 * - UART TX: GPIO21 (D6) - Connect to Pi RX
 * - UART RX: GPIO20 (D7) - Connect to Pi TX
 * - Flow Sensor: GPIO3 (D1)
 * - External LED: GPIO10 (D10) with 150-330Ω resistor
 *
 * UART Protocol:
 * - Pi sends 'R' -> ESP32C3 responds with 4-byte pulse count (little-endian)
 * - Pi sends 'M' + mode_byte -> ESP32C3 sets mode (0x00=production, 0x01=test)
 */

#include <Arduino.h>

// Pin definitions for XIAO ESP32C3
const gpio_num_t FLOW_PIN = GPIO_NUM_3;     // GPIO3 (D1) for flow sensor input
const gpio_num_t LED_PIN = GPIO_NUM_10;     // GPIO10 (D10) for external LED

// UART Configuration
// Serial1 uses default pins: TX=GPIO21 (D6), RX=GPIO20 (D7)
#define UART_BAUD_RATE    115200

// Flow sensor configuration
const int SIGNAL_MEASURE = FALLING;         // Sensor signal type

// Timing variables
unsigned long lastRead = 0;
unsigned long currentMillis = 0;
const unsigned long INTERVAL = 1000;        // Measurement interval in ms (1 second)

// Pulse tracking variables
volatile long pulsesCounter = 0;            // Main pulses counter (ISR updates this)
long pulsesCounterPrior = 0;                // Prior pulse count for reporting
float pulsesPerSecond = 0;

// Mode control
volatile uint8_t operationMode = 0x00;      // 0x00 = production mode, 0x01 = test mode

// Mutex for thread-safe access
portMUX_TYPE pulseMux = portMUX_INITIALIZER_UNLOCKED;
portMUX_TYPE dataMux = portMUX_INITIALIZER_UNLOCKED;

// Current data to send
volatile uint32_t currentData = 0;

// Forward declarations
void IRAM_ATTR pulseISR();
void uart_comm_task(void *arg);

void setup() {
  // Initialize Serial (USB CDC on ESP32C3)
  Serial.begin(115200);
  delay(1000);  // Give USB CDC time to initialize
  Serial.println("Flow Sensor - XIAO ESP32C3 (UART Mode)");
  Serial.println("Initializing...");

  // Configure LED pin
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // Configure flow sensor pin with internal pull-up
  pinMode(FLOW_PIN, INPUT_PULLUP);

  // Attach interrupt for flow sensor
  attachInterrupt(digitalPinToInterrupt(FLOW_PIN), pulseISR, SIGNAL_MEASURE);

  // Initialize UART (Serial1 on ESP32-C3)
  // Default pins: TX=GPIO21 (D6), RX=GPIO20 (D7)
  Serial.println("About to initialize Serial1...");
  Serial1.begin(UART_BAUD_RATE, SERIAL_8N1, 20, 21);  // Explicitly specify RX=20, TX=21
  Serial.printf("UART initialized at %d baud\n", UART_BAUD_RATE);
  Serial.println("TX: GPIO21 (D6), RX: GPIO20 (D7)");

  // Create UART communication task
  xTaskCreate(uart_comm_task, "uart_comm_task", 4096, NULL, 10, NULL);

  Serial.printf("Flow sensor on GPIO%d\n", FLOW_PIN);

  // Start timing
  lastRead = millis();

  Serial.println("Ready!");
}

/**
 * UART communication task
 * Handles serial communication with Raspberry Pi
 * Protocol:
 * - 'R' -> Read pulse count (responds with 4 bytes)
 * - 'M' + mode_byte -> Set mode (responds with 'A' for acknowledge)
 */
void uart_comm_task(void *arg) {
  Serial.println("UART: Task started");
  unsigned long lastDebug = 0;

  while (1) {
    // Periodic heartbeat
    if (millis() - lastDebug >= 5000) {
      Serial.println("UART: Task alive, waiting for commands...");
      lastDebug = millis();
    }

    // Check if data available from Pi
    if (Serial1.available()) {
      char cmd = Serial1.read();
      Serial.printf("UART: Received command: 0x%02X ('%c')\n", cmd, cmd);

      if (cmd == 'R') {
        // Read request - send pulse count
        uint32_t dataToSend;
        uint8_t mode;

        portENTER_CRITICAL(&dataMux);
        mode = operationMode;
        dataToSend = currentData;
        portEXIT_CRITICAL(&dataMux);

        if (mode != 0x00) {
          // Test mode - generate random data
          if (random(1000) < 200) {
            dataToSend = 0;
          } else {
            dataToSend = random(1024);
          }
        }

        Serial.printf("UART: Sending response: %lu (0x%08X)\n", dataToSend, dataToSend);

        // Send 4 bytes (little-endian)
        Serial1.write((uint8_t)(dataToSend & 0xFF));
        Serial1.write((uint8_t)((dataToSend >> 8) & 0xFF));
        Serial1.write((uint8_t)((dataToSend >> 16) & 0xFF));
        Serial1.write((uint8_t)((dataToSend >> 24) & 0xFF));

        Serial.println("UART: Response sent");

      } else if (cmd == 'M') {
        // Mode change request - read next byte
        Serial.println("UART: Mode change requested, waiting for mode byte...");
        unsigned long timeout = millis() + 100; // 100ms timeout
        while (!Serial1.available() && millis() < timeout) {
          vTaskDelay(1 / portTICK_PERIOD_MS);
        }

        if (Serial1.available()) {
          uint8_t newMode = Serial1.read();
          portENTER_CRITICAL(&dataMux);
          operationMode = newMode;
          portEXIT_CRITICAL(&dataMux);
          Serial.printf("UART: Mode changed to 0x%02X\n", operationMode);

          // Send acknowledgment
          Serial1.write('A');
          Serial.println("UART: Acknowledgment sent");
        } else {
          Serial.println("UART: Timeout waiting for mode byte");
        }
      } else {
        Serial.printf("UART: Unknown command: 0x%02X\n", cmd);
      }
    }

    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}

/**
 * Interrupt Service Routine for flow sensor pulses
 */
void IRAM_ATTR pulseISR() {
  portENTER_CRITICAL_ISR(&pulseMux);
  pulsesCounter++;
  portEXIT_CRITICAL_ISR(&pulseMux);
}

void loop() {
  currentMillis = millis();

  // Handle millis() rollover (happens every ~49 days)
  if (currentMillis < lastRead) {
    Serial.println("Timer rollover detected, resetting counters");
    portENTER_CRITICAL(&pulseMux);
    pulsesCounter = 0;
    portEXIT_CRITICAL(&pulseMux);
    lastRead = currentMillis;
    return;
  }

  // Check if it's time to take a reading
  if (currentMillis - lastRead >= INTERVAL) {
    // Safely read and reset pulse counter
    portENTER_CRITICAL(&pulseMux);
    long pulses = pulsesCounter;
    pulsesCounter = 0;
    portEXIT_CRITICAL(&pulseMux);

    // Calculate pulses per second
    unsigned long elapsed = currentMillis - lastRead;
    pulsesPerSecond = (1000.0 * pulses) / elapsed;

    // Update prior count for reporting
    pulsesCounterPrior = pulses;

    // Update current data with thread safety
    portENTER_CRITICAL(&dataMux);
    currentData = (uint32_t)pulsesCounterPrior;
    portEXIT_CRITICAL(&dataMux);

    // Update LED - on if flow detected, off if no flow
    digitalWrite(LED_PIN, (pulses > 0) ? HIGH : LOW);

    // Debug output
    Serial.printf("Pulses/sec: %.2f (Count: %ld, Elapsed: %lu ms)\n",
                  pulsesPerSecond, pulses, elapsed);

    // Reset timing
    lastRead = currentMillis;
  }

  // Small delay to prevent watchdog issues
  delay(1);
}