#include <ADC.h>
#include <ADC_util.h>

#define OUTPUT_PIN 2
#define ADC0_PIN A1
#define ADC1_PIN A8

ADC *adc = new ADC();

ADC::Sync_result result;

float L = 100e-6;
float C = 40e-6;
float VT = 40;
float VS = 5;

float ET = 0.5*C*VT*VT;

float Rload = 4e3;

#ifdef SIM
#define VCOUNT 65536

double V, IL, dt, t0;

bool dt_calc = true;

volatile size_t idx = 0;
EXTMEM bool charging_arr[VCOUNT];
EXTMEM float Varr[VCOUNT];
EXTMEM float ILarr[VCOUNT];
#ifdef DEBUG
EXTMEM float EIarr[VCOUNT];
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
const float Vscale = 15;
const float Iscale = 1; // TODO
#endif

float I0 = (VT/Rload) * VT/VS;
float Imin = 0;

float kd = 1, kp = 0.5, ki = 0.005, EI = 0;
// max percentage overshoot from integral term
float overshoot = 0.01;
float EImin = -2*ET*overshoot/ki;
float EImax = -EImin;
const float ILmin = 1e-3;
const float ILmax = 1;

bool charging = false;

void adc_isr() {
  while (!adc->adc1->isComplete());
  result = adc->readSynchronizedContinuous();

  // digitalWriteFast(LED_BUILTIN, !digitalReadFast(LED_BUILTIN));

#ifdef SIM
  if (dt_calc) {
    double t1 = 1e-6 * dmicros();
    if (dt > 0) {
      dt = 0.75 * dt + 0.25 * (t1 - t0);
    }
    else if (t0 > 0) {
      dt = t1 - t0;
    }
    t0 = t1;
  }
  else {
    // TODO simulate dual rail behavior
    double V1 = charging ? 0 : Vanode();
    double Iload = V / Rload;
    double Iout = charging ? -Iload : IL - Iload;

    V += Iout * dt / C;
    IL += (VS - V1) * dt / L;
    IL = max(0, IL);

    charging_arr[idx] = charging;
    Varr[idx] = V;
    ILarr[idx] = IL;
#ifdef DEBUG
    EIarr[idx] = EI;
#endif
    if (++idx >= VCOUNT) {
      adc->adc0->disableInterrupts();
    }
  }
#else
  float V  = Vscale * result.result_adc0 * 3.3 / adc->adc0->getMaxValue();
  float IL = Iscale * result.result_adc1 * 3.3 / adc->adc1->getMaxValue();
#endif

  // TODO don't ignore errors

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
}

void setup() {
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(OUTPUT_PIN, OUTPUT);
  pinMode(A10, INPUT_DISABLE);
  pinMode(A11, INPUT_DISABLE);
  pinMode(A12, INPUT_DISABLE);
  pinMode(A13, INPUT_DISABLE);

  digitalWriteFast(OUTPUT_PIN, HIGH);

  Serial.begin(9600);

  adc->adc0->setAveraging(1);
  adc->adc0->setResolution(12);
  adc->adc0->setConversionSpeed(ADC_CONVERSION_SPEED::HIGH_SPEED);
  adc->adc0->setSamplingSpeed(ADC_SAMPLING_SPEED::HIGH_SPEED);

  adc->adc1->setAveraging(1);
  adc->adc1->setResolution(12);
  adc->adc1->setConversionSpeed(ADC_CONVERSION_SPEED::HIGH_SPEED);
  adc->adc1->setSamplingSpeed(ADC_SAMPLING_SPEED::HIGH_SPEED);

  adc->startSynchronizedContinuous(ADC0_PIN, ADC1_PIN);

  delay(100);
}

void init() {
  idx = 0;
  V = IL = 0;
  ET = 0.5*C*VT*VT;
  // TODO adjust I0 dynamically based on load current
  I0 = (VT/Rload) * VT/VS;

  EI = 0;
  EImin = -2*ET*overshoot/ki;
  EImax = -EImin; 

  adc->adc0->enableInterrupts(adc_isr);
  delay(10);
  dt_calc = false;
}

int main() {
  setup();
#ifdef SIM
restart:
  init();
  while (idx < VCOUNT);
  while (true) {
    for (size_t i = 0; i < VCOUNT; i++) {
      Serial.printf("%d ", charging_arr[i]);
      Serial.printf("%f ", Varr[i]);
      Serial.printf("%f ", ILarr[i]);
#ifdef DEBUG
      Serial.printf("%f ", EIarr[i]);
#endif
    }
    Serial.println();
    if (Serial.available() > 0) {
      char buf[16];
      while (Serial.available() > 0) {
        size_t len = Serial.readBytesUntil('\n', buf, 16);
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
            break;
          case 'c':
            C = fval;
            break;
          case 't':
            VT = fval;
            break;
          case 's':
            VS = fval;
            break;
          case 'r':
            Rload = fval;
            break;
          case 'o':
            overshoot = fval;
            break;
          default:
            break;
          }
        }
      }
      goto restart;
    }
    delay(1000);
  }
#else
  while (true) {
    // TODO
  }
#endif
  return 0;
}
