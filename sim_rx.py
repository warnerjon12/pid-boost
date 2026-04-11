import matplotlib.pyplot as plt
import numpy as np
import serial
import time
import sys
import threading

SERIAL_PORT = '/dev/ttyACM0' 
BAUD_RATE = 115200

def write_input(teensy):
    while True:
        teensy.write((input().strip() + "\n").encode('utf-8'))

def main():
    teensy = None
    writer_thread = None
    try:
        teensy = serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=1.0)
        print(f"Connected to Teensy on {SERIAL_PORT}")
        print("Waiting for data... (Press Ctrl+C to quit)\n")

        teensy.reset_input_buffer()

        writer_thread = threading.Thread(target=write_input, args=(teensy,), daemon=True)
        writer_thread.start()

        debug = len(sys.argv) > 1 and sys.argv[1].lower() == 'debug'
        while True:
            if teensy.in_waiting > 0:
                teensy.readline()
                line_bytes = teensy.readline()

                try:
                    data = list(map(float, line_bytes.decode('utf-8').strip().split()))
                    if debug:
                        charging, V, IL, EI = data[::4], data[1::4], data[2::4], data[3::4]
                    else:
                        charging, V, IL = data[::3], data[1::3], data[2::3]

                    plt.figure()
                    plt.plot(np.array(charging)*max(V))
                    plt.plot(V)

                    plt.figure()
                    plt.plot(np.array(charging)*max(IL))
                    plt.plot(IL)

                    if debug:
                        plt.figure()
                        plt.plot(np.array(charging)*max(EI))
                        plt.plot(EI)

                    plt.show()
                except UnicodeDecodeError:
                    pass
            else:
                # Small sleep to prevent maxing out a CPU core while waiting
                time.sleep(0.01)
    except serial.SerialException as e:
        print(f"\nError opening or reading from serial port: {e}")
    except KeyboardInterrupt:
        # sys.exit(0)
        pass
    finally:
        if teensy is not None:
            teensy.close()
        if writer_thread is not None:
            writer_thread.join()

if __name__ == '__main__':
    main()
