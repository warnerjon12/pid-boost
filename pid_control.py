import serial

SERIAL_PORT = '/dev/ttyACM0' 
BAUD_RATE = 115200

def main():
    teensy = None
    try:
        teensy = serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=1.0)
        print(f"Connected to Teensy on {SERIAL_PORT}")
        print("Waiting for data... (Press Ctrl+C to quit)\n")

        teensy.reset_input_buffer()

        while True:
            teensy.write((input().strip() + "\n").encode('utf-8'))
    except serial.SerialException as e:
        print(f"\nError opening or reading from serial port: {e}")
    except KeyboardInterrupt:
        # sys.exit(0)
        pass
    finally:
        if teensy is not None:
            teensy.close()

if __name__ == '__main__':
    main()
