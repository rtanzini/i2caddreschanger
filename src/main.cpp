
#include <Arduino.h>
#include <Wire.h>

#define MULTIPLE_SENORS // Comment out to change I2C address!
#define GY_I2C_CLK_FREQUNCE  200000

byte GY_US42_ADDR = 0x76;     // GY-US42v2 I2C default address is 0x70 7bit 0xE0 8bit wire axpects 7bit.
byte NEW_GY_US42_ADDR = 0x76; // GY_US42v2 I2C 7bit address to change to when a user button is pushed.

#define GY_CMD_TRIGGER 0x51 // I2C command for a distance reading.
#define GY_CMD_UNLOCK1 0xAA // I2C unlock 1 command for address change.
#define GY_CMD_UNLOCK2 0xA5 // I2C unlock 2 command for address change.

#define GY_POWER_PIN D8    // Power to the GY-US42v2 sensor MUST be controled by this pin.
#define PB_USER1 PC13      // User push button to execute a I2C address change.
#define LED_USER1_GRN PB0  // User LED for activity debugging purposes.
#define LED_USER2_BLU PB7  // N/A
#define LED_USER3_RED PB14 // N/A

// Globals
bool i2cOnline = false;
uint32_t lastActiveMS = 0;
uint32_t lastGYPullMS = 0;

#ifdef MULTIPLE_SENORS

#define SENSOR_OFFLINE 0
#define SENSOR_STATE_PUT 1 // State - Write take distance measurement. After sent must wait 100ms for read per doc.
#define SENSOR_STATE_GET 2 // State - Read distance measurement in cm's after the 100ms wait.

#define SENSOR_OFFLINE_RETRY_MS 5000 // Five second timeout when sensor goes offline to retry communictions.
#define MAX_SENSORS 4                // Define how many sensors are active.
int sensorIndex = 0;

typedef struct
{
    byte address = 0x70;          // Must be a 7bit i2c address because wire.begin shifts into 8bit form. (e.x. 0xE0 = 0x70 << 1)
    int state = SENSOR_STATE_PUT; // State machine branches
    bool onLine = false;          // Used to mark sensor as offline. If sensor does not respond to I2C comunication.
    int distanceCM = 0;           // Sensors measurement in cm from sensor.
    uint32_t requestStartMS = 0;  // Milli seconds snapshot value stored when 0x51 is sent to sensor. Monitored till 100ms required delay is finished.
    uint32_t offLineMS = 0;       // Milli seconds value stored to timeout unitl SENSOR_OFFLINE_RETRY_MS has expired to try another read request.

} GY_Sensor;

GY_Sensor sensors[MAX_SENSORS] =
    {
        {.address = 0x70,
         .state = SENSOR_STATE_PUT,
         .onLine = true,
         .distanceCM = 0,
         .requestStartMS = 0,
         .offLineMS = 0},
        {.address = 0x72, .state = SENSOR_STATE_PUT, .onLine = true, .distanceCM = 0, .requestStartMS = 0, .offLineMS = 0},
        {.address = 0x74, .state = SENSOR_STATE_PUT, .onLine = true, .distanceCM = 0, .requestStartMS = 0, .offLineMS = 0},
        {.address = 0x76, .state = SENSOR_STATE_PUT, .onLine = true, .distanceCM = 0, .requestStartMS = 0, .offLineMS = 0}};

GY_Sensor *sensor;   // Pointer to select sensor. 
#endif
// Function prototypes
int getDistanceMeasurement(byte);
bool change_address(byte, byte);
bool printDistance(byte);
bool reqDistanceMeasurement(byte);
void printSensorsMeasurements(void);
int processSensors(int);

void setup()
{
    Serial.begin(115200);
    while (!Serial){};

    // STM32 NEUCLEO-F767ZI will not print to Terminal from the void setup function!

    Wire.begin();
    Wire.setClock(GY_I2C_CLK_FREQUNCE);

    pinMode(GY_POWER_PIN, OUTPUT);
    pinMode(LED_USER1_GRN, OUTPUT);
    pinMode(PB_USER1, INPUT);

    digitalWrite(GY_POWER_PIN, HIGH);
    delay(1000); // GY-US42v2 sensor needs time to power up.

#ifdef MULTIPLE_SENORS
    // Parse all sensors for online status
    sensor = &sensors[sensorIndex];

    // if (reqDistanceMeasurement(sensor->address))
    // {
    //     sensor->onLine = true;
    //     sensor->requestStartMS = millis();
    //     Serial.println("Request sent.");
    // }
    // else
    // {
    //     Serial.print("Sensor: ");
    //     Serial.print(sensor->address, HEX);
    //     Serial.printf(" is offline!");
    // }
#else
    // Request distance measurement data to check devices online status.
    if (reqDistanceMeasurement(GY_US42_ADDR))
    {
        Serial.println("Could not find sensor! Check cables and address.");
        i2cOnline = true;
    }
#endif
    delay(32);
}

void loop()
{
    // Read Push Button for addres change.
    if (digitalRead(PB_USER1) == 1)
    {
        Serial.println("Change Address!");
        change_address(GY_US42_ADDR, NEW_GY_US42_ADDR);
        delay(100); // debounce the switch.
    }

    // Toggle activity LED every 500ms for a 1 second LED flash.
    if (millis() - lastActiveMS >= 500)
    {
        digitalWrite(LED_USER1_GRN, !digitalRead(LED_USER1_GRN));
        lastActiveMS = millis();

        // Print measurement every second
        if (digitalRead(LED_USER1_GRN))
        {
            printSensorsMeasurements();
        }
    }

#ifdef MULTIPLE_SENORS
    // Process sensors every loop for the highest frequency of polling for the sensors.
    // This can be slowed down but it cannot increase.
    processSensors(0);
#else
    if (millis() - lastGYPullMS > 120)
    {
        // Pull sensor at maxiumum rate. Little under 10Hz.
        printDistance(GY_US42_ADDR);
        lastGYPullMS = millis();
    }
#endif

}

void serialPrint(const char *format, ...)
{
    char buffer[256]; // Adjust buffer size as needed for your longest messages
    va_list args;

    va_start(args, format);                          // Initialize the argument list
    vsnprintf(buffer, sizeof(buffer), format, args); // Format the string into the buffer
    va_end(args);                                    // Clean up the argument list
    Serial.print(millis());
    Serial.print(" :>>");
    Serial.print(buffer); // Print the formatted string to the Serial monitor
}

void printSensorsMeasurements(void)
{
    GY_Sensor *pSensor;
    for (int i = 0; i < MAX_SENSORS; i++)
    {
        pSensor = &sensors[i];
//        Serial.print("Measured: ");
//        Serial.print(pSensor->distanceCM);
//        Serial.print(" cm   I2C Addr :");
//        Serial.printf("I2C 0x%X %d dec Measured: %d\r\n", pSensor->address, pSensor->address << 1, pSensor->distanceCM);
        serialPrint("I2C 0x%X %d dec Measured: %d\r\n", pSensor->address, pSensor->address << 1, pSensor->distanceCM);
    }
}

int processSensors(int x)
{
    switch (sensor->state) 
    {
    case SENSOR_OFFLINE:
        if (!sensor->onLine && (millis() - sensor->offLineMS >= SENSOR_OFFLINE_RETRY_MS))
        {
            sensor->onLine = true;
            sensor->offLineMS = 0;
            sensor->state = SENSOR_STATE_PUT;
        }
        break;
    case SENSOR_STATE_PUT:
        // Send distance read command. Trigger sending echo pulses (0x51 i.e. GY_CMD_TRIGGER) command.
        if (sensor->onLine)
        {
            if (reqDistanceMeasurement(sensor->address))
            {
                sensor->onLine = true;
                sensor->requestStartMS = millis();
                sensor->state = SENSOR_STATE_GET;
            }
            else
            {
                Serial.printf("Bad sensor distant measurement read with sensor 0x%X. Sensor taken offline.\r\n", sensor->address);
                sensor->onLine = false;
                sensor->offLineMS = millis();
                sensor->state = SENSOR_OFFLINE;
            }
        }
        break;
    case SENSOR_STATE_GET:
        // When 100ms goes by read the measured distance in cm from sensor.
        if (sensor->onLine && (millis() - sensor->requestStartMS >= 100))
        {
            if ((sensor->distanceCM = getDistanceMeasurement(sensor->address)) != -1)
            {
                sensor->onLine = true;
                sensor->state = SENSOR_STATE_PUT;
            }
            else
            {
                sensor->onLine = false;
                sensor->offLineMS = millis();
                sensor->state = SENSOR_OFFLINE;
            }
        }
        break;
    default:
        break;
    }

    if (++sensorIndex >= MAX_SENSORS)
    {
        sensorIndex = 0;
    }

    sensor = &sensors[sensorIndex];
    return 1;
}
bool reqDistanceMeasurement(byte address)
{
    // Request distance measurement data
    Wire.beginTransmission(address);
    Wire.write(GY_CMD_TRIGGER); // Request distance read
    uint8_t result = Wire.endTransmission();
    if (result == I2C_OK)
    {
        return true;
    }

    return false;
}

int getDistanceMeasurement(byte address)
{
    
    // Read distance measurement data (2 bytes)
    Wire.requestFrom(address, (uint8_t)2);
    if (Wire.available() == 2)
    {
        byte highByte = Wire.read();
        byte lowByte = Wire.read();
        int distance = (highByte << 8) | lowByte;
        return distance;
    }
    else
    {
        return -1; // Failed to read data
    }
}

bool printDistance(byte address)
{
    if (!i2cOnline)
    {
        Serial.print("Sensor is not responding to I2C command. Check cables and I2C address sentings. ");
        return false;
    }

    if (reqDistanceMeasurement(address))
    {
        delay(100); // Maximum read distance delay. DO NOT go shorter.
        Serial.print("Measured: ");
        Serial.print(getDistanceMeasurement(address));
        Serial.print(" cm\t I2C Addr :");
        Serial.printf("0x%X %d dec \r\n", address, address << 1);
        return true;
    }

    Serial.print("Sensor did not responding to 0x51 I2C command. Check cables and I2C address sentings. ");
    return false;
}

/************************************************************************
 * IMPORTANT:
 * For the GY-us42v2 after the change address the GY-US42 most be powered
 * down to accept the address. The device nodoubt write the new addres to
 * rom but does not except the new address until a power cycle.
 ************************************************************************/
bool change_address(byte oldaddress, byte newaddress)
{
    if (!i2cOnline)
        return false;
    Wire.beginTransmission(oldaddress);
    Wire.write(GY_CMD_UNLOCK1);  // Unlock 1 command
    Wire.write(GY_CMD_UNLOCK2);  // Unlock 2 command
    Wire.write(newaddress << 1); // Important write new address in 8 bit form. (0x70 << 1 = 0xE0)
    uint8_t result = Wire.endTransmission();
    if (result == I2C_OK)
    {
        delay(2); // TODO: No I2C for 2ms per spec.
        Serial.println("changed_address succeeded.");
        Serial.print("OLD ADDR: ");
        Serial.println(oldaddress << 1);
        Serial.print("NEW ADDR: ");
        Serial.println(newaddress << 1);
        GY_US42_ADDR = NEW_GY_US42_ADDR;
        // The sensors power must be cycled for the address to take effect.
        digitalWrite(GY_POWER_PIN, LOW);
        delay(1000);
        digitalWrite(GY_POWER_PIN, HIGH);
        return true;
    }

    Serial.printf("change_address FAILED with 0x%X", result);
    return false;
}
