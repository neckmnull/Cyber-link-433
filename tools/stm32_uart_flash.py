"""Flash an STM32F1 through its ROM bootloader (ST AN3155) over a serial port.

On the radio board USART1 is wired to the ESP32-C6, which must run tools/esp_uart_bridge, so the
port is the ESP32's USB console. BOOT0 must be at 3.3 V only while the board powers up; the
bootloader then keeps running until the next reset.

  stm32_uart_flash.py COM14                             identify, back up the flash if readable
  stm32_uart_flash.py COM14 --write fw.bin              back up if readable, erase, write, verify, run
  stm32_uart_flash.py COM14 --write fw.bin --unprotect  lift read protection first (erases everything)
"""
import argparse
import sys
import time

import serial

ACK, NACK = 0x79, 0x1F
FLASH_BASE = 0x08000000
FLASH_BYTES = 64 * 1024
CHIP_ID = 0x410  # STM32F103 with 64-128 KB
FLASH_SIZE_REGISTER = 0x1FFFF7E0


def checksum(data):
    value = 0
    for byte in data:
        value ^= byte
    return value


assert checksum(b"\x08\x00\x00\x00") == 0x08 and checksum(bytes([0x0F, 0xF0])) == 0xFF


class Bootloader:
    def __init__(self, port):
        self.port = port

    def ack(self, what, timeout=1.0):
        self.port.timeout = timeout
        reply = self.port.read(1)
        if reply != bytes([ACK]):
            raise RuntimeError(f"{what}: expected ACK, got {reply.hex() or 'nothing'}")

    def command(self, code, timeout=1.0):
        self.port.write(bytes([code, code ^ 0xFF]))
        self.ack(f"command 0x{code:02x}", timeout)

    def address(self, address):
        data = address.to_bytes(4, "big")
        self.port.write(data + bytes([checksum(data)]))
        self.ack(f"address 0x{address:08x}")

    def sync(self):
        for _ in range(5):
            self.port.reset_input_buffer()
            self.port.write(b"\x7f")
            self.port.timeout = 0.5
            if self.port.read(1) in (bytes([ACK]), bytes([NACK])):  # NACK: already synchronised
                return
            time.sleep(0.2)
        raise RuntimeError("no answer from the STM32 bootloader: was BOOT0 at 3.3 V at power-up?")

    def info(self):
        self.command(0x00)
        data = self.port.read(self.port.read(1)[0] + 1)
        self.ack("get")
        self.command(0x02)
        chip = int.from_bytes(self.port.read(self.port.read(1)[0] + 1), "big")
        self.ack("get id")
        return data[0], set(data[1:]), chip

    def read(self, address, length):
        self.command(0x11)  # NACK here means read protection is on
        self.address(address)
        self.port.write(bytes([length - 1, (length - 1) ^ 0xFF]))
        self.ack("read length")
        self.port.timeout = 2
        data = self.port.read(length)
        if len(data) != length:
            raise RuntimeError(f"short read at 0x{address:08x}")
        return data

    def write(self, address, data):
        data += b"\xff" * (-len(data) % 4)
        self.command(0x31)
        self.address(address)
        block = bytes([len(data) - 1]) + data
        self.port.write(block + bytes([checksum(block)]))
        self.ack(f"write 0x{address:08x}", timeout=2)

    def mass_erase(self, supported):
        if 0x44 in supported:  # extended erase
            self.command(0x44)
            self.port.write(b"\xff\xff\x00")
        else:
            self.command(0x43)
            self.port.write(b"\xff\x00")
        self.ack("mass erase", timeout=30)

    def unprotect(self):
        self.command(0x92, timeout=30)
        self.ack("readout unprotect", timeout=30)

    def go(self, address):
        self.command(0x21)
        self.address(address)


def write_problem(chip, firmware):
    """Why this image must not be written to this chip; None if it may. Called before erasing."""
    if chip != CHIP_ID:
        return f"chip id 0x{chip:03x} is not the STM32F103C8 of the radio board (0x{CHIP_ID:03x})"
    if not 0 < len(firmware) <= FLASH_BYTES:
        return f"image of {len(firmware)} bytes does not fit into {FLASH_BYTES} bytes of flash"
    stack, entry = (int.from_bytes(firmware[i:i + 4], "little") for i in (0, 4))
    if not (0x20000000 < stack <= 0x20005000 and FLASH_BASE < entry < FLASH_BASE + FLASH_BYTES):
        return "this file is not a firmware image for address 0x08000000"
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("port")
    parser.add_argument("--write", metavar="BIN", help="firmware image to flash at 0x08000000")
    parser.add_argument("--backup", default="stm32_backup.bin", help="where to save the old flash")
    parser.add_argument("--unprotect", action="store_true", help="lift read protection; erases the whole flash")
    args = parser.parse_args()

    port = serial.Serial()
    # 8E1 matters for a plain USB-UART adapter; the ESP32 bridge sets its own UART format.
    port.port, port.baudrate, port.parity = args.port, 57600, serial.PARITY_EVEN
    port.rts = port.dtr = False  # opening the ESP32 USB port must not reset it
    port.open()
    boot = Bootloader(port)
    boot.sync()
    version, supported, chip = boot.info()
    print(f"bootloader {version >> 4}.{version & 15}, chip id 0x{chip:03x}")
    firmware = b""
    if args.write:
        with open(args.write, "rb") as file:
            firmware = file.read()
        problem = write_problem(chip, firmware)
        if problem:
            sys.exit(problem)

    try:
        size_kb = int.from_bytes(boot.read(FLASH_SIZE_REGISTER, 2), "little")
    except RuntimeError:
        size_kb = None
    if size_kb is None:
        print("flash is read-protected: a backup is impossible")
        if args.write and not args.unprotect:
            sys.exit("rerun with --unprotect to erase the protected chip before writing")
        if args.unprotect:
            boot.unprotect()
            # The chip resets after this and leaves the bootloader unless BOOT0 is high again.
            input("protection removed, flash erased. Hold BOOT0 at 3.3 V, replug the radio board, press Enter")
            boot.sync()
    else:
        print(f"flash {size_kb} KB, saving a backup to {args.backup}")
        image = b"".join(boot.read(FLASH_BASE + offset, 256) for offset in range(0, size_kb * 1024, 256))
        with open(args.backup, "xb") as file:  # never replace the backup of the factory firmware
            file.write(image)
    if not args.write:
        return

    boot.mass_erase(supported)
    print("erased")
    for offset in range(0, len(firmware), 256):
        boot.write(FLASH_BASE + offset, firmware[offset:offset + 256])
        print(f"\rwritten {min(offset + 256, len(firmware))}/{len(firmware)} bytes", end="")
    print()
    for offset in range(0, len(firmware), 256):
        chunk = firmware[offset:offset + 256]
        if boot.read(FLASH_BASE + offset, len(chunk)) != chunk:
            sys.exit(f"verify failed at 0x{FLASH_BASE + offset:08x}")
    print("verified")
    boot.go(FLASH_BASE)
    print("started; remove the BOOT0 wire so the board boots this firmware next time")


if __name__ == "__main__":
    main()
