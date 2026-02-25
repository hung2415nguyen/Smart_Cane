#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>

// Pin definitions
#define PIN_CAM_FRONT_TRIG   5
#define PIN_CAM_FRONT_ECHO   18
#define PIN_FOOT_TRIG        19
#define PIN_FOOT_ECHO        21
#define PIN_FOOT_BUZZER      22
#define PIN_FOOT_MUTE_BTN    23
#define PIN_FALL_SW420       34
#define PIN_SOS_BUTTON       25
#define PIN_SIM_TX           26
#define PIN_SIM_RX           27
#define PIN_DFPLAYER_TX      14
#define PIN_DFPLAYER_RX      12

// Communication
#define MQTT_BROKER_HOST     "mqtt.example.com"
#define MQTT_BROKER_PORT     1883
#define FASTAPI_GPS_ENDPOINT "http://api.example.com/gps"
#define SOS_PHONE_NUMBER     "+84120000000"

// Sensor behaviour
#define FOOT_ALERT_DISTANCE_CM 50

// Timing constants (ms)
#define LOOP_SLEEP_MS        10

#endif // CONFIG_H
