/*
By Ivan RIO | https://youtube.com/@rio_diy

Based on:
https://github.com/Elecrow-RD/CrowPanel-ESP32-5.79-E-paper-HMI-Display-with-272-792/tree/master/example/arduino/Demos/5.79_wifi_http_openweather
and
https://github.com/kotamorishi/weather-crow5.7
*/

#include <WiFi.h>
#include <HTTPClient.h>
#include <Arduino_JSON.h>
#include "EPD.h"
#include "pic.h"
#include <PubSubClient.h>
#include <NTPClient.h> 
#include <TimeLib.h>
#include <WiFiUdp.h>

// Define the black and white image array as the buffer for the e-paper display
uint8_t ImageBW[30800];  // Define the buffer size according to the resolution of the e-paper display 27200

const char* ssid = "network-name";       // WiFi network name
const char* password = "network-pass";     // WiFi password

// OpenWeatherMap API key
String openWeatherMapApiKey = "your-api-key-here";
// Example API key: String openWeatherMapApiKey = "bd939aa3d23ff33d3c8f5dd1dd435";

// Replace with the actual city and country code
String city = "Kyiv";                    // City name
String countryCode = "703448";            // Country code of the city

WiFiUDP ntpUDP; // Define NTP Client to get time
NTPClient timeClient(ntpUDP, "pool.ntp.org");
int currentHour = 0;
int currentMinute = 0;

uint32_t currentTime = 0;
uint32_t delayTime = 1000 * 60;
uint32_t lastTime = 0;

// Define variables related to JSON data
String jsonBuffer;
int httpResponseCode;
JSONVar myObject;

// Define variables related to weather information
String weather;
String temperature;
String humidity;
String city_js;
int weather_flag = 0;                     // Weather icon flag

// MQTT Settings
const char* mqtt_server = "mqtt-ip-address";
const char *mqtt_username = "mqtt-user";
const char *mqtt_password = "mqtt-pass";
const char* mqtt_voltage_topic = "Easun/LiveData/Battery_Voltage";
const char* mqtt_current_topic = "Easun/LiveData/Battery_Load";
const char* mqtt_watt_topic = "Easun/LiveData/AC_out_Watt";
uint8_t mqttAttempt = 1;
uint8_t mqttMaxAttempt = 3;
String battery_voltage = "0";
String battery_current = "0";
String home_wattage = "0";
WiFiClient espclient;
PubSubClient mqttClient(espclient);

// Function to display weather forecast
void UI_weather_forecast()
{
  char buffer[40];  // Create a character array to store information

  // Clear the image and initialize the e-ink screen
  Paint_NewImage(ImageBW, EPD_W, EPD_H, Rotation, WHITE); // Create a new image
  Paint_Clear(WHITE); // Clear the image content
  EPD_FastMode1Init(); // Initialize the e-ink screen
  EPD_Display_Clear(); // Clear the screen display
  EPD_Update(); // Update the screen
  EPD_Clear_R26A6H(); // Clear the e-ink screen cache

  // Display the image
  EPD_ShowPicture(0, 0, 792, 272, pic, BLACK); // Display the background image

  int weather_x = 30;
  int weather_y = 85;

  // Display the corresponding weather icon based on the weather icon flag
  EPD_ShowPicture(weather_x + 15, weather_y + 0, 200, 200, Weather_Num[weather_flag], BLACK);

  EPD_ShowPicture(weather_x + 173, weather_y + 62, 208, 62, temp_icon, BLACK); // Display the temp icon
  

  // Display the temperature
  memset(buffer, 0, sizeof(buffer));
  snprintf(buffer, sizeof(buffer), "%s C", temperature); // Format as a string
  EPD_ShowString(weather_x + 211, weather_y + 83, buffer, FONT_SIZE_36, BLACK); // Display the string

    // Display the humidity
  memset(buffer, 0, sizeof(buffer));
  snprintf(buffer, sizeof(buffer), "%s%%", humidity); // Format as a string
  EPD_ShowString(weather_x + 211, weather_y + 107, buffer, FONT_SIZE_16, BLACK); // Display the string

  
  // Display the Time
  memset(buffer, 0, sizeof(buffer));
  if (currentMinute < 10) { //Adds a leading 0 before a single digit minute
    snprintf(buffer, sizeof(buffer), "%d:0%i", currentHour, currentMinute);
  }
  else {
    snprintf(buffer, sizeof(buffer), "%d:%i", currentHour, currentMinute); 
  }
  EPD_ShowString(weather_x + 170, weather_y, buffer, FONT_SIZE_92, BLACK); // Display the string


  // Display the power consumption
  memset(buffer, 0, sizeof(buffer));
  snprintf(buffer, sizeof(buffer), "%sW", home_wattage); // Format as a string
  EPD_ShowString(620, 77, buffer, FONT_SIZE_36, BLACK); // Display the string

  // Display the battery voltage
  memset(buffer, 0, sizeof(buffer));
  snprintf(buffer, sizeof(buffer), "%sV", battery_voltage); // Format as a string
  EPD_ShowString(530, 202, buffer, FONT_SIZE_36, BLACK); // Display the string
  
  // Display the battery current
  memset(buffer, 0, sizeof(buffer));
  snprintf(buffer, sizeof(buffer), "%sA", battery_current); // Format as a string
  EPD_ShowString(660, 202, buffer, FONT_SIZE_36, BLACK); // Display the string


  // Update the e-ink screen display content
  EPD_Display(ImageBW); // Display the image
  EPD_PartUpdate(); // Partially update the screen
  EPD_DeepSleep(); // Enter deep sleep mode
}

void setup() {
  Serial.begin(115200); // Initialize the serial port

  // Connect to the WiFi network
  WiFi.begin(ssid, password);
  Serial.println("Connecting");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.print("Connected to WiFi network with IP Address: ");
  Serial.println(WiFi.localIP()); // Print the IP address after successful connection

  mqttClient.setServer(mqtt_server, 1883); // MQTT Stuff
  mqttClient.setCallback(callback); // MQTT Stuff
  Serial.println("Starting MQTT");

  timeClient.begin(); // Initialize NTPClient --> get time
  timeClient.setTimeOffset(60*60*2); 

  // Set the screen power pin to output mode and set it to high level to turn on the power
  pinMode(7, OUTPUT);  // Set GPIO 7 to output mode
  digitalWrite(7, HIGH);  // Set GPIO 7 to high level to turn on the power

  // Initialize the e-paper display
  EPD_GPIOInit();  // Initialize the GPIO pins of the e-paper
}

void loop() {
  currentTime = millis();

  if (!mqttClient.connected() && mqttAttempt <= mqttMaxAttempt) {
    Serial.print("MQTT Attempt #"); Serial.println(mqttAttempt);
    mqttReconnect();
  }
  else {
    mqttClient.loop();
  }

  if(currentTime - lastTime > delayTime)
  {
    js_analysis();   // Parse weather data
    UI_weather_forecast(); // Update weather display
    updateTime();
    lastTime = currentTime;
  }


  delay(2000);
}

void updateTime() {
    Serial.println("Fetching Time");
    timeClient.update();
    currentHour = timeClient.getHours();
    currentMinute = timeClient.getMinutes();
}



void callback(char* topic, byte* payload, unsigned int length) {
  char message[length + 1];

  Serial.print("Message arrived [");
  Serial.print(topic);
  Serial.println("]");

  for (unsigned int i = 0; i < length; i++) {
    message[i] = (char)payload[i];
  }
  message[length] = '\0';

  if (strcmp(topic, mqtt_voltage_topic) == 0) {
    Serial.print("Voltage: ");
    Serial.println(message);
    battery_voltage = String(message);
  } else if (strcmp(topic, mqtt_current_topic) == 0) {
    Serial.print("Current: ");
    Serial.println(message);
    battery_current = String (message);
  } else if (strcmp(topic, mqtt_watt_topic) == 0) {
    Serial.print("Watt: ");
    Serial.println(message);
    home_wattage = String (message);
  }

}

void mqttReconnect() {
  Serial.print("Connecting to MQTT broker... ");
  if (mqttClient.connect("esp-client", mqtt_username, mqtt_password)) {
    Serial.println("connected");
    mqttClient.subscribe(mqtt_voltage_topic);
    mqttClient.subscribe(mqtt_current_topic);
    mqttClient.subscribe(mqtt_watt_topic);
    mqttAttempt=0;
  } else {
    Serial.print("failed, rc=");
    Serial.println(mqttClient.state());
    mqttAttempt++;
    if(mqttAttempt <= mqttMaxAttempt) {
      Serial.println("retrying in 2 seconds");
      delay(2000);  
    }
  }
}

void js_analysis()
{
  // Check if successfully connected to the WiFi network
  if (WiFi.status() == WL_CONNECTED) {
    // Build the OpenWeatherMap API request URL
    String serverPath = "http://api.openweathermap.org/data/2.5/weather?q=" + city + "," + countryCode + "&APPID=" + openWeatherMapApiKey + "&units=metric";

    // Loop until a valid HTTP response code of 200 is obtained
    while (httpResponseCode != 200) {
      // Send an HTTP GET request and get the response content
      jsonBuffer = httpGETRequest(serverPath.c_str());
      Serial.println(jsonBuffer); // Print the obtained JSON data
      myObject = JSON.parse(jsonBuffer); // Parse the JSON data

      // Check if JSON parsing was successful
      if (JSON.typeof(myObject) == "undefined") {
        Serial.println("Parsing input failed!"); // Error message when parsing fails
        return; // Exit the function if parsing fails
      }
      delay(2000); // Wait for 2 seconds before retrying
    }

    // Extract weather information from the parsed JSON data
    weather = JSON.stringify(myObject["weather"][0]["main"]); // Weather main information
    temperature = JSON.stringify(myObject["main"]["temp"]); // Temperature
    humidity = JSON.stringify(myObject["main"]["humidity"]); // Humidity
    city_js = JSON.stringify(myObject["name"]); // City name

    // Print the extracted weather information
    Serial.print("String weather: ");
    Serial.println(weather);
    Serial.print("String Temperature: ");
    Serial.println(temperature);
    Serial.print("String humidity: ");
    Serial.println(humidity);
    Serial.print("String city_js: ");
    Serial.println(city_js);

    // Set the weather icon flag based on the weather description
    if (weather.indexOf("clouds") != -1 || weather.indexOf("Clouds") != -1) {
      weather_flag = 1; // Cloudy
    } else if (weather.indexOf("clear sky") != -1 || weather.indexOf("Clear sky") != -1) {
      weather_flag = 3; // Clear sky
    } else if (weather.indexOf("rain") != -1 || weather.indexOf("Rain") != -1) {
      weather_flag = 5; // Rainy
    } else if (weather.indexOf("thunderstorm") != -1 || weather.indexOf("Thunderstorm") != -1) {
      weather_flag = 2; // Thunderstorm
    } else if (weather.indexOf("snow") != -1 || weather.indexOf("Snow") != -1) {
      weather_flag = 4; // Snowy
    } else if (weather.indexOf("mist") != -1 || weather.indexOf("Mist") != -1) {
      weather_flag = 0; // Foggy
    }
  }
  else {
    // Print a message if the WiFi connection is lost
    Serial.println("WiFi Disconnected");
  }
}

// Define the HTTP GET request function
String httpGETRequest(const char* serverName) {
  WiFiClient client;
  HTTPClient http;

  // Initialize the HTTP client and specify the requested server URL
  http.begin(client, serverName);

  // Send an HTTP GET request
  httpResponseCode = http.GET();

  // Initialize the returned response content
  String payload = "{}";

  // Check the response code and process the response content
  if (httpResponseCode > 0) {
    Serial.print("HTTP Response code: ");
    Serial.println(httpResponseCode); // Print the response code
    payload = http.getString(); // Get the response content
  }
  else {
    Serial.print("Error code: ");
    Serial.println(httpResponseCode); // Print the error code
  }
  // Release the HTTP client resources
  http.end();

  return payload; // Return the response content
}