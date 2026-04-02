#include <ADC.h>
#include <ADC_util.h>

ADC *adc = new ADC();

ADC::Sync_result result;

const float L = 100e-6;
const float C = 40e-6;
const float VT = 40;
const float VS = 5;

const float ET = 0.5*C*VT*VT;

const float Rload = 4e3;
const float Vscale = 15;
const float Iscale = 1; // TODO

// TODO adjust I0 dynamically based on load current
const float I0 = (VT/Rload) * VT/VS;
float dI = I0;

float kd = 1, kp = 0.8, ki = 0.025, EI = 0;
const float EImin = -ET;
const float EImax = ET;

bool charging = false;

void adc_isr() {
  while (!adc->adc1->isComplete());
  result = adc->readSynchronizedContinuous();

  // digitalWriteFast(LED_BUILTIN, !digitalReadFast(LED_BUILTIN));

  float V  = Vscale * result.result_adc0 * 3.3 / adc->adc0->getMaxValue();
  float IL = Iscale * result.result_adc1 * 3.3 / adc->adc1->getMaxValue();

  // TODO don't ignore errors

  if (charging) {
    dI = min(I0, IL-I0);
    float dE = 2*L*I0*dI;
    float EP = ET-0.5*C*V*V;
    EI = max(EImin, min(EImax, EI + EP));

    // Derivative term is based on predicted energy usage during discharging;
    // it is moved to the left side as follows:
    // I0 = Iload*V/VS, Tdischarge = 2*L*dI/V = dE/(I0*V)
    // -> ED = Iload*V*Tdischarge = dE*VS/V
    if ((1-kd*VS/V)*dE >= kp*EP + ki*EI) {
        digitalWriteFast(OUTPUT_PIN, HIGH);
        charging = false;
    }
  }
  else if (IL < max(ILmin, I0 - dI)) {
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

  adc->adc0->enableInterrupts(adc_isr);

  adc->adc1->setAveraging(1);
  adc->adc1->setResolution(12);
  adc->adc1->setConversionSpeed(ADC_CONVERSION_SPEED::HIGH_SPEED);
  adc->adc1->setSamplingSpeed(ADC_SAMPLING_SPEED::HIGH_SPEED);

  adc->startSynchronizedContinuousDifferential(A10, A11, A12, A13);

  delay(100);
}

int main() {
  setup();
  while (true) {
    // TODO
  }
  return 0;
}