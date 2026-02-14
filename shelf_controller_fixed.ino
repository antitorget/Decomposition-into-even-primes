#include <Arduino.h>
#include <HX711.h>

#define FASTLED_ALLOW_INTERRUPTS 0
#include <FastLED.h>

// --- LED strip settings ---
#define NUM_LEDS 60
#define DATA_PIN 2
CRGB leds[NUM_LEDS];

// --- HX711 pins ---
#define DOUT_1 5
#define CLK_1 4
#define DOUT_2 32
#define CLK_2 33

HX711 scale1;
HX711 scale2;

// --- Shelf model ---
const int N_MAX = 6;
const int LEDS_PER_CELL = 8;
const int CELL_STEP = 10;
const int BUFFER_SIZE = 5;

struct StoreItem {
  int numberPlace;
  int weight;
};

StoreItem store_1[N_MAX];

int meas_Wt1[BUFFER_SIZE] = {0};
int meas_Wt2[BUFFER_SIZE] = {0};

enum EventType {
  EVENT_NONE = 0,
  EVENT_ITEM_ADDED = 1,
  EVENT_ITEM_REMOVED = 2,
};

EventType pendingEvent = EVENT_NONE;
int pendingCell = -1;

void shiftArray(int arr[], int newValue) {
  for (int i = 0; i < BUFFER_SIZE - 1; ++i) {
    arr[i] = arr[i + 1];
  }
  arr[BUFFER_SIZE - 1] = newValue;
}

int clampInt(int value, int low, int high) {
  if (value < low) return low;
  if (value > high) return high;
  return value;
}

void lightCell(int cellIndex, const CRGB &color) {
  // cellIndex is 0..N_MAX-1
  int start = cellIndex * CELL_STEP + 1;
  int endExclusive = start + LEDS_PER_CELL;

  start = clampInt(start, 0, NUM_LEDS);
  endExclusive = clampInt(endExclusive, 0, NUM_LEDS);

  FastLED.clear();
  for (int i = start; i < endExclusive; ++i) {
    leds[i] = color;
  }
  FastLED.show();
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  FastLED.addLeds<WS2812B, DATA_PIN, GRB>(leds, NUM_LEDS);
  FastLED.setBrightness(128);
  FastLED.clear();
  FastLED.show();

  scale1.begin(DOUT_1, CLK_1);
  scale2.begin(DOUT_2, CLK_2);

  scale1.set_scale(-15.66f);
  scale2.set_scale(-15.98f);

  delay(300);
  scale1.tare();
  scale2.tare();

  for (int i = 0; i < N_MAX; ++i) {
    store_1[i].numberPlace = i + 1;
    store_1[i].weight = 0;
  }

  Serial.println("К работе готов!!!");
}

void loop() {
  delay(50);

  float weight1 = scale1.get_units();
  float weight2 = scale2.get_units();

  int wt1 = round(weight1 * 0.035274f);
  int wt2 = round(weight2 * 0.035274f);

  shiftArray(meas_Wt1, wt1);
  shiftArray(meas_Wt2, wt2);

  int delta_wt1 = 0;
  int delta_wt2 = 0;
  for (int i = 0; i < BUFFER_SIZE - 1; ++i) {
    delta_wt1 += abs(meas_Wt1[i + 1] - meas_Wt1[i]);
    delta_wt2 += abs(meas_Wt2[i + 1] - meas_Wt2[i]);
  }

  int sum = wt1 + wt2;
  int delta = delta_wt1 + delta_wt2;

  if ((sum > 20 || sum < -20) && delta > 5) {
    Serial.println("Oper mode: измерение веса");
  } else if (sum > 20 && delta <= 5) {
    int L_left = (sum != 0) ? (100 * wt2 / sum) : 0;
    int segment = floor(6 * L_left / 100.0f);
    segment = clampInt(segment, 0, N_MAX - 1);

    int roundedWeight = round(sum / 10.0f) * 10;
    store_1[segment].numberPlace = segment + 1;
    store_1[segment].weight = roundedWeight;

    char msg[120];
    snprintf(msg, sizeof(msg), "Oper mode: товар принят его вес равен %d г в ячейку N%d", roundedWeight, segment + 1);
    Serial.println(msg);

    pendingEvent = EVENT_ITEM_ADDED;
    pendingCell = segment;

    scale1.tare();
    scale2.tare();
  } else if (sum < -20 && delta <= 5) {
    int L_left = (sum != 0) ? (100 * wt2 / sum) : 0;
    int segment = floor(6 * L_left / 100.0f);
    segment = clampInt(segment, 0, N_MAX - 1);

    int roundedWeight = round(sum / 10.0f) * 10;
    store_1[segment].numberPlace = segment + 1;
    store_1[segment].weight = 0;

    char msg[120];
    snprintf(msg, sizeof(msg), "Oper mode: товар изъят его вес равен %d г из ячейки N%d", roundedWeight, segment + 1);
    Serial.println(msg);

    pendingEvent = EVENT_ITEM_REMOVED;
    pendingCell = segment;

    scale1.tare();
    scale2.tare();
  }

  if (pendingEvent != EVENT_NONE && pendingCell >= 0) {
    if (pendingEvent == EVENT_ITEM_ADDED) {
      lightCell(pendingCell, CRGB::Green);
    } else if (pendingEvent == EVENT_ITEM_REMOVED) {
      lightCell(pendingCell, CRGB::Red);
    }

    // Important: reset event flags so indexes do not grow forever.
    pendingEvent = EVENT_NONE;
    pendingCell = -1;
  }
}
