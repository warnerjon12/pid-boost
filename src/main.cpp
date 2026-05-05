#include <ADC.h>
#include <ADC_util.h>

#define OUTPUT_PIN 2
#define ADC0_PIN A1
#define ADC1_PIN A8

ADC *adc = new ADC();

ADC::Sync_result result;

IntervalTimer heartbeat;

// TODO account for actual capacitance based on measurements
// TODO account for changes in L or VS based on measurements
float L = 425e-6, Linv = 1 / L;
float C = 100e-6, Cinv = 1 / C;
float VT = 10;
float VS = 5, VSinv = 1 / VS;

float ET = 0.5*C*VT*VT;

float V, IL;
double t0 = HUGE_VAL;

#ifdef SIM
#define VCOUNT 65536

float Rloadinv = 1 / 4e3;

volatile size_t idx = 0;
EXTMEM bool charging_arr[VCOUNT];
EXTMEM float Varr[VCOUNT];
EXTMEM float ILarr[VCOUNT];
#ifdef DEBUG
EXTMEM float EIarr[VCOUNT];
EXTMEM float I0arr[VCOUNT];

#define TCOUNT 64

double dtarr[TCOUNT], tisr[TCOUNT];
volatile size_t idx1 = 0;
#endif

// PWL Schottky model that avoids heavy math
static inline double Vanode() {
  if (IL <= 0) {
    return VS;
  }

  if (IL < 0.02) {
    return V + IL * 10.0;
  }
  else if (IL < 0.2) {
    return V + 0.189 + (IL * 0.555);
  }
  else {
    return V + 0.264 + (IL * 0.180);
  }
}
#else
const float Vscale = 10;
#endif

float Iload, I0, Imin;
const float kload = 0.2; // TODO tune this value

float kd = 1, kp = 0.5, ki = 0.005, EI = 0;
// max percentage overshoot from integral term
float overshoot = 0.01;
float EImin = -2*ET*overshoot/ki;
float EImax = -EImin;
const float ILmin = 1e-3;
const float ILmax = 1;

bool charging = false;
bool enabled = false;

static inline void disable() {
  adc->adc0->disableInterrupts();
  digitalWriteFast(OUTPUT_PIN, HIGH);
  charging = false;
  enabled = false;
  digitalWriteFast(LED_BUILTIN, LOW);
}

void wakeup() {}

void adc_isr() {
  while (!adc->adc1->isComplete());
  result = adc->readSynchronizedContinuous();

  // digitalWriteFast(LED_BUILTIN, !digitalReadFast(LED_BUILTIN));

  double t1 = 1e-6 * dmicros();
  double dt = t1 - t0;
  t0 = t1;

  if (dt < 0) {
    return;
  }

  float Vlast = V;
  float ILlast = IL;

#ifdef SIM
  // TODO simulate dual rail behavior
  double V1 = charging ? 0 : Vanode();
  double Iload_sim = V * Rloadinv;
  double Iout_sim = charging ? -Iload_sim : IL - Iload_sim;

  V += Iout_sim * dt * Cinv;
#else
  float V  = Vscale * result.result_adc0 * 3.3 / adc->adc0->getMaxValue();
  float V1 = Vscale * result.result_adc1 * 3.3 / adc->adc1->getMaxValue();

  if (charging) {
    V1 = 0;
  }
#endif

  IL += (VS - V1) * dt * Linv;
  IL = max(0, IL);

#ifdef SIM
  charging_arr[idx] = charging;
  Varr[idx] = V;
  ILarr[idx] = IL;
#ifdef DEBUG
  EIarr[idx] = EI;
  I0arr[idx] = I0;
#endif
  if (++idx >= VCOUNT) {
    disable();
  }
#endif

  // TODO don't ignore errors

  // compute I0 based on Iload (exponential moving average)
  if (charging) {
    float Iout = C * (V-Vlast) / (float)dt;
    Iload -= kload * (Iload + Iout);
    I0 = Iload * VT * VSinv;
  }
#ifndef SIM
  else if (V1 < V) {
    IL = 0;
  }
#endif

  float dI = IL-I0;
  float dE = dI < I0 ? 2*L*I0*dI : 0.5*L*IL*IL;
  float EP = ET-0.5*C*V*V;
  EI = max(EImin, min(EImax, EI + EP));

  if (charging) {
    Imin = I0 - dI;

    // Derivative term is based on predicted energy usage during discharging;
    // it is moved to the left side as follows:
    // I0 = Iload*V/VS, Tdischarge = 2*L*dI/V = dE/(I0*V)
    // -> ED = Iload*V*Tdischarge = dE*VS/V
    if (IL > ILmax || (1-kd*VS/V)*dE >= kp*EP + ki*EI) {
        digitalWriteFast(OUTPUT_PIN, HIGH);
        charging = false;
    }
  }
  // The second inequality prevents weird switching when we
  // overshoot the voltage. It roughly compares charging
  // time to the time that the extra stored energy will
  // supply the needed load current.
  else if (IL < max(ILmin, Imin) && 0.5*dE < kp*EP + ki*EI) {
    digitalWriteFast(OUTPUT_PIN, LOW);
    charging = true;
  }

  // digitalWriteFast(LED_BUILTIN, !digitalReadFast(LED_BUILTIN));

#ifdef DEBUG
  tisr[idx1] = 1e-6 * dmicros() - t1;
  dtarr[idx1] = dt;
  idx1 = (idx1 + 1) % TCOUNT;
#endif
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(OUTPUT_PIN, OUTPUT);
  pinMode(ADC0_PIN, INPUT_DISABLE);
  pinMode(ADC1_PIN, INPUT_DISABLE);

  digitalWriteFast(OUTPUT_PIN, HIGH);

  Serial.begin(9600);

  heartbeat.priority(255U);
  heartbeat.begin(wakeup, 1000);

  adc->adc0->setAveraging(1);
  adc->adc0->setResolution(12);
  adc->adc0->setConversionSpeed(ADC_CONVERSION_SPEED::MED_SPEED);
  adc->adc0->setSamplingSpeed(ADC_SAMPLING_SPEED::MED_SPEED);

  adc->adc1->setAveraging(1);
  adc->adc1->setResolution(12);
  adc->adc1->setConversionSpeed(ADC_CONVERSION_SPEED::MED_SPEED);
  adc->adc1->setSamplingSpeed(ADC_SAMPLING_SPEED::MED_SPEED);

  adc->startSynchronizedContinuous(ADC0_PIN, ADC1_PIN);

  delay(100);
}

void init() {
#ifdef SIM
  idx = 0;
  V = IL = 0;
#endif
  ET = 0.5*C*VT*VT;

  EI = 0;
  EImin = -2*ET*overshoot/ki;
  EImax = -EImin;

  enabled = true;
  adc->adc0->enableInterrupts(adc_isr, 64U);
  digitalWriteFast(LED_BUILTIN, HIGH);
#ifdef SIM
  while (idx < VCOUNT);
#endif
}

int main() {
  setup();
restart:
  init();
  while (true) {
#ifdef SIM
#ifdef DEBUG
    for (size_t i = 0; i < TCOUNT; i++) {
      Serial.printf("%f ", 1e6*tisr[i]);
      Serial.printf("%f ", 1e6*dtarr[i]);
    }
    Serial.println();
#endif
    for (size_t i = 0; i < VCOUNT; i++) {
      Serial.printf("%d ", charging_arr[i]);
      Serial.printf("%f ", Varr[i]);
      Serial.printf("%f ", ILarr[i]);
#ifdef DEBUG
      Serial.printf("%f ", EIarr[i]);
      Serial.printf("%f ", I0arr[i]);
#endif
    }
    Serial.println();
    delay(10);
#endif
    if (Serial.available() > 0) {
      bool reenable = enabled;
      disable();
      char buf[64];
      while (Serial.available() > 0) {
        size_t len = Serial.readBytesUntil('\n', buf, 16);
        buf[len] = '\0';
        if (len > 1) {
          float fval = strtof(&buf[1], nullptr);
          switch (buf[0])
          {
          case 'p':
            kp = fval;
            break;
          case 'i':
            ki = fval;
            break;
          case 'd':
            kd = fval;
            break;
          case 'l':
            L = fval;
            Linv = 1 / fval;
            break;
          case 'c':
            C = fval;
            Cinv = 1 / fval;
            break;
          case 't':
            VT = fval;
            break;
          case 's':
            VS = fval;
            VSinv = 1 / fval;
            break;
#ifdef SIM
          case 'r':
            Rloadinv = 1 / fval;
            break;
#endif
          case 'o':
            overshoot = fval;
            break;
          default:
            break;
          }
        }
        else if (buf[0] == 'd') {
          reenable = false;
        }
        else if (buf[0] == 'e') {
          reenable = true;
        }
      }
      if (reenable) {
        goto restart;
      }
    }
    // save some power with WFI; wakeup will wake us up periodically
    if (!enabled) {
      asm volatile("wfi");
    }
  }
  return 0;
}
